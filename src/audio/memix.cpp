// The sound mixer, as a job for the Media Engine (the PSP's second CPU,
// skel/psp/pspme.cpp). The same sums as the mixer thread's own (mixChannel,
// mixChannelAdpcm and mixStream in sampman_psp.cpp): change both together,
// the check at start (meMixCheck there) compares this on both CPUs only.
//
// This code runs outside the game: no calls to the game, the C library or
// the system, no global variables, no vector unit, little stack. Its build
// flags (src/CMakeLists.txt) keep the compiler from adding such things.
#if defined(PSP) && !defined(N3DS)
#include "memix.h"
#include "sfxadpcm.h"
#define SKINJOB_RUN
#include "../../vendor/librw/src/psp/pspskinjob.h"
#define POSEJOB_RUN
#include "../animation/pspposejob.h"
#include "../renderer/shadowjob.h"
#include "../renderer/waterjob.h"

static int32_t
peekAdpcm(const uint8_t *data, uint32_t pos)
{
	const uint8_t *blk = data + pos / SFXA_BLOCK * SFXA_BYTES;
	int pred = (int16_t)(blk[0] | blk[1] << 8);
	int idx = blk[2] > 88 ? 88 : blk[2];
	uint32_t n = pos % SFXA_BLOCK;
	for(uint32_t i = 1; i <= n; i++){
		uint32_t k = i - 1;
		imaNibble((blk[4 + (k >> 1)] >> ((k & 1) << 2)) & 15, pred, idx);
	}
	return pred;
}

static void
mixAdpcm(MeMixJob *job, MeMixChannel *c)
{
	const uint8_t *data = (const uint8_t*)c->data;
	uint32_t pos = c->pos, frac = c->frac, step = c->step, end = c->end;
	int32_t vl = c->volL, vr = c->volR;
	bool interp = step < 0x10000;
	uint32_t blocks = (c->length + SFXA_BLOCK - 1) / SFXA_BLOCK;
	uint32_t loaded = 0xFFFFFFFF;
	int16_t *dec = job->dec;
	int32_t *mix = job->mix;
	for(uint32_t i = 0; i < job->numSamples; i++, mix += 2){
		if(pos >= end){
			if(!c->looping){
				c->ended = 1;
				break;
			}
			pos = c->loopTo;
		}
		uint32_t b = pos / SFXA_BLOCK;
		if(b != loaded){
			const uint8_t *blk = data + b * SFXA_BYTES;
			sfxaDecodeBlock(blk, dec);
			dec[SFXA_BLOCK] = b + 1 < blocks ? (int16_t)(blk[SFXA_BYTES] | blk[SFXA_BYTES + 1] << 8) : dec[SFXA_BLOCK - 1];
			loaded = b;
		}
		uint32_t k = pos % SFXA_BLOCK;
		int32_t s = dec[k];
		if(interp){
			int32_t nx;
			if(pos + 1 < end)
				nx = dec[k + 1];
			else
				nx = c->looping ? peekAdpcm(data, c->loopTo) : s;
			s += ((nx - s) * (int32_t)(frac >> 1)) >> 15;
		}
		mix[0] += s * vl;
		mix[1] += s * vr;
		frac += step;
		pos += frac >> 16;
		frac &= 0xFFFF;
	}
	c->pos = pos;
	c->frac = frac;
}

static void
mixPcm(MeMixJob *job, MeMixChannel *c)
{
	const int16_t *data = (const int16_t*)c->data;
	uint32_t pos = c->pos, frac = c->frac, step = c->step, end = c->end;
	int32_t vl = c->volL, vr = c->volR;
	bool interp = step < 0x10000;
	int32_t *mix = job->mix;
	for(uint32_t i = 0; i < job->numSamples; i++, mix += 2){
		if(pos >= end){
			if(!c->looping){
				c->ended = 1;
				break;
			}
			pos = c->loopTo;
		}
		int32_t s = data[pos];
		if(interp){
			uint32_t next = pos + 1;
			if(next >= end)
				next = c->looping ? c->loopTo : pos;
			s += ((data[next] - s) * (int32_t)(frac >> 1)) >> 15;
		}
		mix[0] += s * vl;
		mix[1] += s * vr;
		frac += step;
		pos += frac >> 16;
		frac &= 0xFFFF;
	}
	c->pos = pos;
	c->frac = frac;
}

extern "C" void
meMixRun(MeMixJob *job)
{
	uint32_t n = job->numSamples*2;
	int32_t *mix = job->mix;
	for(uint32_t i = 0; i < n; i++)
		mix[i] = 0;
	for(uint32_t i = 0; i < job->numChannels; i++)
		if(job->adpcm)
			mixAdpcm(job, &job->channels[i]);
		else
			mixPcm(job, &job->channels[i]);
	for(uint32_t i = 0; i < job->numStreams; i++){
		MeMixStream *s = &job->streams[i];
		uint32_t r = s->read;
		for(uint32_t k = 0; k < s->frames; k++){
			mix[k*2] += s->ring[r*2] * s->volL;
			mix[k*2+1] += s->ring[r*2+1] * s->volR;
			r = (r + 1) & s->mask;
		}
	}
	int16_t *out = job->out;
	for(uint32_t i = 0; i < n; i++){
		int32_t v = mix[i] >> 8;
		out[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
	}
}

// the Media Engine's whole data cache out to memory and empty: the main
// CPU's writes are seen, and it sees ours (two ways of 8 KB)
static inline void
flushDcache(void)
{
	__asm__ volatile("sync");
	for(uint32_t i = 0; i < 8192; i += 64)
		__asm__ volatile("cache 0x14, 0(%0)\n cache 0x14, 0(%0)" : : "r"(i) : "memory");
	__asm__ volatile("sync");
}

static inline void
writebackRange(void *p, uint32_t size)
{
	uint32_t a = (uint32_t)(uintptr_t)p & ~63u, end = (uint32_t)(uintptr_t)p + size;
	for(; a < end; a += 64)
		__asm__ volatile("cache 0x1b, 0(%0)" : : "r"(a) : "memory");
	__asm__ volatile("sync");
}

// (only ever on the Media Engine: these instructions are the kernel's)
// the FPU, in case Sony's program has it off here
static inline uint32_t
fpuOn(void)
{
	uint32_t status;
	__asm__ volatile("mfc0 %0, $12\n sync" : "=r"(status));
	__asm__ volatile("mtc0 %0, $12\n sync\n nop\n nop\n nop" : : "r"(status | 0x20000000));
	return status;
}

static inline void
fpuBack(uint32_t status)
{
	__asm__ volatile("mtc0 %0, $12\n sync" : : "r"(status));
}

static void
skinJobRun(SkinJob *job)
{
	uint32_t status = fpuOn();
	SkinJob *live = skinJobLive(job);
	uint32_t at = 0;
	for(uint32_t i = 0; i < job->numChars && !live->cancel; i++){
		uint32_t n = skinJobChar(job, &job->chars[i], job->out + at, SKINJOB_WORDS - at);
		if(n == 0)
			break;
		writebackRange(job->out + at, n*4);
		live->start[i] = at;
		__asm__ volatile("sync");
		live->finished = i + 1;
		at += n;
	}
	flushDcache();
	fpuBack(status);
}

// (on whichever CPU calls it: the check in skel/psp/pspposes.cpp)
extern "C" void
mePoseChar(const float *lut, const PoseChar *c, PoseBone *out)
{
	poseChar(lut, c, out);
}

static void
poseJobRun(PoseJob *job)
{
	uint32_t status = fpuOn();
	PoseJob *live = poseJobLive(job);
	uint32_t n = job->numChars;
	for(uint32_t i = 0; i < n && i < POSEJOB_MAX && !live->cancel; i++){
		PoseBone *out = job->out + i*POSEJOB_MAXBONES;
		mePoseChar(job->sinTable, &job->chars[i], out);
		writebackRange(out, POSEJOB_MAXBONES*sizeof(PoseBone));
		live->finished = i + 1;
	}
	flushDcache();
	fpuBack(status);
}

// (on whichever CPU calls it: the check in skel/psp/pspscene.cpp)
extern "C" int32_t
meShadowCast(const ShadowJob *job, const ShadowCast *c, ShadowVert *out, uint32_t room)
{
	return shadowCastAll(job, c, out, room);
}

static void
shadowJobRun(ShadowJob *job)
{
	uint32_t status = fpuOn();
	ShadowJob *live = shadowJobLive(job);
	uint32_t at = 0;
	for(uint32_t i = 0; i < job->numCasts && !live->cancel; i++){
		int32_t n = meShadowCast(job, &job->casts[i], job->out + at, SHADOWJOB_VERTS - at);
		if(n < 0)
			break;
		if(n > 0)
			writebackRange(job->out + at, n*sizeof(ShadowVert));
		at += n;
		live->end[i] = at;
		__asm__ volatile("sync");
		live->finished = i + 1;
	}
	flushDcache();
	fpuBack(status);
}

static void
waterJobRun(WaterJob *job)
{
	uint32_t status = fpuOn();
	waterRun(job);
	flushDcache();	// (all of it: the vertices, where the points are)
	writebackRange(job->waveOut, WATER_WAVE_VERTS*sizeof(WaterVert));
	if(job->mask)
		writebackRange(job->maskOut, WATER_MASK_VERTS*sizeof(WaterVert));
	writebackRange(job, sizeof(*job));
	waterJobLive(job)->finished = 1;
	__asm__ volatile("sync");
	fpuBack(status);
}

extern "C" __attribute__((used, noinline)) void
meMixBody(int index, MeMixJob *job)
{
	if(job == 0)
		return;
	flushDcache();
	if(job->kind == SKINJOB_KIND){	// (me_bones; the first word of both)
		skinJobRun((SkinJob*)job);
		return;
	}
	if(job->kind == POSEJOB_KIND){	// (me_poses)
		poseJobRun((PoseJob*)job);
		return;
	}
	if(job->kind == SHADOWJOB_KIND){	// (me_shadows)
		shadowJobRun((ShadowJob*)job);
		return;
	}
	if(job->kind == WATERJOB_KIND){	// (me_water)
		waterJobRun((WaterJob*)job);
		return;
	}
	meMixRun(job);
	job->done = job->serial;
	int16_t *out = job->out;
	uint32_t outSize = job->numSamples*4;
	flushDcache();
	// what the main CPU reads, once more by address
	writebackRange(out, outSize);
	writebackRange(job, sizeof(*job));
}

// Called by the Media Engine's own program as one of its functions. Instead
// of returning, which would tell Sony's side on the main CPU that a job of
// its own is finished, it leaves its mark in the status word and goes back
// to where that program waits for work (MIST's meMistFinish, by mcidclan:
// see skel/psp/meprx/main.c for where it's from and its license).
__asm__(
	".text\n"
	".align 4\n"
	".set push\n"
	".set noreorder\n"
	".set noat\n"
	".globl meMixEntry\n"
	".ent meMixEntry\n"
	"meMixEntry:\n"
	"	addiu $29, $29, -32\n"
	"	sw $31, 16($29)\n"
	"	jal meMixBody\n"
	"	nop\n"
	"	lw $31, 16($29)\n"
	"	addiu $29, $29, 32\n"
	"	lui $8, 0xbfc0\n"
	"	ori $8, $8, 0x0700\n"
	"	addiu $9, $0, -567\n"	// PSPME_DONE
	"	lui $10, 0x8830\n"
	"	ori $10, $10, 0x04c0\n"
	"	sync\n"
	"	jr $10\n"
	"	sw $9, 0($8)\n"
	".end meMixEntry\n"
	".set pop\n"
);
#endif
