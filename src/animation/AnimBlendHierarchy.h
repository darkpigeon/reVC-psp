#ifndef __GTA_ANIMBLENDHIERARCHY_H__
#define __GTA_ANIMBLENDHIERARCHY_H__

#include "templates.h"

#ifdef MoveMemory
#undef MoveMemory	// windows shit
#endif

class CAnimBlendSequence;

// A collection of sequences
class CAnimBlendHierarchy
{
public:
	char name[24];
	CAnimBlendSequence *sequences;
	int16 numSequences;
#ifndef ANIM_DELTA_COMPRESSION
	bool compressed;
	bool keepCompressed;
#endif
	float totalLength;
#ifndef ANIM_DELTA_COMPRESSION
	CLink<CAnimBlendHierarchy*> *linkPtr;
#endif

	CAnimBlendHierarchy(void);
	void Shutdown(void);
	void SetName(char *name);
	void CalcTotalTime(void);
#ifndef ANIM_DELTA_COMPRESSION
	void CalcTotalTimeCompressed(void);
	void RemoveQuaternionFlips(void);
#endif
	void RemoveAnimSequences(void);
#ifndef ANIM_DELTA_COMPRESSION
	void Uncompress(void);
	void RemoveUncompressedData(void);
#endif
	void MoveMemory(bool onlyone = false);
#ifndef ANIM_DELTA_COMPRESSION
	bool IsCompressed() { return !!compressed; };
#endif
};

#ifndef ANIM_DELTA_COMPRESSION
VALIDATE_SIZE(CAnimBlendHierarchy, 0x28);
#endif

#endif // __GTA_ANIMBLENDHIERARCHY_H__
