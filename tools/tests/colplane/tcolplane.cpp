// The PSP's 8-byte collision planes (ColTriangle.h/.cpp, PSP) against the
// float ones on random triangles made of 16-bit collision points: how far
// the plane is off at the corners, and whether the projection (dir) and the
// side a point is on agree.
#include "common.h"
#include "ColTriangle.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>

static float frand(float a, float b){ return a + (b-a)*(rand()/(float)RAND_MAX); }
// (a 16-bit collision point: within +-256 m, in steps of 1/128 m)
static float cl(float f){ return f > 255.0f ? 255.0f : f < -255.0f ? -255.0f : f; }
static CVector q(CVector v){ CompressedVector c; c.Set(cl(v.x), cl(v.y), cl(v.z)); return c.Get(); }

int main(void){
	srand(7);
	double worst = 0, worstFar = 0, worstSmall = 0; int dirDiff = 0, dirDiffClear = 0, sideDiff = 0, sideTests = 0, n = 200000;
	for(int t = 0; t < n; t++){
		float R = t < n/2 ? 30.0f : 250.0f;	// small models / huge map pieces
		CVector c(frand(-R,R), frand(-R,R), frand(-R,R));
		float s = frand(0.2f, t % 10 == 0 ? 100.0f : 8.0f);
		CVector a = q(c + CVector(frand(-s,s), frand(-s,s), frand(-s,s)));
		CVector b = q(c + CVector(frand(-s,s), frand(-s,s), frand(-s,s)));
		CVector cc = q(c + CVector(frand(-s,s), frand(-s,s), frand(-s,s)));
		CVector nrm = CrossProduct(cc-a, b-a);
		if(nrm.Magnitude() < 1e-3f) continue;
		nrm.Normalise();
		float dist = DotProduct(nrm, a);
		CColTrianglePlane p; p.Set(a, b, cc);
		float e = Max(Max(fabsf(p.CalcPoint(a)), fabsf(p.CalcPoint(b))), fabsf(p.CalcPoint(cc)));
		if(e > worst) worst = e;
		if(R > 100 && e > worstFar) worstFar = e;
		if(s <= 8.0f && e > worstSmall) worstSmall = e;
		// projection axis
		CVector an(fabsf(nrm.x), fabsf(nrm.y), fabsf(nrm.z));
		uint8 dir = an.x > an.y && an.x > an.z ? (nrm.x < 0 ? DIR_X_NEG : DIR_X_POS) :
			an.y > an.z ? (nrm.y < 0 ? DIR_Y_NEG : DIR_Y_POS) : (nrm.z < 0 ? DIR_Z_NEG : DIR_Z_POS);
		if(dir != p.GetDir()){
			dirDiff++;
			float m = Max(Max(an.x, an.y), an.z), second = an.x + an.y + an.z - m - Min(Min(an.x, an.y), an.z);
			if(m - second > 0.001f) dirDiffClear++;
		}
		// side of points 2 cm or more off the plane
		for(int k = 0; k < 4; k++){
			CVector pt = c + CVector(frand(-s,s), frand(-s,s), frand(-s,s));
			float exact = DotProduct(nrm, pt) - dist;
			if(fabsf(exact) < 0.02f) continue;
			sideTests++;
			if((exact > 0) != (p.CalcPoint(pt) > 0)) sideDiff++;
		}
	}
	printf("size %d bytes; plane off at the corners: worst %.1f mm for triangles up to ~14 m, %.1f mm for any (up to ~170 m), %.1f mm far from the centre\n",
		(int)sizeof(CColTrianglePlane), worstSmall*1000, worst*1000, worstFar*1000);
	printf("projection differs in %d triangles, %d of them not near a tie; wrong side for %d of %d points 2 cm or more off\n",
		dirDiff, dirDiffClear, sideDiff, sideTests);
	return (dirDiffClear == 0 && sideDiff == 0 && worstSmall < 0.01 && worst < 0.03) ? 0 : 1;
}
