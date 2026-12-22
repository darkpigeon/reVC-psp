// reVC's way to the Media Engine, the PSP's second CPU: a small kernel
// module the game loads at start (only with me_mixer=1). It puts one
// function of the game (audio/memix.cpp) in the Media Engine's own table of
// functions, next to Sony's, and calls it there when the game asks. Sony's
// functions stay as they are: the radio's MP3s are still decoded there.
//
// The method is MIST, "Media Engine Injected Syscall using Transfer", by
// mcidclan (m-c/d, m-cid): restartMe, injectTask and runTask follow
// me-mist.c of https://github.com/mcidclan/psp-media-engine-mist and
// dmacplus.h of https://github.com/mcidclan/psp-media-engine-custom-core,
// under this license:
//
// Copyright (c) 2026 mcidclan (m-c/d, m-cid)
//
// Permission is hereby granted, free of charge, to any person obtaining a
// copy of this software and associated documentation files (the
// "Software"), to deal in the Software without restriction, including
// without limitation the rights to use, copy, modify, merge, publish,
// distribute, sublicense, and/or sell copies of the Software, and to permit
// persons to whom the Software is furnished to do so, subject to the
// following conditions:
//
// The above copyright notice and this permission notice shall be included
// in all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
// OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
// MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN
// NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
// DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
// OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE
// USE OR OTHER DEALINGS IN THE SOFTWARE.
#include <pspkernel.h>
#include "../pspmeshared.h"

PSP_MODULE_INFO("reVCme", 0x1006, 1, 0);
PSP_MAIN_THREAD_ATTR(0);

typedef unsigned int u32_;
#define hw(a) (*(volatile u32_*)(a))
#define SYNC() __asm__ volatile("sync")

static volatile PspMeShared *sh;	// (the game's, through uncached addresses)
static u32_ syscallTable;	// where the Media Engine's table is, in its own memory

static inline u32_
intrOff(void)
{
	u32_ v;
	__asm__ volatile("mfic %0, $0\n mtic $0, $0\n sync" : "=r"(v));
	return v;
}

static inline void
intrOn(u32_ v)
{
	__asm__ volatile("mtic %0, $0\n sync" : : "r"(v));
}

// Which of Sony's programs the Media Engine runs, by a word of it: the
// PSP-1000's and the PSP-2000's are the ones MIST knows. 0: another model,
// or no Media Engine at all (PS Vita, PPSSPP).
static u32_
findTable(void)
{
	u32_ word = hw(0x88300018);
	sh->coreWord = word;
	switch(word){
	case 0x279c1d44: return 0x0018a210;	// PSP-1000
	case 0x279c637c: return 0x003ce870;	// PSP-2000 and later
	}
	return 0;
}

// starts the Media Engine again, with the clock of its DMA on (that's how
// injectTask can reach its own memory)
static void
restartMe(void)
{
	u32_ intr = intrOff();
	hw(0xbfc0071c) = 0x71e6c;
	hw(0xbfc00704) = 0x1f;
	SYNC();
	hw(0xbfc00060) = 0x20090003;
	hw(0xbfc00064) = 0x3c048840;
	hw(0xbfc00068) = 0;
	SYNC();
	hw(0xbc10004c) |= 0x34;
	hw(0xbc10004c) = 0;
	SYNC();
	intrOn(intr);
}

// writes the address of the game's function into the table (one word, by
// DMA). Returns 0 when it got there.
static int
injectTask(void)
{
	int left = 100000;
	sh->dma[0] = 0x80000000 | sh->entry;
	SYNC();
	int state = sceKernelSuspendDispatchThread();
	u32_ intr = intrOff();
	hw(0xbc800190) = 0;
	hw(0xbc8001b0) = 0;
	hw(0xbc8001d0) = 0;
	SYNC();
	hw(0xbc800180) = (u32_)sh->dma & 0x1fffffff;
	hw(0xbc800184) = syscallTable + PSPME_INDEX*4;
	hw(0xbc800188) = 0;
	// one word to the Media Engine's side
	hw(0xbc80018c) = 1u<<31 | 1<<25 | 2<<21 | 2<<18 | 1<<15 | 1<<12 | 1;
	hw(0xbc800190) = 1;
	SYNC();
	while(hw(0xbc800190) & 1){
		SYNC();
		if(--left <= 0)
			break;
	}
	if(left <= 0)
		hw(0xbc800190) = 0;
	hw(0xbc800010) = 0xffffffff;
	hw(0xbc800008) = 0xffffffff;
	SYNC();
	intrOn(intr);
	sceKernelResumeDispatchThread(state);
	return left > 0 ? 0 : -1;
}

// calls it on the Media Engine and waits for it, asleep in between
static int
runTask(void)
{
	static unsigned int took[PSPME_SLOTS];
	unsigned int lastUs = took[sh->slot & (PSPME_SLOTS-1)];
	volatile u32_ *p = (volatile u32_*)0xbfc00600;
	unsigned int t0 = sceKernelGetSystemTimeLow(), t;
	int i, wait;

	p[0] = PSPME_INDEX;
	p[1] = 0;
	p[2] = PSPME_INDEX;
	p[3] = sh->param;
	p[4] = 0xC0FFEE;
	for(i = 5; i < 10; i++)
		p[i] = 0;
	hw(0xbfc00700) = 0;
	SYNC();
	hw(0xbd000004) = 5;	// memory writes out
	for(i = 0; i < 100000 && hw(0xbd000004) != 0; i++)
		SYNC();
	SYNC();
	hw(0xbc100044) = 1;	// the Media Engine's interrupt
	SYNC();

	// first about as long as it took last time, then in short steps
	wait = lastUs > 6000 ? 6000 : lastUs < 300 ? 300 : lastUs;
	for(;;){
		sceKernelDelayThread(wait);
		wait = 300;
		t = sceKernelGetSystemTimeLow() - t0;
		if(hw(0xbfc00700) == (u32_)PSPME_DONE)
			break;
		if(t > PSPME_TIMEOUT_US)
			return PSPME_ERR_TIMEOUT;
	}
	sh->us = t;
	took[sh->slot & (PSPME_SLOTS-1)] = t > 300 ? t - 200 : 300;	// (a little early, it creeps up otherwise)
	return PSPME_OK;
}

// at start, and again after sleep mode: Sony's side has started the Media
// Engine by then, with its own table and without the DMA's clock
static int
setUp(void)
{
	restartMe();
	sceKernelDelayThread(20000);
	if(injectTask() < 0)
		return PSPME_ERR_DMA;
	sceKernelDelayThread(2000);
	return PSPME_OK;
}

static int
service(SceSize args, void *argp)
{
	syscallTable = findTable();
	if(syscallTable == 0){
		sh->status = PSPME_ERR_MODEL;
		return 0;
	}
	sh->status = setUp();
	if(sh->status != PSPME_OK)
		return 0;
	for(;;){
		if(sceKernelWaitSema(sh->reqSema, 1, 0) < 0)
			return 0;
		int r;
		if(sh->op == PSPME_OP_SETUP)
			r = setUp();
		else
			r = runTask();
		sh->result = r;
		SYNC();
		sceKernelSignalSema(sh->doneSema, 1);
	}
	return 0;
}

// args: the address of the game's PspMeShared
int
module_start(SceSize args, void *argp)
{
	if(args < 4 || argp == 0)
		return -1;
	sh = (volatile PspMeShared*)(*(u32_*)argp | 0x40000000);
	if(sh->magic != PSPME_MAGIC)
		return -2;
	SceUID th = sceKernelCreateThread("reVCme", service, 0x10, 0x1000, 0, 0);
	if(th < 0)
		return th;
	return sceKernelStartThread(th, 0, 0);
}

int
module_stop(SceSize args, void *argp)
{
	return 0;
}
