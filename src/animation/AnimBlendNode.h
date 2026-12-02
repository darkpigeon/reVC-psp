#ifndef __GTA_ANIMBLENDNODE_H__
#define __GTA_ANIMBLENDNODE_H__

#include "AnimBlendSequence.h"

class CAnimBlendAssociation;

// The interpolated state between two key frames in a sequence
class CAnimBlendNode
{
public:
	// for slerp
	float theta;		// angle between quaternions
	float invSin;		// 1/Sin(theta)
	// indices into array in sequence
	int32 frameA;		// next key frame
#ifdef ANIM_DELTA_COMPRESSION
	float remainingTime;	// time until frames have to advance
	CAnimBlendPlayer *player;
	CAnimBlendSequence *sequence;
	CAnimBlendAssociation *association;

	void Init(void);
	void Destroy(void);
	bool Update(CVector &trans, CQuaternion &rot, float weight);
	void Advance(void);
	bool NextKeyFrame(void);
	bool FindKeyFrame(float t);
	void CalcDeltas(void);
	void GetCurrentTranslation(CVector &trans, float weight);
	void GetEndTranslation(CVector &trans, float weight);
#else
	int32 frameB;		// previous key frame
	float remainingTime;	// time until frames have to advance
	CAnimBlendSequence *sequence;
	CAnimBlendAssociation *association;

	void Init(void);
	bool Update(CVector &trans, CQuaternion &rot, float weight);
	void Advance(void);
	bool UpdateCompressed(CVector &trans, CQuaternion &rot, float weight);
	bool NextKeyFrame(void);
	bool NextKeyFrameCompressed(void);
	bool FindKeyFrame(float t);
	bool SetupKeyFrameCompressed(void);
	void CalcDeltas(void);
	void CalcDeltasCompressed(void);
	void GetCurrentTranslation(CVector &trans, float weight);
	void GetCurrentTranslationCompressed(CVector &trans, float weight);
	void GetEndTranslation(CVector &trans, float weight);
	void GetEndTranslationCompressed(CVector &trans, float weight);
#endif
};


VALIDATE_SIZE(CAnimBlendNode, 0x1C);

#endif // __GTA_ANIMBLENDNODE_H__
