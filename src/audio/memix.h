// The sound mixer for the Media Engine (me_mixer): one block of output from
// a job that holds everything it needs, see memix.cpp
#pragma once
#include <stdint.h>

#define MEMIX_MAX_CHANNELS 48
#define MEMIX_MAX_STREAMS 4
#define MEMIX_MAX_SAMPLES 1024

struct MeMixChannel
{
	const void *data;	// 16-bit samples, or 4-bit ADPCM blocks (sfxadpcm.h)
	uint32_t length;	// samples
	uint32_t pos, frac, step;	// (pos and frac: moved on by the job)
	uint32_t loopTo, end;	// samples
	int32_t looping;
	int32_t volL, volR;
	int32_t ended;		// out: it played to its end
	int32_t id;		// the game's channel, and which sound of it
	uint32_t gen;
};

struct MeMixStream
{
	const int16_t *ring;	// stereo frames
	uint32_t read, frames, mask;	// where to start, how many, the ring's size - 1
	int32_t volL, volR;
	int32_t id;
	uint32_t gen;
};

struct MeMixJob
{
	uint32_t serial;	// in: a number, out in done
	uint32_t numChannels, numStreams, numSamples;
	int32_t adpcm;
	int16_t *out;		// numSamples stereo frames, a multiple of 64 bytes and aligned to them
	uint32_t done;		// out: serial, once finished
	uint32_t ticks;		// out: the time it took on the Media Engine (166 a microsecond at 333 MHz)
	MeMixChannel channels[MEMIX_MAX_CHANNELS];
	MeMixStream streams[MEMIX_MAX_STREAMS];
	int16_t dec[128+1];	// the ADPCM block being played
	int32_t mix[MEMIX_MAX_SAMPLES*2];
} __attribute__((aligned(64)));

// mixes the job's block, on whichever CPU calls it
extern "C" void meMixRun(MeMixJob *job);
// what the Media Engine starts with (pspMeStart)
extern "C" void meMixEntry(void);
