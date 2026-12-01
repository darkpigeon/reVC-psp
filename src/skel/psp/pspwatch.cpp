// watch_model=NAME[,NAME...] in psp_settings.txt (testing aid): everything
// that happens to those models goes to the log. Their loading and unloading
// (and who asked), their entities in the world being added, removed, given or
// losing their model copy, and each time one stops or starts being drawn, with
// why: outside its hours (time objects), hidden by the script, beyond its draw
// distance, outside the camera's view, fading, not loaded, or not looked at
// that frame. Written for big_poly_tings vanishing in The Party's cutscene.

#include <stdarg.h>
#include "common.h"
#include "General.h"
#include "ModelInfo.h"
#include "TimeModelInfo.h"
#include "Entity.h"
#include "Renderer.h"
#include "Streaming.h"
#include "Clock.h"
#include "Timer.h"
#include "Game.h"
#include "Camera.h"
#include "psptune.h"

extern void pspLog(const char *str);
void pspStreamName(int id, char *b, int n);	// psp.cpp

PspWatchIds pspWatchIds;	// (n stays 0 until the names are found: the hooks cost nothing)

#define WATCH_NAMES 4
#define WATCH_ENTS 16
#define WATCH_LINES_PER_SEC 30

enum { VIS_INVISIBLE, VIS_VISIBLE, VIS_OFFSCREEN, VIS_STREAMME };	// (as in Renderer.cpp)

static struct {
	char names[WATCH_NAMES][24];
	int numNames;
	bool resolved;
	struct Ent {
		CEntity *e;
		uint32 evalFrame, drawnFrame;
		bool drawn, everDrawn, putOff;
		char why[96];
	} ents[WATCH_ENTS];
	uint32 lineSecond;
	int linesThisSecond, suppressed;
} W;

static void
watchLog(const char *fmt, ...)
{
	uint32 sec = CTimer::GetTimeInMilliseconds()/1000;
	if(sec != W.lineSecond){
		if(W.suppressed){
			char b[80];
			snprintf(b, sizeof(b), "watch: (%d more lines left out)\n", W.suppressed);
			pspLog(b);
		}
		W.lineSecond = sec;
		W.linesThisSecond = 0;
		W.suppressed = 0;
	}
	if(W.linesThisSecond++ >= WATCH_LINES_PER_SEC){
		W.suppressed++;
		return;
	}
	char b[256];
	int n = snprintf(b, sizeof(b), "watch [frame %u, %02d:%02d]: ", (unsigned)CTimer::GetFrameCounter(),
		CClock::GetHours(), CClock::GetMinutes());
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(b+n, sizeof(b)-n-1, fmt, ap);
	va_end(ap);
	strcat(b, "\n");
	pspLog(b);
}

void
pspWatchSetNames(const char *list)
{
	W.numNames = 0;
	while(*list && W.numNames < WATCH_NAMES){
		while(*list == ' ' || *list == ',') list++;
		int i = 0;
		while(*list && *list != ',' && *list != ' ' && *list != '\t' && i < 23)
			W.names[W.numNames][i++] = *list++;
		W.names[W.numNames][i] = '\0';
		while(*list && *list != ',') list++;
		if(i > 0)
			W.numNames++;
	}
}

int
pspWatchNames(char *out, int size)
{
	if(out == nil || size <= 0)
		return W.numNames;	// (just asking whether any are set)
	out[0] = '\0';
	for(int i = 0; i < W.numNames; i++){
		if(i) strncat(out, ",", size - strlen(out) - 1);
		strncat(out, W.names[i], size - strlen(out) - 1);
	}
	return W.numNames;
}

static const char*
entName(CEntity *e, char *b, int size)
{
	const char *type = e->IsBuilding() ? "building" : e->IsObject() ? "object" : e->IsDummy() ? "dummy" :
		e->IsVehicle() ? "vehicle" : e->IsPed() ? "ped" : "entity";
	snprintf(b, size, "%s %s at %.0f %.0f %.0f", CModelInfo::GetModelInfo(e->GetModelIndex())->GetModelName(),
		type, e->GetPosition().x, e->GetPosition().y, e->GetPosition().z);
	return b;
}

static int
findEnt(CEntity *e, bool add)
{
	int freeSlot = -1;
	for(int i = 0; i < WATCH_ENTS; i++){
		if(W.ents[i].e == e)
			return i;
		if(W.ents[i].e == nil && freeSlot < 0)
			freeSlot = i;
	}
	if(!add || freeSlot < 0)
		return -1;
	memset(&W.ents[freeSlot], 0, sizeof(W.ents[freeSlot]));
	W.ents[freeSlot].e = e;
	return freeSlot;
}

// the names to ids, once the models are known (the first frame)
static void
resolve(void)
{
	W.resolved = true;
	for(int i = 0; i < W.numNames; i++){
		int id = -1;
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(W.names[i], &id);
		if(mi == nil || id < 0){
			watchLog("model %s not found", W.names[i]);
			continue;
		}
		pspWatchIds.ids[pspWatchIds.n++] = id;
		char b[96] = "";
		if(mi->GetModelType() == MITYPE_TIME){
			CTimeModelInfo *ti = (CTimeModelInfo*)mi;
			snprintf(b, sizeof(b), ", a time object shown %d:00 to %d:00", ti->GetTimeOn(), ti->GetTimeOff());
		}
		float lod = 0.0f;
		if(mi->GetModelType() == MITYPE_SIMPLE || mi->GetModelType() == MITYPE_TIME)
			lod = ((CSimpleModelInfo*)mi)->GetLargestLodDistance();
		watchLog("watching %s (model %d, type %d, draw distance %.0f m%s, %s)", mi->GetModelName(), id,
			mi->GetModelType(), lod, b, CStreaming::HasModelLoaded(id) ? "loaded" : "not loaded");
	}
}

void
pspWatchLoaded(int id)
{
	watchLog("%s loaded", CModelInfo::GetModelInfo(id)->GetModelName());
}

void
pspWatchRemoved(int id, void *caller)
{
	extern int pspConvertingModel;
	char b[40] = "";
	if(pspConvertingModel >= 0){
		char n[32];
		pspStreamName(pspConvertingModel, n, sizeof(n));
		snprintf(b, sizeof(b), ", while loading %s", n);
	}
	watchLog("%s UNLOADED (asked at %08x%s; streaming %d of %d KB)", CModelInfo::GetModelInfo(id)->GetModelName(),
		(unsigned)(uintptr)caller, b, (int)(CStreaming::ms_memoryUsed/1024), (int)(CStreaming::ms_memoryAvailable/1024));
}

void
pspWatchEntity(CEntity *e, int what, void *caller)
{
	static const char *whatNames[] = { "added to the world", "removed from the world", "given its model copy",
		"lost its model copy", "deleted" };
	char b[96];
	int i = findEnt(e, what != 4);
	watchLog("%s: %s (asked at %08x)", entName(e, b, sizeof(b)), whatNames[what], (unsigned)(uintptr)caller);
	if(what == 4 && i >= 0)
		W.ents[i].e = nil;
}

static void
why(CEntity *e, int vis, char *b, int size)
{
	CBaseModelInfo *mi = CModelInfo::GetModelInfo(e->GetModelIndex());
	CVector cam = TheCamera.GetPosition();
	float dist = (e->GetPosition() - cam).Magnitude();
	bool simple = mi->GetModelType() == MITYPE_SIMPLE || mi->GetModelType() == MITYPE_TIME;
	float lod = simple ? ((CSimpleModelInfo*)mi)->GetLargestLodDistance() : 0.0f;
	if(vis == VIS_VISIBLE){
		snprintf(b, size, "set up to draw, %.0f m away", dist);
		return;
	}
	if(mi->GetModelType() == MITYPE_TIME){
		CTimeModelInfo *ti = (CTimeModelInfo*)mi;
		if(!CClock::GetIsTimeInRange(ti->GetTimeOn(), ti->GetTimeOff())){
			snprintf(b, size, "a time object outside its hours (%d:00 to %d:00)", ti->GetTimeOn(), ti->GetTimeOff());
			return;
		}
	}
	if(!e->bIsVisible){
		snprintf(b, size, "hidden: its visible flag is off (the script or the game hid it)");
		return;
	}
	if(!IsAreaVisible(e->m_area)){
		snprintf(b, size, "in interior %d, interior %d is shown", e->m_area, CGame::currArea);
		return;
	}
	if(vis == VIS_STREAMME){
		snprintf(b, size, "model not loaded, asked for (%.0f m away)", dist);
		return;
	}
	if(vis == VIS_OFFSCREEN){
		snprintf(b, size, e->IsEntityOccluded() ? "behind an occluder (%.0f m away)" : "outside the camera's view (%.0f m away)", dist);
		return;
	}
	if(simple && dist > lod){
		snprintf(b, size, "beyond its draw distance (%.0f m away, draw distance %.0f m)", dist, lod);
		return;
	}
	if(e->m_rwObject == nil){
		snprintf(b, size, "no model copy (model %s, %.0f m away)", CStreaming::HasModelLoaded(e->GetModelIndex()) ? "loaded" : "not loaded", dist);
		return;
	}
	if(simple && ((CSimpleModelInfo*)mi)->m_alpha != 255){
		snprintf(b, size, "fading (alpha %d, %.0f m away)", ((CSimpleModelInfo*)mi)->m_alpha, dist);
		return;
	}
	snprintf(b, size, "left for the sorted list (transparent or drawn last, %.0f m away)", dist);
}

void
pspWatchVisibility(CEntity *e, int vis)
{
	int i = findEnt(e, true);
	if(i < 0)
		return;
	W.ents[i].evalFrame = CTimer::GetFrameCounter();
	why(e, vis, W.ents[i].why, sizeof(W.ents[i].why));
}

void
pspWatchDrawn(CEntity *e)
{
	int i = findEnt(e, true);
	if(i < 0)
		return;
	W.ents[i].drawnFrame = CTimer::GetFrameCounter();
	// drawn, but the GE copy of the model put off (no memory, or no time
	// this frame): nothing shows
	bool putOff = false;
	if(e->m_rwObject && RwObjectGetType(e->m_rwObject) == rpATOMIC){
		rw::Atomic *a = (rw::Atomic*)e->m_rwObject;
		putOff = a->geometry && a->geometry->instData == nil;
	}
	if(putOff != W.ents[i].putOff){
		char b[96];
		W.ents[i].putOff = putOff;
		if(putOff)
			watchLog("%s: drawn, but its GE copy was put off (memory or time): nothing shows", entName(e, b, sizeof(b)));
		else
			watchLog("%s: GE copy made", entName(e, b, sizeof(b)));
	}
}

// end of each frame (memoryMaintenance): who started or stopped being drawn
void
pspWatchFrameEnd(void)
{
	if(W.numNames == 0)
		return;
	if(!W.resolved){
		if(CModelInfo::GetModelInfo(0) == nil)
			return;
		resolve();
	}
	uint32 frame = CTimer::GetFrameCounter();
	static uint32 lastFrame = ~0u;
	if(frame == lastFrame)
		return;	// (loading screens show more pictures in the same game frame)
	lastFrame = frame;
	for(int i = 0; i < WATCH_ENTS; i++){
		if(W.ents[i].e == nil)
			continue;
		bool drawn = W.ents[i].drawnFrame == frame;
		if(drawn == W.ents[i].drawn)
			continue;
		W.ents[i].drawn = drawn;
		char b[96];
		if(drawn){
			watchLog("%s: drawn%s", entName(W.ents[i].e, b, sizeof(b)), W.ents[i].everDrawn ? " again" : "");
			W.ents[i].everDrawn = true;
		}else
			watchLog("%s: STOPPED being drawn: %s", entName(W.ents[i].e, b, sizeof(b)),
				W.ents[i].evalFrame == frame ? W.ents[i].why : "not looked at this frame (its sector wasn't scanned)");
	}
}
