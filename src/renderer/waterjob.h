// The wavy water near the camera, made on the Media Engine, the PSP's second
// CPU (me_water, skel/psp/pspscene.cpp): the same waves as the PC's and PS2's
// (CWaterLevel::RenderOneWavySector and RenderWavyMask: a square of 17x17
// points for every 32 m of sea near the camera, and one of 33x33 right around
// it, fading out), written ready for the GE. The main CPU only draws them.
#pragma once
#include <stdint.h>

#define WATERJOB_KIND 0x57415645
#define WATER_WAVE 17
#define WATER_MASK 33
#define WATER_WAVE_VERTS (WATER_WAVE*WATER_WAVE)
#define WATER_MASK_VERTS (WATER_MASK*WATER_MASK)
#define WATER_POS_SCALE 80.0f	// metres and texture repeats that 32768 stands for
#define WATER_UV_SCALE 8.0f
#define WATER_SPARKS 4

struct WaterVert
{
	int16_t u, v;
	uint32_t color;
	int16_t x, y, z, pad;
};

struct WaterJob
{
	uint32_t kind;
	float angle;		// where the waves are, 0 .. 2 pi
	float wind;		// CWeather::WindClipped
	float texU, texV;	// where the textures have drifted to, 0 .. 1
	uint32_t color;		// r g b a
	// the 33x33 square (RenderWavyMask)
	int32_t mask;		// is there one
	int32_t secX, secY;	// its corner in the waves' squares, 0 .. 16
	float maskU, maskV;	// 0 .. 1
	float fadeX, fadeY;	// where it's strongest
	float minSparkZ;	// waves from here up may glint
	uint32_t spark;		// a random number
	uint32_t numSparks;	// out
	float sparks[WATER_SPARKS][3];	// out: in the square
	uint32_t seed;		// (moved on by the job)
	WaterVert *waveOut, *maskOut;
	uint32_t pad0[1];
	volatile uint32_t finished;	// (waterJobLive)
	uint32_t pad1[15];
	// the job's own: where the points have wandered
	float x[WATER_WAVE_VERTS], y[WATER_WAVE_VERTS], z[WATER_WAVE_VERTS];
} __attribute__((aligned(64)));

static inline WaterJob *waterJobLive(WaterJob *j) { return (WaterJob*)((uintptr_t)j | 0x40000000); }

static inline float
waterSin(float a)
{
	const float tau = 6.28318530718f;
	float t = a*(1.0f/tau);
	int32_t n = (int32_t)(t < 0.0f ? t - 0.5f : t + 0.5f);
	a -= (float)n*tau;	// -pi .. pi
	if(a > 1.57079632679f) a = 3.14159265359f - a;
	else if(a < -1.57079632679f) a = -3.14159265359f - a;
	float s = a*a;
	return a*(1.0f + s*(-1.0f/6.0f + s*(1.0f/120.0f - s*(1.0f/5040.0f))));
}

static inline void
waterStart(WaterJob *job)
{
	for(int32_t i = 0; i < WATER_WAVE_VERTS; i++){
		job->x[i] = (float)(i/WATER_WAVE)*2.0f;
		job->y[i] = (float)(i%WATER_WAVE)*2.0f;
		job->z[i] = 0.0f;
	}
	job->seed = 0x2545F491;
}

static inline float
waterRandom(WaterJob *job)	// -1 .. 1
{
	uint32_t s = job->seed;
	s ^= s << 13;
	s ^= s >> 17;
	s ^= s << 5;
	job->seed = s;
	return (float)(int32_t)(s >> 8)*(1.0f/8388608.0f) - 1.0f;
}

static inline void
waterPut(WaterVert *o, float x, float y, float z, float u, float v, uint32_t color)
{
	o->x = (int16_t)(int32_t)(x*(32768.0f/WATER_POS_SCALE));
	o->y = (int16_t)(int32_t)(y*(32768.0f/WATER_POS_SCALE));
	o->z = (int16_t)(int32_t)(z*(32768.0f/WATER_POS_SCALE));
	o->u = (int16_t)(int32_t)(u*(32768.0f/WATER_UV_SCALE));
	o->v = (int16_t)(int32_t)(v*(32768.0f/WATER_UV_SCALE));
	o->color = color;
}

static inline void
waterRun(WaterJob *job)
{
	const float tau = 6.28318530718f;
	// (the materials' alpha, 192)
	uint32_t alpha = job->color >> 24;
	uint32_t rgb = job->color & 0xFFFFFF;
	uint32_t color = rgb | alpha*192/255 << 24;
	float wind = job->wind*0.4f + 0.2f;
	float wind2 = job->wind*0.1f + 0.05f;	// (fWave2Ampl)
	WaterVert *o = job->waveOut;
	int32_t n = 0;
	for(int32_t i = 0; i < WATER_WAVE; i++)
		for(int32_t j = 0; j < WATER_WAVE; j++, n++, o++){
			if(i > 0 && i < 16 && j > 0 && j < 16){
				// (fRandomDamp 0.99, fRandomMoveDiv 8)
				job->x[n] = (job->x[n] + waterRandom(job)*(1.0f/128.0f))*0.99f + (float)i*0.02f;
				job->y[n] = (job->y[n] + waterRandom(job)*(1.0f/128.0f))*0.99f + (float)j*0.02f;
			}
			// (the far edges as the near ones: the squares meet)
			float hx = i == 16 ? 0.0f : 0.5f*job->x[n];
			float hy = j == 16 ? 0.0f : 0.5f*job->y[n];
			float a = (hy + hx)*(tau/16.0f) + job->angle;
			float b = (hy - hx)*(tau/(16.0f*0.03f)) + job->angle;	// (fWave2InvLength)
			job->z[n] = wind*waterSin(a) + wind2*waterSin(b);
			waterPut(o, job->x[n], job->y[n], job->z[n],
				(float)i*(1.0f/16.0f) + job->texV, (float)j*(1.0f/16.0f) + job->texU, color);
		}
	job->numSparks = 0;
	if(!job->mask)
		return;
	float fade = (float)alpha*(0.4f/16.0f);
	o = job->maskOut;
	for(int32_t i = 0; i < WATER_MASK; i++){
		// (the square's points are the waves', from its corner on, and
		// again after 16)
		int32_t ix = job->secX + (i & 15);
		if(ix >= 16) ix -= 16;
		float ax = (float)i - job->fadeX;
		if(ax < 0.0f) ax = -ax;
		for(int32_t j = 0; j < WATER_MASK; j++, o++){
			int32_t iy = job->secY + (j & 15);
			if(iy >= 16) iy -= 16;
			int32_t w = ix*WATER_WAVE + iy;
			float ay = (float)j - job->fadeY;
			if(ay < 0.0f) ay = -ay;
			float x = job->x[w] - (float)ix*2.0f + (float)i*2.0f;
			float y = job->y[w] - (float)iy*2.0f + (float)j*2.0f;
			int32_t al = (int32_t)((float)alpha - fade*(ax + ay));
			if(al < 0) al = 0;
			waterPut(o, x, y, job->z[w], job->maskU + (float)i*0.125f, job->maskV + (float)j*0.125f,
				rgb | (uint32_t)al*192/255 << 24);
			if(job->z[w] >= job->minSparkZ && job->numSparks < WATER_SPARKS && ((uint32_t)(i*7 + j*13) + job->spark) % 31 == 0){
				float *s = job->sparks[job->numSparks++];
				s[0] = x;
				s[1] = y;
				s[2] = job->z[w];
			}
		}
	}
}
