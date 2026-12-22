// Characters' poses on the Media Engine, the PSP's second CPU (me_poses):
// the job and the function that does it. A pose is made here from nothing
// but the time and weight of each of the character's animations and their
// key frames, which nobody changes: the game's own state (its place in the
// key frames, CAnimBlendNode and CAnimBlendPlayer) is neither used nor
// moved on, as for characters off screen. The results go to the job's own
// memory and the game takes them over when it draws (skel/psp/pspposes.cpp).
//
// The animations may be removed, and their memory used for something else,
// while this reads them. So every pointer is checked before it's followed
// and every count before it's used; the pose is then nonsense, which the
// game finds out (the animation isn't on the character any more).
//
// The sums are the game's: CAnimBlendNode::FindKeyFrame and Update (the
// delta-compressed ones), CAnimBlendPlayer, CQuaternion::Slerp and
// FrameUpdateCallBackSkinned. tools/tests/anim compares the two.
#pragma once
#include <stdint.h>

#define POSEJOB_KIND 0x504F5345
#ifdef PSP_LITE
#define POSEJOB_MAX 20	// characters a frame
#else
#define POSEJOB_MAX 28
#endif
#define POSEJOB_MAXBONES 40
#define POSEJOB_MAXANIMS 6

// where things are in the game's classes (checked in pspposes.cpp; the test
// on a PC has its own)
#ifndef POSE_NODE_SIZE
#define POSE_NODE_SIZE 28	// CAnimBlendNode
#define POSE_NODE_SEQUENCE 20
#define POSE_SEQ_TYPE 4		// CAnimBlendSequence
#define POSE_SEQ_NUMFRAMES 32
#define POSE_SEQ_KEYFRAMES 40
#define POSE_FRAME_SIZE 24	// AnimBlendFrameData
#define POSE_FRAME_RESETPOS 4
#define POSE_VALID(p) ((uint32_t)(uintptr_t)(p) - 0x08800000u < 0x03700000u && ((uintptr_t)(p) & 3) == 0)
#endif

struct PoseAnim
{
	const uint8_t *nodes;	// CAnimBlendAssociation::nodes
	float time, blend;
	int32_t partial, repeat;
};

struct PoseChar
{
	const uint8_t *frames;	// CAnimBlendClumpData::frames
	int32_t numBones, numAnims;
	int32_t anyPartial;	// (updateData.foobar)
	PoseAnim anims[POSEJOB_MAXANIMS];
};

struct PoseBone
{
	float q[4];	// x y z w
	float t[3];
	uint32_t ok;	// 0: something was wrong
};

struct PoseJob
{
	uint32_t kind, numChars;
	const float *sinTable;	// CAnimBlendPlayer's
	PoseBone *out;		// POSEJOB_MAXBONES for each character (bone 0 isn't done)
	uint32_t pad0[12];
	// used by both CPUs past their caches
	volatile uint32_t cancel, finished;
	uint32_t pad1[14];
	PoseChar chars[POSEJOB_MAX];
} __attribute__((aligned(64)));

static inline PoseJob *poseJobLive(PoseJob *j) { return (PoseJob*)((uintptr_t)j | 0x40000000); }

#ifdef POSEJOB_RUN
static inline uint32_t poseU16(const uint8_t *&p) { uint32_t v = p[0] | p[1] << 8; p += 2; return v; }
static inline float
poseF32(const uint8_t *&p)
{
	union { uint32_t i; float f; } u;
	u.i = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
	p += 4;
	return u.f;
}
// (__builtin_sqrtf could call the C library)
static inline float
poseSqrt(float x)
{
#ifdef POSE_SQRT
	return POSE_SQRT(x);
#else
	float r;
	__asm__("sqrt.s %0, %1" : "=f"(r) : "f"(x));
	return r;
#endif
}

struct PoseKey
{
	uint32_t y, p, r;	// the angles (16 bits)
	bool neg;
	float t[3];
};

// CAnimBlendPlayer::FromSphericalFixed
static inline void
poseRotation(const float *lut, const PoseKey &k, float *q)
{
	const float inv128 = 1.0f / 128.0f;
	uint32_t i = k.y >> 7 & 511;
	float f = (float)(int)(k.y & 127) * inv128;
	float ys = lut[i] + f*(lut[i+1] - lut[i]);
	float yc = lut[i+128] + f*(lut[i+129] - lut[i+128]);
	i = k.p >> 7 & 511;
	f = (float)(int)(k.p & 127) * inv128;
	float ps = lut[i] + f*(lut[i+1] - lut[i]);
	float pc = lut[i+128] + f*(lut[i+129] - lut[i+128]);
	i = k.r >> 7 & 511;
	f = (float)(int)(k.r & 127) * inv128;
	float rs = lut[i] + f*(lut[i+1] - lut[i]);
	float rc = lut[i+128] + f*(lut[i+129] - lut[i+128]);
	float s = k.neg ? -1.0f : 1.0f;
	q[3] = yc*pc*s;
	q[0] = yc*ps*s;
	q[1] = ys*rc*s;
	q[2] = ys*rs*s;
}

static inline float
poseSin(float x)	// 0 to pi/2
{
	float x2 = x*x;
	return x*(1.0f + x2*(-1.6666667e-1f + x2*(8.3333333e-3f + x2*(-1.9841270e-4f + x2*(2.7557319e-6f - x2*2.5052108e-8f)))));
}

static inline float
poseAcos(float x)	// 0 to 1 (Abramowitz and Stegun 4.4.46)
{
	return poseSqrt(1.0f - x)*(1.5707963050f + x*(-0.2145988016f + x*(0.0889789874f + x*(-0.0501743046f +
		x*(0.0308918810f + x*(-0.0170881256f + x*(0.0066700901f - x*0.0012624911f)))))));
}

enum { POSE_ROT = 1, POSE_TRANS = 2, POSE_ROT_Y = 1<<8, POSE_ROT_P = 1<<9, POSE_ROT_R = 1<<10,
	POSE_TRANS_X = 1<<11, POSE_TRANS_LARGE = 1<<14, POSE_QUAT0_NEG = 1<<15 };

static inline uint32_t
poseAngle(const uint8_t *&p, uint32_t angle)
{
	uint32_t b = *p++;
	if(b == 128)
		return poseU16(p);
	return (angle + (int)(int8_t)b*8) & 0xFFFF;
}

// One bone of one animation at a time: its rotation and translation, not
// weighted yet. False: it has no key frames.
static bool
poseSequence(const float *lut, const uint8_t *data, uint32_t type, int32_t numFrames, float t, bool repeat, float *q, float *trans)
{
	PoseKey prev, next;
	float delta, remaining;
	const uint8_t *p, *afterStart;
	// CAnimBlendPlayer::SeekToStart
	p = data;
	float startTime = poseF32(p);
	p += 4;
	PoseKey start;
	start.t[0] = start.t[1] = start.t[2] = 0.0f;
	if(type & POSE_TRANS){
		for(int k = 0; k < 3; k++)
			start.t[k] = type & POSE_TRANS_LARGE ? poseF32(p) : (float)(int16_t)poseU16(p)*(1.0f/128.0f);
		p += type & POSE_TRANS_LARGE ? 12 : 6;
	}
	start.y = poseU16(p);
	start.p = poseU16(p);
	start.r = poseU16(p);
	start.neg = !!(type & POSE_QUAT0_NEG);
	afterStart = p;

	prev = next = start;
	delta = startTime;
	remaining = 0.0f;
	if(numFrames > 1){
		// CAnimBlendNode::FindKeyFrame
		int32_t frame = 0, guard = numFrames*2 + 4;
		if(t < 0.0f)
			t = 0.0f;
		for(;;){
			// CAnimBlendPlayer::DecodeFrame
			frame++;
			prev = next;
			if(type & POSE_ROT_Y) next.y = poseAngle(p, next.y);
			if(type & POSE_ROT_P) next.p = poseAngle(p, next.p);
			if(type & POSE_ROT_R) next.r = poseAngle(p, next.r);
			if(type & POSE_TRANS)
				for(int k = 0; k < 3; k++)
					if(type & (POSE_TRANS_X << k)){
						uint32_t b = *p++;
						if(b == 128){
							uint32_t d = poseU16(p);
							if(d != 32768)
								next.t[k] += (float)(int16_t)d*(1.0f/128.0f);
							else
								next.t[k] = poseF32(p);
						}else
							next.t[k] += (float)(int8_t)b*(1.0f/127.0f);
					}
			uint32_t packed = *p++;
			next.neg = !!(packed & 128);
			packed &= 127;
			delta = (float)(int)(packed == 127 ? poseU16(p) : packed)*(1.0f/256.0f);

			if(!(t > delta) || --guard <= 0){
				remaining = delta - t;
				if(remaining < 0.0f)
					remaining = 0.0f;
				break;
			}
			t -= delta;
			if(frame + 1 >= numFrames){
				if(!repeat)
					break;	// (the last key frame)
				frame = 0;
				next = start;
				p = afterStart;
			}
		}
	}

	// CAnimBlendNode::Update
	float f = delta == 0.0f ? 0.0f : (delta - remaining)/delta;
	if(type & POSE_TRANS)
		for(int k = 0; k < 3; k++)
			trans[k] = prev.t[k] + f*(next.t[k] - prev.t[k]);
	if(type & POSE_ROT){
		float a[4], b[4];
		poseRotation(lut, prev, a);
		poseRotation(lut, next, b);
		float c = a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
		float sign = 1.0f, wa, wb;
		if(c < 0.0f){
			c = -c;
			sign = -1.0f;
		}
		if(c > 0.99999f){
			wa = 1.0f - f;	// (hardly apart: as good as the sines, and no division by nearly 0)
			wb = f;
		}else{
			float theta = poseAcos(c), inv = 1.0f/poseSqrt(1.0f - c*c);
			wa = poseSin((1.0f - f)*theta)*inv;
			wb = poseSin(f*theta)*inv;
		}
		wb *= sign;
		for(int k = 0; k < 4; k++)
			q[k] = wa*a[k] + wb*b[k];
	}
	return true;
}

// FrameUpdateCallBackSkinned, for one bone
static void
poseBone(const float *lut, const PoseChar *c, int32_t bone, PoseBone *out)
{
	float rot[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, pos[3] = { 0.0f, 0.0f, 0.0f };
	float partials = 0.0f, transBlend = 0.0f;
	const uint8_t *seqs[POSEJOB_MAXANIMS];
	out->ok = 0;
	for(int32_t n = 0; n < c->numAnims; n++){
		const uint8_t *node = c->anims[n].nodes + bone*POSE_NODE_SIZE;
		if(!POSE_VALID(node))
			return;
		seqs[n] = *(const uint8_t *const*)(node + POSE_NODE_SEQUENCE);
		if(seqs[n] && !POSE_VALID(seqs[n]))
			return;
		if(c->anyPartial && seqs[n] && c->anims[n].partial)
			partials += c->anims[n].blend;
	}
	for(int32_t n = 0; n < c->numAnims; n++){
		if(seqs[n] == 0)
			continue;
		const PoseAnim *a = &c->anims[n];
		uint32_t type = *(const uint32_t*)(seqs[n] + POSE_SEQ_TYPE);
		int32_t numFrames = *(const int32_t*)(seqs[n] + POSE_SEQ_NUMFRAMES);
		const uint8_t *data = *(const uint8_t *const*)(seqs[n] + POSE_SEQ_KEYFRAMES);
		float q[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, t[3] = { 0.0f, 0.0f, 0.0f };
		float blend = a->partial ? a->blend : a->blend*(1.0f - partials);
		if(numFrames >= 1 && data && blend > 0.0f){
			if(!POSE_VALID(data) || numFrames > 4096)
				return;
			poseSequence(lut, data, type, numFrames, a->time, a->repeat != 0, q, t);
		}
		if(type & POSE_TRANS){
			for(int k = 0; k < 3; k++)
				pos[k] += t[k]*blend;
			transBlend += a->blend;
		}
		float s = rot[0]*q[0] + rot[1]*q[1] + rot[2]*q[2] + rot[3]*q[3] < 0.0f ? -blend : blend;
		for(int k = 0; k < 4; k++)
			rot[k] += q[k]*s;
	}
	float sq = rot[0]*rot[0] + rot[1]*rot[1] + rot[2]*rot[2] + rot[3]*rot[3];
	if(sq == 0.0f)
		rot[3] = 1.0f;
	else{
		float inv = 1.0f/poseSqrt(sq);
		for(int k = 0; k < 4; k++)
			rot[k] *= inv;
	}
	const float *reset = (const float*)(c->frames + bone*POSE_FRAME_SIZE + POSE_FRAME_RESETPOS);
	bool fine = true;
	for(int k = 0; k < 4; k++){
		out->q[k] = rot[k];
		if(!(rot[k] > -1.1f && rot[k] < 1.1f))
			fine = false;	// (also when it's not a number)
	}
	for(int k = 0; k < 3; k++){
		out->t[k] = transBlend*pos[k] + (1.0f - transBlend)*reset[k];
		if(!(out->t[k] > -100.0f && out->t[k] < 100.0f))
			fine = false;
	}
	out->ok = fine;
}

static void
poseChar(const float *lut, const PoseChar *c, PoseBone *out)
{
	bool there = POSE_VALID(c->frames);
	for(int32_t i = 1; i < c->numBones; i++)
		if(there)
			poseBone(lut, c, i, &out[i]);
		else
			out[i].ok = 0;
}
#endif
