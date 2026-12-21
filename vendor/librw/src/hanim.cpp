#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <math.h>

#include "rwbase.h"
#include "rwerror.h"
#include "rwplg.h"
#include "rwpipeline.h"
#include "rwobjects.h"
#include "rwengine.h"
#include "rwanim.h"
#include "rwplugins.h"
#include "ps2/rwps2.h"
#include "ps2/rwps2plg.h"
#include "d3d/rwxbox.h"
#include "d3d/rwd3d8.h"
#include "d3d/rwd3d9.h"
#include "gl/rwwdgl.h"
#include "gl/rwgl3.h"
#include "psp/rwpsp.h"

#define PLUGIN_ID ID_HANIM

namespace rw {

int32 hAnimOffset;
bool32 hAnimDoStream = 1;

HAnimHierarchy*
HAnimHierarchy::create(int32 numNodes, int32 *nodeFlags, int32 *nodeIDs,
                       int32 flags, int32 maxKeySize)
{
	HAnimHierarchy *hier = (HAnimHierarchy*)rwMalloc(sizeof(*hier), MEMDUR_EVENT | ID_HANIM);
	if(hier == nil){
		RWERROR((ERR_ALLOC, sizeof(*hier)));
		return nil;
	}
	hier->interpolator = AnimInterpolator::create(numNodes, maxKeySize);

	hier->numNodes = numNodes;
	hier->flags = flags;
	hier->parentFrame = nil;
	hier->parentHierarchy = hier;
	if(hier->flags & NOMATRICES){
		hier->matrices = nil;
		hier->matricesUnaligned = nil;
	}else{
		hier->matricesUnaligned = rwNew(hier->numNodes*64 + 0xF, MEMDUR_EVENT | ID_HANIM);
		hier->matrices =
		  (Matrix*)(((uintptr)hier->matricesUnaligned + 0xF) & ~0xF);
	}
	hier->nodeInfo = rwNewT(HAnimNodeInfo, hier->numNodes, MEMDUR_EVENT | ID_HANIM);
	for(int32 i = 0; i < hier->numNodes; i++){
		if(nodeIDs)
			hier->nodeInfo[i].id = nodeIDs[i];
		else
			hier->nodeInfo[i].id = 0;
		hier->nodeInfo[i].index = i;
		if(nodeFlags)
			hier->nodeInfo[i].flags = nodeFlags[i];
		else
			hier->nodeInfo[i].flags = 0;
		hier->nodeInfo[i].frame = nil;
	}
	return hier;
}

void
HAnimHierarchy::destroy(void)
{
	this->interpolator->destroy();
	rwFree(this->matricesUnaligned);
	rwFree(this->nodeInfo);
	rwFree(this);
}

static Frame*
findById(Frame *f, int32 id)
{
	if(f == nil) return nil;
	HAnimData *hanim = HAnimData::get(f);
	if(hanim->id >= 0 && hanim->id == id) return f;
	Frame *ff = findById(f->next, id);
	if(ff) return ff;
	return findById(f->child, id);
}

static Frame*
findUnattachedById(HAnimHierarchy *hier, Frame *f, int32 id)
{
	if(f == nil) return nil;
	HAnimData *hanim = HAnimData::get(f);
	if(hanim->id >= 0 && hanim->id == id && hier->getIndex(f) == -1) return f;
	Frame *ff = findUnattachedById(hier, f->next, id);
	if(ff) return ff;
	return findUnattachedById(hier, f->child, id);
}

void
HAnimHierarchy::attachByIndex(int32 idx)
{
	int32 id = this->nodeInfo[idx].id;
//	Frame *f = findById(this->parentFrame, id);
	Frame *f = findUnattachedById(this, this->parentFrame, id);
	if(f)
		this->nodeInfo[idx].frame = f;
}

void
HAnimHierarchy::attach(void)
{
	for(int32 i = 0; i < this->numNodes; i++)
		this->attachByIndex(i);
}

int32
HAnimHierarchy::getIndex(int32 id)
{
	for(int32 i = 0; i < this->numNodes; i++)
		if(this->nodeInfo[i].id == id)
			return i;
	return -1;
}

int32
HAnimHierarchy::getIndex(Frame *f)
{
	for(int32 i = 0; i < this->numNodes; i++)
		if(this->nodeInfo[i].frame == f)
			return i;
	return -1;
}

HAnimHierarchy*
HAnimHierarchy::get(Frame *f)
{
	return HAnimData::get(f)->hierarchy;
}

HAnimHierarchy*
HAnimHierarchy::find(Frame *f)
{
	if(f == nil) return nil;
	HAnimHierarchy *hier = HAnimHierarchy::get(f);
	if(hier) return hier;
	hier = HAnimHierarchy::find(f->next);
	if(hier) return hier;
	return HAnimHierarchy::find(f->child);
}

static void hanimApplyCB(void *result, void *frame);

#if defined(RW_PSP) && !defined(N3DS)
// A bone's matrix in one go on the PSP's vector unit, as reVC-psp-DX does it:
// the rotation from the keyframe's quaternion, times the parent's matrix,
// with the keyframe's translation. Before, hanimApplyCB built the rotation
// into a temporary matrix (through a function pointer), copied it, and
// Matrix::mult multiplied it out: about a third of a character's skeleton
// time went to that shuffling. Checked against the FPU version at start
// (hanimVfpuSelfTest) and only used when it gives the same result;
// fast_bones=0 in psp_settings.txt turns it off.
bool32 hanimFastBones = 1;
static bool32 hanimVfpuOk = 0;

static void
boneMatrixVfpu(Matrix *dst, const HAnimInterpFrame *f, const Matrix *parent)
{
	__asm__ volatile(
		// the parent: C100 right, C110 up, C120 at, C130 pos
		"lv.s S100,  0(%2)\n" "lv.s S101,  4(%2)\n" "lv.s S102,  8(%2)\n"
		"lv.s S110, 16(%2)\n" "lv.s S111, 20(%2)\n" "lv.s S112, 24(%2)\n"
		"lv.s S120, 32(%2)\n" "lv.s S121, 36(%2)\n" "lv.s S122, 40(%2)\n"
		"lv.s S130, 48(%2)\n" "lv.s S131, 52(%2)\n" "lv.s S132, 56(%2)\n"
		// the quaternion x y z w (S000-S003), the translation (S010-S012)
		"lv.s S000, 0(%1)\n" "lv.s S001, 4(%1)\n" "lv.s S002, 8(%1)\n" "lv.s S003, 12(%1)\n"
		"lv.s S010, 16(%1)\n" "lv.s S011, 20(%1)\n" "lv.s S012, 24(%1)\n"
		// products: xx yy zz xy (S020-S023), yz zx wx wy (S030-S033), wz (S013)
		"vmul.s S020, S000, S000\n" "vmul.s S021, S001, S001\n" "vmul.s S022, S002, S002\n"
		"vmul.s S023, S000, S001\n" "vmul.s S030, S001, S002\n" "vmul.s S031, S002, S000\n"
		"vmul.s S032, S003, S000\n" "vmul.s S033, S003, S001\n" "vmul.s S013, S003, S002\n"
		"vone.s S303\n"	// 1.0
		// the rotation's rows: S310-S312 right, S320-S322 up, S330-S332 at
		// (only matrices 0-3, as in multVfpu; C300 is scratch)
		"vadd.s S310, S021, S022\n" "vadd.s S310, S310, S310\n" "vsub.s S310, S303, S310\n"	// 1-2(yy+zz)
		"vadd.s S311, S023, S013\n" "vadd.s S311, S311, S311\n"	// 2(xy+wz)
		"vsub.s S312, S031, S033\n" "vadd.s S312, S312, S312\n"	// 2(zx-wy)
		"vsub.s S320, S023, S013\n" "vadd.s S320, S320, S320\n"	// 2(xy-wz)
		"vadd.s S321, S020, S022\n" "vadd.s S321, S321, S321\n" "vsub.s S321, S303, S321\n"	// 1-2(xx+zz)
		"vadd.s S322, S030, S032\n" "vadd.s S322, S322, S322\n"	// 2(yz+wx)
		"vadd.s S330, S031, S033\n" "vadd.s S330, S330, S330\n"	// 2(zx+wy)
		"vsub.s S331, S030, S032\n" "vadd.s S331, S331, S331\n"	// 2(yz-wx)
		"vadd.s S332, S020, S021\n" "vadd.s S332, S332, S332\n" "vsub.s S332, S303, S332\n"	// 1-2(xx+yy)
		// rows times the parent
		"vscl.t C200, C100, S310\n" "vscl.t C300, C110, S311\n" "vadd.t C200, C200, C300\n"
		"vscl.t C300, C120, S312\n" "vadd.t C200, C200, C300\n"
		"vscl.t C210, C100, S320\n" "vscl.t C300, C110, S321\n" "vadd.t C210, C210, C300\n"
		"vscl.t C300, C120, S322\n" "vadd.t C210, C210, C300\n"
		"vscl.t C220, C100, S330\n" "vscl.t C300, C110, S331\n" "vadd.t C220, C220, C300\n"
		"vscl.t C300, C120, S332\n" "vadd.t C220, C220, C300\n"
		"vscl.t C230, C100, S010\n" "vscl.t C300, C110, S011\n" "vadd.t C230, C230, C300\n"
		"vscl.t C300, C120, S012\n" "vadd.t C230, C230, C300\n" "vadd.t C230, C230, C130\n"
		"sv.s S200,  0(%0)\n" "sv.s S201,  4(%0)\n" "sv.s S202,  8(%0)\n"
		"sv.s S210, 16(%0)\n" "sv.s S211, 20(%0)\n" "sv.s S212, 24(%0)\n"
		"sv.s S220, 32(%0)\n" "sv.s S221, 36(%0)\n" "sv.s S222, 40(%0)\n"
		"sv.s S230, 48(%0)\n" "sv.s S231, 52(%0)\n" "sv.s S232, 56(%0)\n"
		: : "r"(dst), "r"(&f->q), "r"(parent) : "memory");
	// as Matrix::mult leaves them: a copy of the rotation for an identity
	// parent, else the flags both have in common
	if(parent->flags & Matrix::IDENTITY)
		dst->flags = Matrix::TYPEORTHONORMAL;
	else
		dst->flags = Matrix::TYPEORTHONORMAL & parent->flags;
}

// the same on the FPU (what updateMatrices did before, step by step)
static void
boneMatrixFpu(Matrix *dst, HAnimInterpFrame *f, const Matrix *parent)
{
	Matrix animMat;
	hanimApplyCB(&animMat, f);
	Matrix::mult(dst, &animMat, parent);
}

// returns the number of mismatches (0 = the vector unit version is used)
int32
hanimVfpuSelfTest(void)
{
	uint32 seed = 54321;
	int32 bad = 0;
	for(int32 n = 0; n < 64 && !bad; n++){
		HAnimInterpFrame f;
		Matrix parent, r1, r2;
		float32 v[7];
		for(int32 i = 0; i < 7; i++){
			seed = seed*1103515245 + 12345;
			v[i] = ((int32)(seed >> 8 & 0xFFFF) - 32768) / 16384.0f;
		}
		float32 len = sqrtf(v[0]*v[0] + v[1]*v[1] + v[2]*v[2] + v[3]*v[3]);
		if(len < 0.01f) continue;
		f.q.x = v[0]/len; f.q.y = v[1]/len; f.q.z = v[2]/len; f.q.w = v[3]/len;
		f.t.x = v[4]; f.t.y = v[5]; f.t.z = v[6];
		float32 *fp = (float32*)&parent;
		for(int32 i = 0; i < 16; i++){
			seed = seed*1103515245 + 12345;
			fp[i] = ((int32)(seed >> 8 & 0xFFFF) - 32768) / 4096.0f;
		}
		parent.flags = n & 1 ? Matrix::TYPEORTHONORMAL : 0;
		if(n == 0) parent.setIdentity();
		memset(&r1, 0, sizeof(r1)); memset(&r2, 0, sizeof(r2));
		boneMatrixFpu(&r1, &f, &parent);
		boneMatrixVfpu(&r2, &f, &parent);
		float32 *x = (float32*)&r1, *y = (float32*)&r2;
		for(int32 i = 0; i < 16; i++){
			if((i & 3) == 3) continue;	// flags / padding
			float32 m = fabsf(x[i]) > 1.0f ? fabsf(x[i]) : 1.0f;
			if(fabsf(x[i] - y[i]) > m*1.0e-4f){ bad++; break; }
		}
		if(r1.flags != r2.flags) bad++;
	}
	hanimVfpuOk = bad == 0;
	return bad;
}
#endif

void
HAnimHierarchy::updateMatrices(void)
{
	// TODO: handle more (all!) cases

	Matrix rootMat, animMat;
	Matrix *curMat, *parentMat;
	Matrix **sp, *stack[64];
	Frame *frm, *parfrm;
	int32 i;
	AnimInterpolator *anim = this->interpolator;

	sp = stack;
	curMat = this->matrices;

	frm = this->parentFrame;
	if(frm && (parfrm = frm->getParent()) && !(this->flags&LOCALSPACEMATRICES))
		rootMat = *parfrm->getLTM();
	else
		rootMat.setIdentity();
	parentMat = &rootMat;
	*sp++ = parentMat;
	HAnimNodeInfo *node = this->nodeInfo;
#if defined(RW_PSP) && !defined(N3DS)
	bool32 fast = hanimFastBones && hanimVfpuOk && anim->applyCB == hanimApplyCB;
#endif
	for(i = 0; i < this->numNodes; i++){
#if defined(RW_PSP) && !defined(N3DS)
		if(fast)
			boneMatrixVfpu(curMat, (HAnimInterpFrame*)anim->getInterpFrame(i), parentMat);
		else
#endif
		{
		anim->applyCB(&animMat, anim->getInterpFrame(i));

		// TODO: here we could update local matrices

		Matrix::mult(curMat, &animMat, parentMat);
		}

		// TODO: here we could update LTM

		if(node->flags & PUSH)
			*sp++ = parentMat;
		parentMat = curMat;
		if(node->flags & POP)
			parentMat = *--sp;
		assert(sp >= stack);
		assert(sp <= &stack[64]);

		node++;
		curMat++;
	}
}

HAnimData*
HAnimData::get(Frame *f)
{
	return PLUGINOFFSET(HAnimData, f, hAnimOffset);
}

static void*
createHAnim(void *object, int32 offset, int32)
{
	HAnimData *hanim = PLUGINOFFSET(HAnimData, object, offset);
	hanim->id = -1;
	hanim->hierarchy = nil;
	return object;
}

static void*
destroyHAnim(void *object, int32 offset, int32)
{
	int i;
	HAnimData *hanim = PLUGINOFFSET(HAnimData, object, offset);
	if(hanim->hierarchy){
		for(i = 0; i < hanim->hierarchy->numNodes; i++)
			hanim->hierarchy->nodeInfo[i].frame = nil;
		if(object == hanim->hierarchy->parentFrame)
			hanim->hierarchy->destroy();
	}
	hanim->id = -1;
	hanim->hierarchy = nil;
	return object;
}

static void*
copyHAnim(void *dst, void *src, int32 offset, int32)
{
	int i;
	HAnimData *dsthanim = PLUGINOFFSET(HAnimData, dst, offset);
	HAnimData *srchanim = PLUGINOFFSET(HAnimData, src, offset);
	HAnimHierarchy *srchier, *dsthier;
	dsthanim->id = srchanim->id;
	dsthanim->hierarchy = nil;
	srchier = srchanim->hierarchy;
	if(srchier && !(srchier->flags & HAnimHierarchy::SUBHIERARCHY)){
		dsthier = HAnimHierarchy::create(srchier->numNodes, nil, nil, srchier->flags, srchier->interpolator->maxInterpKeyFrameSize);
		for(i = 0; i < dsthier->numNodes; i++){
			dsthier->nodeInfo[i].frame = nil;
			dsthier->nodeInfo[i].flags = srchier->nodeInfo[i].flags;
			dsthier->nodeInfo[i].index = srchier->nodeInfo[i].index;
			dsthier->nodeInfo[i].id = srchier->nodeInfo[i].id;
		}
		dsthanim->hierarchy = dsthier;
		dsthier->parentFrame = (Frame*)dst;
	}
	return dst;
}

static Stream*
readHAnim(Stream *stream, int32, void *object, int32 offset, int32)
{
	int32 ver, numNodes;
	HAnimData *hanim = PLUGINOFFSET(HAnimData, object, offset);
	ver = stream->readI32();
	assert(ver == 0x100);
	hanim->id = stream->readI32();
	numNodes = stream->readI32();
	if(numNodes != 0){
		int32 flags = stream->readI32();
		int32 maxKeySize = stream->readI32();
		// Sizes are fucked for 64 bit pointers but
		// AnimInterpolator::create() will take care of that
		int32 *nodeFlags = rwNewT(int32, numNodes,
			MEMDUR_FUNCTION | ID_HANIM);
		int32 *nodeIDs = rwNewT(int32, numNodes,
			MEMDUR_FUNCTION | ID_HANIM);
		for(int32 i = 0; i < numNodes; i++){
			nodeIDs[i] = stream->readI32();
			stream->readI32();	// index...unused
			nodeFlags[i] = stream->readI32();
		}
		hanim->hierarchy = HAnimHierarchy::create(numNodes,
			nodeFlags, nodeIDs, flags, maxKeySize);
		hanim->hierarchy->parentFrame = (Frame*)object;
		rwFree(nodeFlags);
		rwFree(nodeIDs);
	}
	return stream;
}

static Stream*
writeHAnim(Stream *stream, int32, void *object, int32 offset, int32)
{
	HAnimData *hanim = PLUGINOFFSET(HAnimData, object, offset);
	stream->writeI32(256);
	stream->writeI32(hanim->id);
	if(hanim->hierarchy == nil){
		stream->writeI32(0);
		return stream;
	}
	HAnimHierarchy *hier = hanim->hierarchy;
	stream->writeI32(hier->numNodes);
	stream->writeI32(hier->flags);
	stream->writeI32(hier->interpolator->maxInterpKeyFrameSize);
	for(int32 i = 0; i < hier->numNodes; i++){
		stream->writeI32(hier->nodeInfo[i].id);
		stream->writeI32(hier->nodeInfo[i].index);
		stream->writeI32(hier->nodeInfo[i].flags);
	}
	return stream;
}

static int32
getSizeHAnim(void *object, int32 offset, int32)
{
	HAnimData *hanim = PLUGINOFFSET(HAnimData, object, offset);
	if(!hAnimDoStream ||
	   (version >= 0x35000 && hanim->id == -1 && hanim->hierarchy == nil))
		return 0;
	if(hanim->hierarchy)
		return 12 + 8 + hanim->hierarchy->numNodes*12;
	return 12;
}

static void
hAnimFrameRead(Stream *stream, Animation *anim)
{
	HAnimKeyFrame *frames = (HAnimKeyFrame*)anim->keyframes;
	for(int32 i = 0; i < anim->numFrames; i++){
		frames[i].time = stream->readF32();
		stream->read32(&frames[i].q, 4*4);
		stream->read32(&frames[i].t, 3*4);
		int32 prev = stream->readI32()/0x24;
		frames[i].prev = &frames[prev];
	}
}

static void
hAnimFrameWrite(Stream *stream, Animation *anim)
{
	HAnimKeyFrame *frames = (HAnimKeyFrame*)anim->keyframes;
	for(int32 i = 0; i < anim->numFrames; i++){
		stream->writeF32(frames[i].time);
		stream->write32(&frames[i].q, 4*4);
		stream->write32(&frames[i].t, 3*4);
		stream->writeI32((frames[i].prev - frames)*0x24);
	}
}

static uint32
hAnimFrameGetSize(Animation *anim)
{
	return anim->numFrames*(4 + 4*4 + 3*4 + 4);
}

//void hanimBlendCB(void *out, void *in1, void *in2, float32 a);
//void hanimAddCB(void *out, void *in1, void *in2);
//void hanimMulRecipCB(void *frame, void *start);

static void
hanimApplyCB(void *result, void *frame)
{
	Matrix *m = (Matrix*)result;
	HAnimInterpFrame *f = (HAnimInterpFrame*)frame;
	m->rotate(f->q, COMBINEREPLACE);
	m->pos = f->t;
}

static void
hanimInterpCB(void *vout, void *vin1, void *vin2, float32 t, void*)
{
	HAnimInterpFrame *out = (HAnimInterpFrame*)vout;
	HAnimKeyFrame *in1 = (HAnimKeyFrame*)vin1;
	HAnimKeyFrame *in2 = (HAnimKeyFrame*)vin2;
assert(t >= in1->time && t <= in2->time);
	float32 a = (t - in1->time)/(in2->time - in1->time);
	out->t =  lerp(in1->t, in2->t, a);
	out->q = slerp(in1->q, in2->q, a);
}

static void*
hanimOpen(void *object, int32 offset, int32 size)
{
	AnimInterpolatorInfo *info = rwNewT(AnimInterpolatorInfo, 1, MEMDUR_GLOBAL | ID_HANIM);
	info->id = 1;
	info->interpKeyFrameSize = sizeof(HAnimInterpFrame);
	info->animKeyFrameSize = sizeof(HAnimKeyFrame);
	info->customDataSize = 0;
	info->applyCB = hanimApplyCB;
	info->blendCB = nil;
	info->interpCB = hanimInterpCB;
	info->addCB = nil;
	info->mulRecipCB = nil;
	info->streamRead = hAnimFrameRead;
	info->streamWrite = hAnimFrameWrite;
	info->streamGetSize = hAnimFrameGetSize;
	AnimInterpolatorInfo::registerInterp(info);
	return object;
}

static void*
hanimClose(void *object, int32 offset, int32 size)
{
	AnimInterpolatorInfo::unregisterInterp(AnimInterpolatorInfo::find(1));
	return object;
}


void
registerHAnimPlugin(void)
{
	Engine::registerPlugin(0, ID_HANIM, hanimOpen, hanimClose);
	hAnimOffset = Frame::registerPlugin(sizeof(HAnimData), ID_HANIM,
	                                    createHAnim,
	                                    destroyHAnim, copyHAnim);
	Frame::registerPluginStream(ID_HANIM,
	                            readHAnim,
	                            writeHAnim,
	                            getSizeHAnim);
}

}
