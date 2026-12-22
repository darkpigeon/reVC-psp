// Characters' bones on the Media Engine, the PSP's second CPU (me_bones):
// the job and the function that does it. The main CPU lists the characters
// about to be drawn (psppipe.cpp, skinJobAdd); the Media Engine turns each
// skeleton into the GE commands that load its bone matrices, one short list
// per piece of the model, ending in a return; drawing then only calls them
// (skinRenderCB). Whoever isn't ready in time is done by the main CPU.
#pragma once
#include <stdint.h>

#define SKINJOB_KIND 0x534B494E
#define SKINJOB_MAX 32	// characters
#define SKINJOB_MAXBONES 64
#ifdef PSP_LITE
#define SKINJOB_WORDS (15*1024)	// 60 KB: about 31 characters (some 490 words each)
#else
#define SKINJOB_WORDS (16*1024)
#endif

struct SkinJobBatch	// (SkinBatch, rwpsp.h)
{
	uint8_t bones[8];
	uint32_t numBones;
	uint32_t rest[5];
};

struct SkinJobChar
{
	const float *bones;	// the skeleton's matrices, 16 floats each, in the world
	const float *inverse;	// the model's inverse bone matrices
	const SkinJobBatch *batches;
	uint32_t numBatches, numBones;
	int32_t compact;	// 16 bit positions: model = centre + q*scale
	float scale, centre[3];
};

struct SkinJob
{
	uint32_t kind, numChars;
	float camera[3];
	uint32_t *out;		// SKINJOB_WORDS of GE commands
	uint32_t pad0[10];
	// Both CPUs use these two lines past their caches (skinJobLive)
	volatile uint32_t cancel;	// main CPU: stop at the next character
	volatile uint32_t finished;	// characters done, in order
	uint32_t pad1[14];
	volatile uint32_t start[SKINJOB_MAX];	// where each one's commands begin in out
	SkinJobChar chars[SKINJOB_MAX];
	float work[SKINJOB_MAXBONES*12];
} __attribute__((aligned(64)));

static inline SkinJob *skinJobLive(SkinJob *j) { return (SkinJob*)((uintptr_t)j | 0x40000000); }

#ifdef SKINJOB_RUN
// one character: returns the commands written, 0 when there's no room
static uint32_t
skinJobChar(SkinJob *job, const SkinJobChar *c, uint32_t *out, uint32_t room)
{
	const float cx = job->camera[0], cy = job->camera[1], cz = job->camera[2];
	float *w = job->work;
	for(uint32_t i = 0; i < c->numBones; i++, w += 12){
		const float *a = c->inverse + i*16, *b = c->bones + i*16;
		// inverse * bone, relative to the camera
		for(int r = 0; r < 4; r++){
			float x = a[r*4], y = a[r*4+1], z = a[r*4+2];
			w[r*3] = x*b[0] + y*b[4] + z*b[8];
			w[r*3+1] = x*b[1] + y*b[5] + z*b[9];
			w[r*3+2] = x*b[2] + y*b[6] + z*b[10];
		}
		w[9] += b[12] - cx;
		w[10] += b[13] - cy;
		w[11] += b[14] - cz;
		if(c->compact){
			// (foldCompact, psppipe.cpp)
			for(int k = 0; k < 3; k++)
				w[9+k] += w[k]*c->centre[0] + w[3+k]*c->centre[1] + w[6+k]*c->centre[2];
			for(int k = 0; k < 9; k++)
				w[k] *= c->scale;
		}
	}
	int32_t slotBone[8];
	for(int i = 0; i < 8; i++)
		slotBone[i] = -1;
	uint32_t *p = out;
	const SkinJobBatch *b = c->batches;
	for(uint32_t n = 0; n < c->numBatches; n++, b++){
		if((uint32_t)(p - out) + 8*13 + 1 > room)
			return 0;
		uint32_t *first = p;
		for(uint32_t s = 0; s < b->numBones && s < 8; s++){
			uint32_t bone = b->bones[s];
			if(bone >= c->numBones || slotBone[s] == (int32_t)bone)
				continue;
			slotBone[s] = bone;
			const uint32_t *m = (const uint32_t*)(job->work + bone*12);
			*p++ = 0x2au << 24 | s*12;	// BONE_MATRIX_NUMBER
			for(int k = 0; k < 12; k++)
				*p++ = 0x2bu << 24 | m[k] >> 8;
		}
		if(p != first)
			*p++ = 0x0bu << 24;	// RET
	}
	return p - out;
}
#endif
