// The second CPU's poses (me_poses, src/animation/pspposejob.h) against the
// game's own: random characters with random animations, played frame by
// frame with CAnimBlendNode and FrameUpdateCallBackSkinned, and each frame
// also made by poseBone() from nothing but the animations' times.
#include "common.h"
#include "RwHelper.h"
#include "AnimBlendClumpData.h"
#include "AnimBlendAssociation.h"
#include "RpAnimBlend.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>

// (the classes as this PC lays them out)
#define POSE_NODE_SIZE sizeof(CAnimBlendNode)
#define POSE_NODE_SEQUENCE offsetof(CAnimBlendNode, sequence)
#define POSE_SEQ_TYPE offsetof(CAnimBlendSequence, type)
#define POSE_SEQ_NUMFRAMES offsetof(CAnimBlendSequence, numFrames)
#define POSE_SEQ_KEYFRAMES offsetof(CAnimBlendSequence, keyFrames)
#define POSE_FRAME_SIZE sizeof(AnimBlendFrameData)
#define POSE_FRAME_RESETPOS offsetof(AnimBlendFrameData, resetPos)
#define POSE_VALID(p) ((p) != 0)
#define POSE_SQRT sqrtf
#define POSEJOB_RUN
#include "pspposejob.h"

void *RwMalloc(size_t size) { return malloc(size); }
void RwFree(void *p) { free(p); }
// (for the parts of FrameUpdate.cpp that aren't tested: models without a skin)
CAnimBlendClumpData::CAnimBlendClumpData(void) {}
CAnimBlendClumpData::~CAnimBlendClumpData(void) {}
RwMatrix *RwFrameGetMatrix(RwFrame*) { return nil; }
RwMatrix *RwMatrixUpdate(RwMatrix *m) { return m; }
void RwMatrixSetIdentity(RwMatrix*) {}
extern CAnimBlendClumpData *gpAnimBlendClump;
void FrameUpdateCallBackSkinned(AnimBlendFrameData *frame, void *arg);

static float rnd(float a, float b) { return a + (b - a)*(rand()%100001)/100000.0f; }

int main(void)
{
	srand(7);
	const int BONES = 32;
	double worstAng = 0, worstPos = 0;
	long poses = 0, off = 0;
	for(int run = 0; run < 400; run++){
		int numAnims = 1 + rand()%3;
		static CAnimBlendClumpData clump;
		static AnimBlendFrameData frames[BONES];
		static RpHAnimStdInterpFrame xf[BONES];
		memset(frames, 0, sizeof frames);
		for(int b = 0; b < BONES; b++){
			frames[b].hanimFrame = &xf[b];
			frames[b].resetPos.x = rnd(-1, 1); frames[b].resetPos.y = rnd(-1, 1); frames[b].resetPos.z = rnd(-1, 1);
		}
		gpAnimBlendClump = &clump;
		CAnimBlendAssociation *as = (CAnimBlendAssociation*)calloc(numAnims, sizeof(CAnimBlendAssociation));
		std::vector<float> length(numAnims);
		for(int n = 0; n < numAnims; n++){
			CAnimBlendAssociation *a = &as[n];
			a->nodes = (CAnimBlendNode*)calloc(BONES, sizeof(CAnimBlendNode));
			a->numNodes = BONES;
			a->blendAmount = numAnims == 1 ? 1.0f : rnd(0, 1);
			a->flags = ASSOC_RUNNING | (rand()%3 ? ASSOC_REPEAT : 0) | (n && rand()%2 ? ASSOC_PARTIAL : 0);
			int count = 12 + rand()%60;	// (shorter ones run out within a frame: both give up, each in its own place)
			std::vector<float> times(count);
			for(int i = 1; i < count; i++) times[i] = times[i-1] + (1 + rand()%40)/256.0f;	// (as kept: 1/256 s)
			length[n] = times[count-1];
			for(int b = 0; b < BONES; b++){
				a->nodes[b].Init();
				a->nodes[b].association = a;
				if(rand()%8 == 0) continue;	// a bone without this animation
				CAnimBlendSequence *s = new CAnimBlendSequence;
				bool still = rand()%6 == 0;
				bool trans = rand()%5 == 0;
				std::vector<CQuaternion> q(count); std::vector<CVector> p(count);
				CQuaternion c(rnd(-1,1), rnd(-1,1), rnd(-1,1), rnd(-1,1)); c.Normalise();
				float big = rand()%10 == 0 ? 1.5f : 0.3f;
				for(int i = 0; i < count; i++){
					if(!still){ c.x += rnd(-big,big); c.y += rnd(-big,big); c.z += rnd(-big,big); c.w += rnd(-big,big); c.Normalise(); }
					q[i] = c; p[i] = CVector(rnd(-1,1), rnd(-1,1), rnd(-1,1));
					if(i && DotProduct(q[i-1], q[i]) < 0.0f) q[i] = -q[i];
					if(still && i) p[i] = p[0];
				}
				s->numFrames = still && rand()%2 ? 1 : count;
				s->EncodeDeltaKeyframes(q.data(), p.data(), times.data(), s->numFrames, trans);
				a->nodes[b].sequence = s;
				a->nodes[b].FindKeyFrame(0.0f);
			}
		}
		for(int step = 0; step < 60; step++){
			AnimBlendFrameUpdateData ud;
			ud.foobar = 0;
			PoseChar pc;
			memset(&pc, 0, sizeof pc);
			pc.frames = (const uint8_t*)frames;
			pc.numBones = BONES; pc.numAnims = numAnims;
			float dt = rnd(0.01f, 0.09f);
			for(int n = 0; n < numAnims; n++){
				as[n].timeStep = dt;
				if(as[n].flags & ASSOC_PARTIAL) ud.foobar = 1;
				ud.nodes[n] = as[n].GetNode(0);
				pc.anims[n].nodes = (const uint8_t*)as[n].nodes;
				pc.anims[n].time = as[n].currentTime + dt;
				pc.anims[n].blend = as[n].blendAmount;
				pc.anims[n].partial = as[n].IsPartial();
				pc.anims[n].repeat = as[n].IsRepeating();
			}
			ud.nodes[numAnims] = nil;
			pc.anyPartial = ud.foobar;
			for(int b = 0; b < BONES; b++){
				FrameUpdateCallBackSkinned(&frames[b], &ud);
				PoseBone o;
				poseBone(CAnimBlendPlayer::SinTable(), &pc, b, &o);
				CQuaternion g(xf[b].q.imag.x, xf[b].q.imag.y, xf[b].q.imag.z, xf[b].q.real), m(o.q[0], o.q[1], o.q[2], o.q[3]);
				double d = fabs((double)g.x*m.x + (double)g.y*m.y + (double)g.z*m.z + (double)g.w*m.w);
				double dl = sqrt(pow(g.x-(d<0?-m.x:m.x),2) + pow(g.y-m.y,2) + pow(g.z-m.z,2) + pow(g.w-m.w,2));
				double dm = sqrt(pow(g.x+m.x,2) + pow(g.y+m.y,2) + pow(g.z+m.z,2) + pow(g.w+m.w,2));
				double ang = 2*fmin(dl, dm)*180/M_PI;
				double dp = sqrt(pow(xf[b].t.x-o.t[0],2) + pow(xf[b].t.y-o.t[1],2) + pow(xf[b].t.z-o.t[2],2));
				poses++;
				if(!o.ok || ang > 0.5 || dp > 0.01){
					if(++off <= 25) printf("  run %d step %d bone %d ok %d: %.2f deg, %.3f m\n", run, step, b, o.ok, ang, dp);
				}
				worstAng = fmax(worstAng, ang); worstPos = fmax(worstPos, dp);
			}
			// CAnimBlendAssociation::UpdateTime
			for(int n = 0; n < numAnims; n++){
				as[n].currentTime += dt;
				if(as[n].currentTime >= length[n]){
					if(as[n].IsRepeating()) as[n].currentTime -= length[n];
					else as[n].currentTime = length[n];
				}
			}
		}
	}
	printf("poses against the game's: %ld bones, %ld off, worst %.3f deg, %.4f m\n", poses, off, worstAng, worstPos);
	return off*1000 > poses;	// (rounding right at a key frame or the end)
}
