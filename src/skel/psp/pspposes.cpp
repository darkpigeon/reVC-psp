// Characters' poses on the Media Engine, the PSP's second CPU (me_poses).
// CWorld::Process moves everyone's animations on, then the characters whose
// pose is due go to the other CPU as one job (pspposejob.h) while this one
// does the peds, cars and collisions; CPed::PreRender takes the finished
// poses over. In between only the bones' own pose of the last frame is
// there, as for a character whose pose is skipped in crowd mode. A pose
// that isn't ready, or whose animations changed since, isn't used: the
// character keeps the last one for a frame. The player, anyone looking or
// aiming (the game turns bones on top of the pose) and anyone in a vehicle
// are posed here as before.
#if defined(PSP) && !defined(N3DS)
#include "common.h"
#include <pspkernel.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include "Timer.h"
#include "Ped.h"
#include "AnimBlendClumpData.h"
#include "AnimBlendAssociation.h"
#include "RpAnimBlend.h"
#include "../../animation/pspposejob.h"
#include "pspme.h"

extern void pspLog(const char *str);
// the job's function, on this CPU (audio/memix.cpp, with the rest of the
// Media Engine's code)
extern "C" void mePoseChar(const float *lut, const PoseChar *c, PoseBone *out);
int pspMePoses;	// me_poses

static_assert(sizeof(CAnimBlendNode) == POSE_NODE_SIZE && offsetof(CAnimBlendNode, sequence) == POSE_NODE_SEQUENCE &&
	offsetof(CAnimBlendSequence, type) == POSE_SEQ_TYPE && offsetof(CAnimBlendSequence, numFrames) == POSE_SEQ_NUMFRAMES &&
	offsetof(CAnimBlendSequence, keyFrames) == POSE_SEQ_KEYFRAMES && sizeof(AnimBlendFrameData) == POSE_FRAME_SIZE &&
	offsetof(AnimBlendFrameData, resetPos) == POSE_FRAME_RESETPOS && sizeof(PoseBone) == 32, "pspposejob.h");

static PoseJob *job;	// nil: not used
static PoseBone *out;
static SceUID goSema = -1;
static volatile bool busy;
static volatile int failed;
static int checks = 40, bad;	// poses still to be compared with this CPU's, numbers that were wrong
static uint32 stamp;	// the frame the job is of
static struct { CAnimBlendClumpData *clump; CAnimBlendAssociation *anims[POSEJOB_MAXANIMS]; CAnimBlendHierarchy *hiers[POSEJOB_MAXANIMS]; } owners[POSEJOB_MAX];
static uint32 profJobs, profUs, profChars, profUsed, profLate, profChanged, profFull, profBusy;

static int
posesThread(SceSize, void*)
{
	for(;;){
		if(sceKernelWaitSema(goSema, 1, NULL) < 0)
			return 0;
		pspMeLock();
		int r = pspMeRun(job, 2);
		if(r == PSPME_OK){
			profUs += pspMeLastUs();
			profJobs++;
		}else
			failed = r;
		pspMeUnlock();
		busy = false;
	}
}

void
pspPosesStart(void)
{
	const int outSize = POSEJOB_MAX*POSEJOB_MAXBONES*sizeof(PoseBone);
	job = (PoseJob*)memalign(64, sizeof(PoseJob));
	out = (PoseBone*)memalign(64, outSize);
	goSema = sceKernelCreateSema("posesgo", 0, 0, 1, NULL);
	SceUID th = sceKernelCreateThread("poses", posesThread, 0x13, 0x1000, PSP_THREAD_ATTR_USER, NULL);
	if(job == nil || out == nil || goSema < 0 || th < 0){
		free(job);
		free(out);
		job = nil;
		pspLog("second CPU: no memory for the characters' poses\n");
		return;
	}
	memset(job, 0, sizeof(*job));
	job->kind = POSEJOB_KIND;
	job->sinTable = CAnimBlendPlayer::SinTable();
	job->out = out;
	sceKernelDcacheWritebackInvalidateRange(job, sizeof(*job));
	sceKernelDcacheWritebackInvalidateRange(out, outSize);
	sceKernelStartThread(th, 0, NULL);
	char b[100];
	snprintf(b, sizeof(b), "second CPU: makes the characters' poses (%d KB)\n", (int)((sizeof(PoseJob) + outSize)/1024));
	pspLog(b);
}

// before the animations are moved on: may poses go to the Media Engine?
bool
pspPosesBegin(void)
{
	if(job == nil)
		return false;
	if(failed || bad){
		char b[120];
		if(failed)
			snprintf(b, sizeof(b), "second CPU: the poses' job failed (%d), they're made on the main CPU from now on\n", failed);
		else
			snprintf(b, sizeof(b), "second CPU: %d numbers of the poses were wrong, they're made on the main CPU from now on\n", bad);
		pspLog(b);
		job = nil;	// (kept: a late answer may still write to it)
		return false;
	}
	if(busy){
		profBusy++;
		return false;
	}
	job->numChars = 0;
	return true;
}

// a character's animations as they are for this frame's pose, from
// RpAnimBlendClumpUpdateAnimations; false: pose it here
bool
pspPoseAdd(CAnimBlendClumpData *clump, CAnimBlendAssociation **anims, int numAnims, int anyPartial)
{
	if(job->numChars >= POSEJOB_MAX || numAnims > POSEJOB_MAXANIMS || numAnims < 1 || clump->numFrames > POSEJOB_MAXBONES){
		profFull++;
		return false;
	}
	uint32 i = job->numChars++;
	PoseChar *c = &job->chars[i];
	owners[i].clump = clump;
	c->frames = (const uint8_t*)clump->frames;
	c->numBones = clump->numFrames;
	c->numAnims = numAnims;
	c->anyPartial = anyPartial;
	for(int n = 0; n < numAnims; n++){
		CAnimBlendAssociation *a = anims[n];
		owners[i].anims[n] = a;
		owners[i].hiers[n] = a->hierarchy;
		c->anims[n].nodes = (const uint8_t*)a->nodes;
		c->anims[n].time = a->IsRunning() ? a->currentTime + a->timeStep : a->currentTime;
		c->anims[n].blend = a->blendAmount;
		c->anims[n].partial = a->IsPartial();
		c->anims[n].repeat = a->IsRepeating();
	}
	return true;
}

// everyone's animations are done
void
pspPosesSubmit(void)
{
	stamp = CTimer::GetFrameCounter();
	if(job->numChars == 0)
		return;
	profChars += job->numChars;
	poseJobLive(job)->cancel = 0;
	poseJobLive(job)->finished = 0;
	sceKernelDcacheWritebackAll();	// (the job, animations and key frames)
	busy = true;
	sceKernelSignalSema(goSema, 1);
}

// The ped is about to be drawn: takes its pose over when there's one for
// this frame. False: its bones are as they were.
bool
pspPoseApply(CPed *ped)
{
	if(job == nil || stamp != CTimer::GetFrameCounter())
		return false;
	CAnimBlendClumpData *clump = *RPANIMBLENDCLUMPDATA(ped->GetClump());
	uint32 i;
	for(i = 0; i < job->numChars; i++)
		if(owners[i].clump == clump)
			break;
	if(i >= job->numChars)
		return false;
	owners[i].clump = nil;	// (once)
	if(poseJobLive(job)->finished <= i){
		profLate++;
		return false;
	}
	// The same animations still? (Else it may have read freed memory.) Or
	// did the ped start to look or aim: its bones were turned already
	const PoseChar *c = &job->chars[i];
	bool same = (const uint8_t*)clump->frames == c->frames && clump->numFrames == c->numBones &&
		!ped->bIsLooking && !ped->bIsRestoringLook && !ped->bIsAimingGun && !ped->bIsRestoringGun && !ped->bIsPointingGunAt;
	for(int n = 0; n < c->numAnims && same; n++){
		CAnimBlendLink *link;
		for(link = clump->link.next; link; link = link->next)
			if(CAnimBlendAssociation::FromLink(link) == owners[i].anims[n])
				break;
		same = link && owners[i].anims[n]->hierarchy == owners[i].hiers[n] &&
			(const uint8_t*)owners[i].anims[n]->nodes == c->anims[n].nodes;
	}
	const PoseBone *o = out + i*POSEJOB_MAXBONES;
	if(same){
		sceKernelDcacheInvalidateRange((void*)o, POSEJOB_MAXBONES*sizeof(PoseBone));
		for(int b = 1; b < c->numBones; b++)
			if(!o[b].ok)
				same = false;
	}
	if(!same){
		profChanged++;
		return false;
	}
	if(checks > 0){
		checks--;
		static PoseBone here[POSEJOB_MAXBONES];
		mePoseChar(job->sinTable, c, here);
		for(int b = 1; b < c->numBones; b++)
			if(memcmp(&here[b], &o[b], sizeof(PoseBone)) != 0)
				bad++;
	}
	for(int b = 1; b < c->numBones; b++){
		AnimBlendFrameData *f = &clump->frames[b];
		RpHAnimStdInterpFrame *x = f->hanimFrame;
		if((f->flag & AnimBlendFrameData::IGNORE_ROTATION) == 0){
			x->q.imag.x = o[b].q[0];
			x->q.imag.y = o[b].q[1];
			x->q.imag.z = o[b].q[2];
			x->q.real = o[b].q[3];
		}
		if((f->flag & AnimBlendFrameData::IGNORE_TRANSLATION) == 0){
			x->t.x = o[b].t[0];
			x->t.y = o[b].t[1];
			x->t.z = o[b].t[2];
		}
	}
	profUsed++;
	return true;
}

void
pspPosesLog(char *line, int size)
{
	line[0] = '\0';
	if(job == nil)
		return;
	uint32 n = profJobs ? profJobs : 1;
	snprintf(line, size, "PROF poses on the second CPU: %u.%u asked for a frame, %u.%u used, too late %u.%u, animations changed %u.%u, no room %u | jobs %u, %u us each (to the next 0.3 ms), second CPU still busy %u\n",
		(unsigned)(profChars/60), (unsigned)(profChars/6%10), (unsigned)(profUsed/60), (unsigned)(profUsed/6%10),
		(unsigned)(profLate/60), (unsigned)(profLate/6%10), (unsigned)(profChanged/60), (unsigned)(profChanged/6%10),
		(unsigned)profFull, (unsigned)profJobs, (unsigned)(profUs/n), (unsigned)profBusy);
	profJobs = profUs = profChars = profUsed = profLate = profChanged = profFull = profBusy = 0;
}
#endif
