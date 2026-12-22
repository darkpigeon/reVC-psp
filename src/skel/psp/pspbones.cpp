// Characters' bones on the Media Engine, the PSP's second CPU (me_bones).
// When a scene starts being drawn, everyone in it has their pose: the
// skeletons of the characters to draw go to the other CPU as one job, which
// makes the GE commands with their bone matrices (pspskinjob.h) while this
// one draws the roads and buildings. It never waits for them: a character
// that isn't ready when it's drawn is done here, as without the setting.
#if defined(PSP) && !defined(N3DS)
#include "common.h"
#include <pspkernel.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include "Entity.h"
#include "Renderer.h"
#include "../../../vendor/librw/src/psp/rwpsp.h"
#include "../../../vendor/librw/src/psp/pspskinjob.h"
#include "pspme.h"

extern void pspLog(const char *str);
int pspMeBones;	// me_bones

static SkinJob *job;	// nil: not used
static uint32 *out;
static SceUID goSema = -1;
static volatile bool busy;	// from submitting it to the end of the job
static volatile bool taken;	// the Media Engine has it
static volatile int failed;
static bool submitted;
static uint32 profJobs, profUs, profSubmitUs, profLate, profBusy;

// waits for the Media Engine's turn and for the job, asleep
static int
bonesThread(SceSize, void*)
{
	for(;;){
		if(sceKernelWaitSema(goSema, 1, NULL) < 0)
			return 0;
		pspMeLock();
		if(!skinJobLive(job)->cancel){
			taken = true;	// (before the main thread, which has less priority, runs again)
			int r = pspMeRun(job, 1);
			if(r == PSPME_OK){
				profUs += pspMeLastUs();
				profJobs++;
			}else
				failed = r;
		}
		pspMeUnlock();
		busy = false;
	}
}

void
pspBonesStart(void)
{
	job = (SkinJob*)memalign(64, sizeof(SkinJob));
	out = (uint32*)memalign(64, SKINJOB_WORDS*4);
	goSema = sceKernelCreateSema("bonesgo", 0, 0, 1, NULL);
	// (above the main thread: it starts the job at once and sleeps)
	SceUID th = sceKernelCreateThread("bones", bonesThread, 0x13, 0x1000, PSP_THREAD_ATTR_USER, NULL);
	if(job == nil || out == nil || goSema < 0 || th < 0){
		free(job);
		free(out);
		job = nil;
		pspLog("second CPU: no memory for the characters' bones\n");
		return;
	}
	memset(job, 0, sizeof(*job));
	job->out = (uint32_t*)out;
	sceKernelDcacheWritebackInvalidateRange(job, sizeof(*job));
	sceKernelDcacheWritebackInvalidateRange(out, SKINJOB_WORDS*4);
	sceKernelStartThread(th, 0, NULL);
	char b[100];
	snprintf(b, sizeof(b), "second CPU: makes the characters' bones (%d KB)\n", (int)((sizeof(SkinJob) + SKINJOB_WORDS*4)/1024));
	pspLog(b);
}

void
pspBonesSubmit(void)
{
	if(job == nil)
		return;
	if(failed || rw::psp::skinJobBad){
		char b[120];
		if(failed)
			snprintf(b, sizeof(b), "second CPU: the bones' job failed (%d), they're made on the main CPU from now on\n", failed);
		else
			snprintf(b, sizeof(b), "second CPU: %d numbers of the bones were wrong, they're made on the main CPU from now on\n", (int)rw::psp::skinJobBad);
		pspLog(b);
		job = nil;	// (kept: a late answer may still write to it)
		return;
	}
	if(busy){
		profBusy++;
		return;
	}
	uint32 t0 = sceKernelGetSystemTimeLow();
	// the last frame's commands are in the same memory: the GE is through
	// with them once this frame is open
	rw::psp::ensureFrame();
	rw::psp::skinJobBegin(job);
	for(int i = 0; i < CRenderer::ms_nNoOfVisibleEntities; i++){
		CEntity *e = CRenderer::ms_aVisibleEntityPtrs[i];
		if(!e->IsPed() || e->m_rwObject == nil || RwObjectGetType(e->m_rwObject) != rpCLUMP)
			continue;
		rw::Clump *clump = (rw::Clump*)e->m_rwObject;
		FORLIST(lnk, clump->atomics)
			rw::psp::skinJobAdd(job, rw::Atomic::fromClump(lnk));
	}
	if(job->numChars < 3)
		return;	// (not worth it)
	SkinJob *live = skinJobLive(job);
	live->cancel = 0;
	live->finished = 0;
	sceKernelDcacheWritebackAll();	// (the job, skeletons and models)
	taken = false;
	busy = true;
	submitted = true;
	rw::psp::skinJob = job;
	sceKernelSignalSema(goSema, 1);
	profSubmitUs += sceKernelGetSystemTimeLow() - t0;
}

void
pspBonesEnd(void)
{
	if(!submitted)
		return;
	submitted = false;
	rw::psp::skinJob = nil;
	SkinJob *live = skinJobLive(job);
	if(live->finished >= job->numChars)
		return;
	// still at it, or not begun: the skeletons mustn't go while it reads them
	live->cancel = 1;
	__asm__ volatile("sync");
	if(!taken)
		return;	// (it won't start now)
	profLate++;
	for(int i = 0; i < 2000 && busy; i++)
		sceKernelDelayThread(100);
}

void
pspBonesLog(char *line, int size)
{
	line[0] = '\0';
	if(job == nil)
		return;
	uint32 *st = rw::psp::skinJobStats;
	uint32 n = profJobs ? profJobs : 1;
	snprintf(line, size, "PROF bones on the second CPU: %u.%u characters a frame, too early for %u.%u | jobs %u, %u us each (to the next 0.3 ms), listing them %u us, not done by the end %u, second CPU still busy %u\n",
		(unsigned)(st[0]/60), (unsigned)(st[0]*10/60%10), (unsigned)(st[1]/60), (unsigned)(st[1]*10/60%10),
		(unsigned)profJobs, (unsigned)(profUs/n), (unsigned)(profSubmitUs/n), (unsigned)profLate, (unsigned)profBusy);
	st[0] = st[1] = 0;
	profJobs = profUs = profSubmitUs = profLate = profBusy = 0;
}
#endif
