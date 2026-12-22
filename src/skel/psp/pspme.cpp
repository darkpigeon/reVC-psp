// The Media Engine, the PSP's second CPU: the game's side. It has no
// operating system and no vector unit, can't call the game or the system,
// and doesn't see what is still in the main CPU's cache. So it's given
// whole jobs: data in memory, a function that only computes (memix.cpp),
// the result back in memory. The kernel module (meprx/) does what only the
// kernel may. Not on the PS Vita: it has no Media Engine.
#if defined(PSP) && !defined(N3DS)
#include "common.h"
#include <pspkernel.h>
#include <psppower.h>
#include <psputils.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "pspme.h"

extern bool pspOnDisc;
extern void pspLog(const char *s);
extern const char *pspUserPath(const char *name);
extern "C" int scePowerGetResumeCount(void);	// (not in the SDK's header)

// the kernel module, built with the game (src/CMakeLists.txt)
__asm__(
	".section .rodata\n"
	".balign 64\n"
	".globl pspMePrx\n"
	"pspMePrx:\n"
	".incbin \"" PSP_ME_PRX_PATH "\"\n"
	".globl pspMePrxEnd\n"
	"pspMePrxEnd:\n"
	".byte 0\n"
	".previous\n"
);
extern "C" const unsigned char pspMePrx[], pspMePrxEnd[];

static PspMeShared shared __attribute__((aligned(64)));
#define SH ((volatile PspMeShared*)((uintptr)&shared | 0x40000000))	// (uncached)
static SceUID meLock = -1;
static int resumeCount;

void pspMeLock(void) { if(meLock >= 0) sceKernelWaitSema(meLock, 1, NULL); }
void pspMeUnlock(void) { if(meLock >= 0) sceKernelSignalSema(meLock, 1); }
unsigned int pspMeCoreWord(void) { return SH->coreWord; }
unsigned int pspMeLastUs(void) { return SH->us; }
volatile unsigned int pspMeRestarts;

static SceUID
loadModule(void)
{
	char cwd[160], path[200];
	if(pspOnDisc)
		snprintf(cwd, sizeof(cwd), "%s", pspUserPath(""));
	else if(getcwd(cwd, sizeof(cwd)) == nil)
		return -1;
	int cl = strlen(cwd);
	if(cl > 0 && cwd[cl-1] == '/')
		cwd[cl-1] = '\0';
	snprintf(path, sizeof(path), "%s/revcme.prx", cwd);
	SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
	if(fd >= 0){
		sceIoWrite(fd, pspMePrx, pspMePrxEnd - pspMePrx);
		sceIoClose(fd);
	}
	return sceKernelLoadModule(path, 0, nil);
}

int
pspMeStart(void *entry)
{
	memset(&shared, 0, sizeof(shared));
	shared.magic = PSPME_MAGIC;
	shared.entry = (unsigned int)(uintptr)entry;
	shared.reqSema = sceKernelCreateSema("mereq", 0, 0, 1, NULL);
	shared.doneSema = sceKernelCreateSema("medone", 0, 0, 1, NULL);
	meLock = sceKernelCreateSema("melock", 0, 1, 1, NULL);
	if(shared.reqSema < 0 || shared.doneSema < 0 || meLock < 0)
		return PSPME_ERR_MODULE;
	sceKernelDcacheWritebackInvalidateAll();	// (from here on only through SH)
	SceUID mod = loadModule();
	if(mod < 0)
		return PSPME_ERR_MODULE;
	unsigned int arg = (unsigned int)(uintptr)&shared;
	int status = -1;
	if(sceKernelStartModule(mod, sizeof(arg), &arg, &status, nil) < 0 || status < 0)
		return PSPME_ERR_MODULE;
	for(int i = 0; i < 100 && SH->status == 0; i++)
		sceKernelDelayThread(5000);
	resumeCount = scePowerGetResumeCount();
	return SH->status == 0 ? PSPME_ERR_MODULE : SH->status;
}

static int
request(int op, void *param, int slot)
{
	SH->op = op;
	SH->slot = slot;
	SH->param = (unsigned int)(uintptr)param;
	SH->result = 0;
	__asm__ volatile("sync");
	sceKernelSignalSema(SH->reqSema, 1);
	SceUInt timeout = 3*PSPME_TIMEOUT_US;
	if(sceKernelWaitSema(SH->doneSema, 1, &timeout) < 0)
		return PSPME_ERR_TIMEOUT;
	return SH->result;
}

int
pspMeRun(void *param, int slot)
{
	int r = PSPME_OK;
	// no sleep mode in the middle of a job
	scePowerLock(0);
	int n = scePowerGetResumeCount();
	if(n != resumeCount){
		// woken from sleep mode
		resumeCount = n;
		r = request(PSPME_OP_SETUP, nil, 0);
		pspMeRestarts++;
		char b[80];
		snprintf(b, sizeof(b), "second CPU: started again after sleep mode (%d)\n", r);
		pspLog(b);
	}
	if(r == PSPME_OK)
		r = request(PSPME_OP_RUN, param, slot);
	scePowerUnlock(0);
	return r;
}
#endif
