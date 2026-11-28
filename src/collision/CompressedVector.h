#ifndef __GTA_COMPRESSEDVECTOR_H__
#define __GTA_COMPRESSEDVECTOR_H__

struct CompressedVector
{
#ifdef COMPRESSED_COL_VECTORS
	int16 x, y, z;
	CVector Get(void) const { return CVector(x, y, z)/128.0f; };
	static inline int16 PackCoord(float v) {
		float s = v * 128.0f;
		int32 iv = (int32)(s >= 0.0f ? s + 0.5f : s - 0.5f);
		if(iv < -32768) iv = -32768;
		else if(iv > 32767) iv = 32767;
		return (int16)iv;
	}
	void Set(float x, float y, float z) { this->x = PackCoord(x); this->y = PackCoord(y); this->z = PackCoord(z); };
#ifdef GTA_PS2
	void Unpack(uint128 &qword) const {
		__asm__ volatile (
			"lh      $8, 0(%1)\n"
			"lh      $9, 2(%1)\n"
			"lh      $10, 4(%1)\n"
			"pextlw  $10, $8\n"
			"pextlw  $2, $9, $10\n"
			"sq      $2, %0\n"
			: "=m" (qword)
			: "r" (this)
			: "$8", "$9", "$10", "$2"
		);
	}
#else
	void Unpack(int32 *qword) const {
		qword[0] = x;
		qword[1] = y;
		qword[2] = z;
		qword[3] = 0;	// junk
	}
#endif
#else
	float x, y, z;
	CVector Get(void) const { return CVector(x, y, z); };
	void Set(float x, float y, float z) { this->x = x; this->y = y; this->z = z; };
#endif
};

#endif // __GTA_COMPRESSEDVECTOR_H__
