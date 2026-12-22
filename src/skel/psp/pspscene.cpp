// Shadows and wavy water on the Media Engine, the PSP's second CPU
// (me_shadows, me_water). When a scene starts being drawn the shadows of its
// people and vehicles are known: they go to the other CPU with the buildings
// around them, and it cuts them along the ground (renderer/shadowjob.h)
// while this one draws the scene. Shadows are drawn after it; whatever isn't
// ready by then is done here, as without the setting. The waves near the
// camera (renderer/waterjob.h) are made in one of two buffers while the last
// finished one is drawn, so nothing waits for them either.
#if defined(PSP) && !defined(N3DS)
#include "common.h"
#include <pspkernel.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include "main.h"
#include "Camera.h"
#include "CullZones.h"
#include "Entity.h"
#include "General.h"
#include "Particle.h"
#include "Shadows.h"
#include "Timecycle.h"
#include "Timer.h"
#include "WaterLevel.h"
#include "Weather.h"
#include "World.h"
#include "../../renderer/shadowjob.h"
#include "../../renderer/waterjob.h"
#include "pspme.h"

extern void pspLog(const char *str);
extern RwRaster *gpWaterRaster;	// (WaterLevel.cpp)
extern bool pspShadowModel(CEntity *pEntity, ShadowModel *m);	// (Shadows.cpp)
extern "C" int32_t meShadowCast(const ShadowJob *job, const ShadowCast *c, ShadowVert *out, uint32_t room);
extern uint32 pspShadowTris;
int pspMeShadows;	// me_shadows
int pspMeWater;	// me_water

static_assert(SHADOWJOB_MAX == MAX_STOREDSHADOWS && sizeof(ShadowVert) == 24 && sizeof(WaterVert) == 16, "shadowjob.h, waterjob.h");

static SceUID goSema = -1;
enum { SHADOWS, WATER };
static volatile bool busy[2];	// from submitting it to the end of the job
static volatile bool taken;	// the Media Engine has the shadows
static volatile int failed[2];
static uint32 profJobs[2], profUs[2], profBusy[2];

static ShadowJob *shadows;	// nil: not used
static bool submitted;
static uint8 stored[SHADOWJOB_MAX];	// which of asShadowsStored each cast is
static int checks = 40, bad;	// shadows still to be compared with this CPU's, numbers that were wrong
static uint32 profModels, profUsed, profHere, profSubmitUs, profLate;

static WaterJob *water;	// nil: not used
static WaterVert *waveBuf[2], *maskBuf[2];
static uint16 *waveIdx, *maskIdx;
#define GRID_IDX(n) (((n)-1)*(n)*2 + ((n)-2)*2)
static int making;	// the buffer the job writes
static int ready = -1;	// the last finished one
static uint32 readyFrame, wantedFrame;
static struct { CVector maskPos; bool mask; } place[2];
static uint32 profDraws;

// waits for the Media Engine's turn and for the jobs, asleep
static int
sceneThread(SceSize, void*)
{
	for(;;){
		if(sceKernelWaitSema(goSema, 1, NULL) < 0)
			return 0;
		for(int k = 0; k < 2; k++){
			if(!busy[k])
				continue;
			pspMeLock();
			if(k == WATER || !shadowJobLive(shadows)->cancel){
				if(k == SHADOWS)
					taken = true;	// (before the main thread, which has less priority, runs again)
				int r = pspMeRun(k == SHADOWS ? (void*)shadows : (void*)water, 3 + k);
				if(r == PSPME_OK){
					profUs[k] += pspMeLastUs();
					profJobs[k]++;
				}else
					failed[k] = r;
			}
			pspMeUnlock();
			busy[k] = false;
		}
	}
}

static uint16*
gridStrip(int n)
{
	uint16 *idx = (uint16*)memalign(64, GRID_IDX(n)*2), *p = idx;
	if(idx == nil)
		return nil;
	for(int i = 0; i < n-1; i++){
		if(i > 0){	// (to the next row: two empty triangles)
			p[0] = p[-1];
			p[1] = (i+1)*n;
			p += 2;
		}
		for(int j = 0; j < n; j++){
			*p++ = (i+1)*n + j;
			*p++ = i*n + j;
		}
	}
	sceKernelDcacheWritebackRange(idx, GRID_IDX(n)*2);
	return idx;
}

void
pspSceneStart(void)
{
	char b[120];
	goSema = sceKernelCreateSema("scenego", 0, 0, 2, NULL);
	SceUID th = sceKernelCreateThread("scenejobs", sceneThread, 0x13, 0x1000, PSP_THREAD_ATTR_USER, NULL);
	if(goSema < 0 || th < 0){
		pspLog("second CPU: no memory for shadows and water\n");
		return;
	}
	if(pspMeShadows){
		shadows = (ShadowJob*)memalign(64, sizeof(ShadowJob));
		void *out = memalign(64, SHADOWJOB_VERTS*sizeof(ShadowVert));
		if(shadows && out){
			memset(shadows, 0, sizeof(*shadows));
			shadows->kind = SHADOWJOB_KIND;
			shadows->out = (ShadowVert*)out;
			sceKernelDcacheWritebackInvalidateRange(shadows, sizeof(*shadows));
			sceKernelDcacheWritebackInvalidateRange(out, SHADOWJOB_VERTS*sizeof(ShadowVert));
			snprintf(b, sizeof(b), "second CPU: makes the shadows (%d KB)\n", (int)((sizeof(ShadowJob) + SHADOWJOB_VERTS*sizeof(ShadowVert))/1024));
			pspLog(b);
		}else{
			free(shadows);
			free(out);
			shadows = nil;
			pspLog("second CPU: no memory for the shadows\n");
		}
	}
	if(pspMeWater){
		const int size = (WATER_WAVE_VERTS + WATER_MASK_VERTS)*sizeof(WaterVert);
		water = (WaterJob*)memalign(64, sizeof(WaterJob));
		uint8 *v = (uint8*)memalign(64, 2*(size + 64));
		waveIdx = gridStrip(WATER_WAVE);
		maskIdx = gridStrip(WATER_MASK);
		if(water && v && waveIdx && maskIdx){
			memset(water, 0, sizeof(*water));
			memset(v, 0, 2*(size + 64));
			water->kind = WATERJOB_KIND;
			waterStart(water);
			for(int i = 0; i < 2; i++){
				// (buffers of their own cache lines)
				maskBuf[i] = (WaterVert*)(v + i*((size + 63) & ~63));
				waveBuf[i] = maskBuf[i] + WATER_MASK_VERTS;
			}
			sceKernelDcacheWritebackInvalidateRange(water, sizeof(*water));
			sceKernelDcacheWritebackInvalidateRange(v, 2*(size + 64));
			snprintf(b, sizeof(b), "second CPU: makes the waves (%d KB)\n",
				(int)((sizeof(WaterJob) + 2*size + (GRID_IDX(WATER_WAVE) + GRID_IDX(WATER_MASK))*2)/1024));
			pspLog(b);
		}else{
			free(water);
			free(v);
			free(waveIdx);
			free(maskIdx);
			water = nil;
			pspLog("second CPU: no memory for the waves\n");
		}
	}
	sceKernelStartThread(th, 0, NULL);
}

// the buildings of a sector that could be under one of the shadows
static bool
addModels(CPtrList &list, const CRect &all, float zTop, float zLow)
{
	for(CPtrNode *node = list.first; node; node = node->next){
		CEntity *e = (CEntity*)node->item;
		if(e->m_scanCode == CWorld::GetCurrentScanCode())
			continue;
		e->m_scanCode = CWorld::GetCurrentScanCode();
		if(!e->bUsesCollision || !IsAreaVisible(e->m_area))
			continue;
		// far off, roughly (before its corners are worked out)
		CColModel *col = e->GetColModel();
		if(col == nil || col->numTriangles <= 0)
			continue;
		const CVector &pos = e->GetPosition();
		const CSphere &s = col->boundingSphere;
		float r = s.radius + Abs(s.center.x) + Abs(s.center.y);
		if(pos.x + r < all.left || pos.x - r > all.right || pos.y + r < all.top || pos.y - r > all.bottom ||
		   pos.z + col->boundingBox.max.z < zLow || pos.z + col->boundingBox.min.z > zTop)
			continue;
		if(shadows->numModels >= SHADOWJOB_MODELS)
			return false;
		if(pspShadowModel(e, &shadows->models[shadows->numModels]))
			shadows->numModels++;
	}
	return true;
}

static void
submitShadows(void)
{
	if(shadows == nil)
		return;
	if(failed[SHADOWS] || bad){
		char b[120];
		if(failed[SHADOWS])
			snprintf(b, sizeof(b), "second CPU: the shadows' job failed (%d), they're made on the main CPU from now on\n", failed[SHADOWS]);
		else
			snprintf(b, sizeof(b), "second CPU: %d of the shadows were wrong, they're made on the main CPU from now on\n", bad);
		pspLog(b);
		shadows = nil;	// (kept: a late answer may still write to it)
		return;
	}
	if(busy[SHADOWS]){
		profBusy[SHADOWS]++;
		return;
	}
	if(CShadows::ShadowsStoredToBeRendered < 2)
		return;	// (not worth it)
	uint32 t0 = sceKernelGetSystemTimeLow();
	// the last frame's vertices are in the same memory: the GE is through
	// with them once this frame is open
	rw::psp::ensureFrame();
	ShadowJob *job = shadows;
	job->numCasts = job->numModels = 0;
	job->camera[0] = rw::psp::camWorldPos.x;
	job->camera[1] = rw::psp::camWorldPos.y;
	job->camera[2] = rw::psp::camWorldPos.z;
	// those with the same texture and blending in a row, as they're drawn
	bool listed[MAX_STOREDSHADOWS];
	int n = CShadows::ShadowsStoredToBeRendered;
	memset(listed, 0, sizeof(listed));
	CRect all;
	float zTop = -1000.0f, zLow = 10000.0f;
	for(int i = 0; i < n; i++){
		if(listed[i])
			continue;
		const CStoredShadow *a = &CShadows::asShadowsStored[i];
		for(int j = i; j < n; j++){
			const CStoredShadow *s = &CShadows::asShadowsStored[j];
			if(listed[j] || s->m_ShadowType != a->m_ShadowType || s->m_pTexture != a->m_pTexture)
				continue;
			listed[j] = true;
			if(s->m_pCutsceneShadow)
				continue;	// (another kind, done on the main CPU)
			stored[job->numCasts] = j;
			ShadowCast *c = &job->casts[job->numCasts++];
			c->x = s->m_vecPos.x;
			c->y = s->m_vecPos.y;
			c->z = s->m_vecPos.z;
			c->frontX = s->m_vecFront.x;
			c->frontY = s->m_vecFront.y;
			c->sideX = s->m_vecSide.x;
			c->sideY = s->m_vecSide.y;
			c->zDist = s->m_fZDistance;
			c->scale = s->m_fScale;
			c->color = s->m_nRed | s->m_nGreen<<8 | s->m_nBlue<<16 | (uint32)(uint8)s->m_nIntensity<<24;
			c->onBuildings = s->m_nFlags.bDrawOnBuildings;
			float w = Abs(c->frontX) + Abs(c->sideX), h = Abs(c->frontY) + Abs(c->sideY);
			all.ContainRect(CRect(c->x - w, c->y - h, c->x + w, c->y + h));
			zTop = Max(zTop, c->z);
			zLow = Min(zLow, c->z - c->zDist);
		}
	}
	// the buildings of every sector they touch, once each
	CWorld::AdvanceCurrentScanCode();
	static uint32 seen[(NUMSECTORS_X*NUMSECTORS_Y + 31)/32];
	memset(seen, 0, sizeof(seen));
	for(uint32 i = 0; i < job->numCasts; i++){
		const ShadowCast *c = &job->casts[i];
		float w = Abs(c->frontX) + Abs(c->sideX), h = Abs(c->frontY) + Abs(c->sideY);
		int x0 = Max(CWorld::GetSectorIndexX(c->x - w), 0), x1 = Min(CWorld::GetSectorIndexX(c->x + w), NUMSECTORS_X-1);
		int y0 = Max(CWorld::GetSectorIndexY(c->y - h), 0), y1 = Min(CWorld::GetSectorIndexY(c->y + h), NUMSECTORS_Y-1);
		bool room = true;
		for(int y = y0; y <= y1 && room; y++)
			for(int x = x0; x <= x1 && room; x++){
				uint32 k = y*NUMSECTORS_X + x;
				if(seen[k/32] & 1u<<(k&31))
					continue;
				seen[k/32] |= 1u<<(k&31);
				CSector *sector = CWorld::GetSector(x, y);
				room = addModels(sector->m_lists[ENTITYLIST_BUILDINGS], all, zTop, zLow) &&
					addModels(sector->m_lists[ENTITYLIST_BUILDINGS_OVERLAP], all, zTop, zLow);
			}
		if(!room){
			job->numCasts = i;	// this one and the rest are done here
			break;
		}
	}
	if(job->numCasts == 0)
		return;
	profModels += job->numModels;
	ShadowJob *live = shadowJobLive(job);
	live->cancel = 0;
	live->finished = 0;
	sceKernelDcacheWritebackAll();	// (the job and the buildings' collision)
	taken = false;
	busy[SHADOWS] = true;
	submitted = true;
	sceKernelSignalSema(goSema, 1);
	profSubmitUs += sceKernelGetSystemTimeLow() - t0;
}

// from CShadows::RenderStoredShadows, with its render state: draws what's
// ready and marks it bRendered
void
pspShadowsDraw(void)
{
	if(!submitted)
		return;
	ShadowJob *job = shadows, *live = shadowJobLive(job);
	uint32 done = live->finished;
	if(done > job->numCasts)
		done = 0;
	static ShadowVert here[96];
	for(uint32 i = 0; i < done;){
		const CStoredShadow *a = &CShadows::asShadowsStored[stored[i]];
		uint32 from = i > 0 ? live->end[i-1] : 0, to = from;
		uint32 k = i;
		for(; k < done; k++){
			CStoredShadow *s = &CShadows::asShadowsStored[stored[k]];
			if(s->m_ShadowType != a->m_ShadowType || s->m_pTexture != a->m_pTexture)
				break;
			uint32 end = live->end[k];
			if(checks > 0 && end >= to){
				int32 n = meShadowCast(job, &job->casts[k], here, ARRAY_SIZE(here));
				if(n > 0){	// (0: no ground there)
					checks--;
					ShadowVert *there = (ShadowVert*)((uintptr)(job->out + to) | 0x40000000);
					if((uint32)n != end - to || memcmp(there, here, n*sizeof(ShadowVert)) != 0)
						bad++;
				}
			}
			to = end;
			s->m_nFlags.bRendered = true;
		}
		if(to > from && to <= SHADOWJOB_VERTS){
			CShadows::SetRenderModeForShadowType(a->m_ShadowType);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, RwTextureGetRaster(a->m_pTexture));
			rw::psp::drawReady3D(job->out + from, to - from);
		}
		i = k;
	}
	profUsed += done;
	profHere += job->numCasts - done;
}

// The shadows are drawn: the buildings mustn't go while it reads them.
void
pspShadowsEnd(void)
{
	if(!submitted)
		return;
	submitted = false;
	ShadowJob *live = shadowJobLive(shadows);
	if(live->finished >= shadows->numCasts)
		return;
	live->cancel = 1;
	__asm__ volatile("sync");
	if(!taken || !busy[SHADOWS])
		return;	// (it won't start now; or it's over, without room for all)
	profLate++;
	for(int i = 0; i < 2000 && busy[SHADOWS]; i++)
		sceKernelDelayThread(100);
}

// a finished job's vertices from now on
static void
takeWaves(void)
{
	if(water == nil || busy[WATER] || making < 0 || !waterJobLive(water)->finished)
		return;
	ready = making;
	making = -1;
	readyFrame = CTimer::GetFrameCounter();
	sceKernelDcacheInvalidateRange(water, sizeof(*water));	// (what it wrote: the sparks)
	if(place[ready].mask){
		CVector forward = TheCamera.GetForward();
		for(uint32 i = 0; i < water->numSparks && i < WATER_SPARKS; i++)
			CParticle::AddParticle(PARTICLE_WATER_SPARK,
				place[ready].maskPos + CVector(water->sparks[i][0], water->sparks[i][1], water->sparks[i][2] + 0.12f) - 0.05f*forward,
				CVector(0.0f, 0.0f, 0.0f), nil, 0.0f, 15, CGeneral::GetRandomNumberInRange(-90, 90), 0, 0);
	}
}

// there's sea near the camera: the next frames make waves
void
pspWavesWanted(void)
{
	wantedFrame = CTimer::GetFrameCounter();
}

// Are there waves to draw?
bool
pspWavesReady(void)
{
	if(water == nil)
		return false;
	takeWaves();
	return ready >= 0 && CTimer::GetFrameCounter() - readyFrame < 4;
}

static void
submitWater(void)
{
	if(water == nil)
		return;
	if(failed[WATER]){
		char b[100];
		snprintf(b, sizeof(b), "second CPU: the waves' job failed (%d), the water is flat from now on\n", failed[WATER]);
		pspLog(b);
		water = nil;	// (kept, as the shadows')
		return;
	}
	takeWaves();
	if(busy[WATER]){
		profBusy[WATER]++;
		return;
	}
	// is any near the camera? (the last frames asked for it)
	if(CTimer::GetFrameCounter() - wantedFrame > 2 || CTimer::GetIsPaused())
		return;
	rw::psp::ensureFrame();	// the GE is through with the last frame's
	WaterJob *job = water;
	making = ready == 0 ? 1 : 0;
	job->waveOut = waveBuf[making];
	job->maskOut = maskBuf[making];
	job->angle = (CTimer::GetTimeInMilliseconds() & 4095) * (TWOPI / 4096.0f);
	job->wind = CWeather::WindClipped;
	CWaterLevel::PspWaterPlace(job, &place[making].maskPos);
	place[making].mask = job->mask != 0;
	waterJobLive(job)->finished = 0;
	sceKernelDcacheWritebackInvalidateRange(job, sizeof(*job));
	busy[WATER] = true;
	sceKernelSignalSema(goSema, 1);
}

// the 32 m of sea whose corner is at x, y (RenderOneWavySector)
void
pspWaveDraw(float x, float y, float z)
{
	rw::V3d pos = { x, y, z };
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)gpWaterRaster);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
	rw::psp::drawReadyGrid(waveBuf[ready], waveIdx, GRID_IDX(WATER_WAVE), &pos, WATER_POS_SCALE, WATER_UV_SCALE);
	profDraws++;
}

// the 64 m around the camera (RenderWavyMask)
void
pspWaveMaskDraw(void)
{
	if(ready < 0 || !place[ready].mask)
		return;
	rw::V3d pos = { place[ready].maskPos.x, place[ready].maskPos.y, place[ready].maskPos.z + 0.05f };
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)gpWaterRaster);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
	rw::psp::drawReadyGrid(maskBuf[ready], maskIdx, GRID_IDX(WATER_MASK), &pos, WATER_POS_SCALE, WATER_UV_SCALE);
	profDraws++;
}

// the scene's drawing begins (main.cpp, after pspBonesSubmit: people first)
void
pspSceneSubmit(void)
{
	submitShadows();
	submitWater();
}

void
pspSceneLog(char *line, int size)
{
	line[0] = '\0';
	int at = 0;
	if(shadows){
		uint32 n = profJobs[SHADOWS] ? profJobs[SHADOWS] : 1;
		at += snprintf(line, size, "PROF shadows on the second CPU: %u.%u a frame of %u.%u, buildings near them %u.%u | jobs %u, %u us each (to the next 0.3 ms), listing them %u us, not done by the end %u, second CPU still busy %u\n",
			(unsigned)(profUsed/60), (unsigned)(profUsed/6%10), (unsigned)((profUsed + profHere)/60), (unsigned)((profUsed + profHere)/6%10),
			(unsigned)(profModels/60), (unsigned)(profModels/6%10),
			(unsigned)profJobs[SHADOWS], (unsigned)(profUs[SHADOWS]/n), (unsigned)(profSubmitUs/n), (unsigned)profLate, (unsigned)profBusy[SHADOWS]);
	}
	if(water && at < size){
		uint32 n = profJobs[WATER] ? profJobs[WATER] : 1;
		snprintf(line + at, size - at, "PROF waves on the second CPU: %u.%u squares drawn a frame | jobs %u, %u us each (to the next 0.3 ms), second CPU still busy %u\n",
			(unsigned)(profDraws/60), (unsigned)(profDraws/6%10), (unsigned)profJobs[WATER], (unsigned)(profUs[WATER]/n), (unsigned)profBusy[WATER]);
	}
	memset(profJobs, 0, sizeof(profJobs));
	memset(profUs, 0, sizeof(profUs));
	memset(profBusy, 0, sizeof(profBusy));
	profModels = profUsed = profHere = profSubmitUs = profLate = profDraws = 0;
}
#endif
