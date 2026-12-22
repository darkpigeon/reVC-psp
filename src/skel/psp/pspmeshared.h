// What the game (pspme.cpp) and its Media Engine kernel module
// (meprx/main.c) both know. Plain C: the module is built with it too.
#pragma once

#define PSPME_MAGIC 0x4D455643
#define PSPME_INDEX 13		// the place in the Media Engine's function table (as MIST's samples)
#define PSPME_DONE (-567)	// what the task leaves in the status word when it's finished (as MIST)
#define PSPME_TIMEOUT_US 200000
#define PSPME_SLOTS 8	// kinds of job

#define PSPME_OP_RUN 1
#define PSPME_OP_SETUP 2	// after sleep mode: start it again, with our function

#define PSPME_OK 1
#define PSPME_ERR_MODEL (-1)	// a PSP it doesn't know, or no Media Engine (PS Vita)
#define PSPME_ERR_DMA (-2)
#define PSPME_ERR_TIMEOUT (-3)
#define PSPME_ERR_MODULE (-4)	// the kernel module couldn't start (PPSSPP)
#define PSPME_ERR_WRONG (-5)	// it answered, but not what it should have

typedef struct PspMeShared
{
	unsigned int magic;
	int status;		// 0 starting, PSPME_OK ready, else an error
	unsigned int entry;	// the function to run there
	unsigned int param;	// what it's given
	int op, result;
	int reqSema, doneSema;
	unsigned int coreWord;	// which of Sony's programs it runs (for the log)
	unsigned int us;	// how long the last job took, there and back (it's looked at every 0.3 ms)
	int slot;		// which kind of job (0 to PSPME_SLOTS-1), each waited for as long as its last one took
	unsigned int pad[5];
	unsigned int dma[16];	// (a cache line of its own)
} PspMeShared;
