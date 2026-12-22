// shadowjob.h (the PSP's shadows, on either CPU) against the other versions'
// CShadows::CastShadowEntityXY, taken from Shadows.cpp by run.sh: random
// grounds and shadows. And waterjob.h against the PC's formulas.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include "shadowjob.h"
#include "waterjob.h"
typedef int32_t int32; typedef int16_t int16; typedef uint8_t uint8; typedef uint16_t uint16; typedef uint32_t uint32;
#define ASSERT(x)
#define nil nullptr
#define MASTER
template<class T> T Min(T a, T b) { return a < b ? a : b; }
template<class T> T Max(T a, T b) { return a > b ? a : b; }
static float Abs(float a) { return a < 0 ? -a : a; }
struct CVector { float x, y, z; CVector() : x(0), y(0), z(0) {} CVector(float a, float b, float c) : x(a), y(b), z(c) {} };
static CVector operator-(CVector a, CVector b) { return CVector(a.x-b.x, a.y-b.y, a.z-b.z); }
struct CVector2D { float x, y; CVector2D() {} CVector2D(float a, float b) : x(a), y(b) {} CVector2D(const CVector &v) : x(v.x), y(v.y) {} };
static CVector2D operator-(CVector2D a, CVector2D b) { return CVector2D(a.x-b.x, a.y-b.y); }
static float DotProduct2D(CVector2D a, CVector2D b) { return a.x*b.x + a.y*b.y; }
static float CrossProduct2D(CVector2D a, CVector2D b) { return a.x*b.y - a.y*b.x; }
static float DotProduct(CVector a, CVector b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
struct CColTriangle { uint16 a, b, c; uint8 surface; };
struct CompressedVector { int16 x, y, z; };
struct CColTrianglePlane { CVector n; void GetNormal(CVector &o) const { o = n; } };
struct Box { CVector min, max; };
struct CColModel {
	int numTriangles; CColTriangle *triangles; CompressedVector *vertices; CColTrianglePlane *trianglePlanes; Box boundingBox;
	void GetTrianglePoint(CVector &v, int i) const { v = CVector(vertices[i].x/128.0f, vertices[i].y/128.0f, vertices[i].z/128.0f); }
};
struct CCollision { static void CalculateTrianglePlanes(CColModel *m) {
	for(int i = 0; i < m->numTriangles; i++){
		CVector a, b, c; m->GetTrianglePoint(a, m->triangles[i].a); m->GetTrianglePoint(b, m->triangles[i].b); m->GetTrianglePoint(c, m->triangles[i].c);
		CVector p = c - a, q = b - a, n(p.y*q.z - p.z*q.y, p.z*q.x - p.x*q.z, p.x*q.y - p.y*q.x);
		float l = sqrtf(DotProduct(n, n)); if(l > 0) n = CVector(n.x/l, n.y/l, n.z/l);
		m->trianglePlanes[i].n = n;
	} } };
struct CEntity { CColModel *col; CVector right, forward, pos;
	CColModel *GetColModel() { return col; } const CVector &GetRight() { return right; } const CVector &GetForward() { return forward; } const CVector &GetPosition() { return pos; } };
struct CPolyBunch { CVector m_aVerts[7]; CPolyBunch *m_pNext; int16 m_nNumVerts; uint8 m_aU[7], m_aV[7]; };
typedef uint16 RwImVertexIndex;
struct RwIm3DVertex { float x, y, z, u, v; uint32 c; };
#define RwIm3DVertexSetRGBA(p, r, g, b, a) ((p)->c = (uint32)(uint8)(r) | (uint32)(uint8)(g)<<8 | (uint32)(uint8)(b)<<16 | (uint32)(uint8)(a)<<24)
#define RwIm3DVertexSetU(p, a) ((p)->u = (a))
#define RwIm3DVertexSetV(p, a) ((p)->v = (a))
#define RwIm3DVertexSetPos(p, a, b, d) ((p)->x = (a), (p)->y = (b), (p)->z = (d))
static RwImVertexIndex idxBuf[64]; static RwIm3DVertex vBuf[32]; static int nIdx;
static std::vector<ShadowVert> game;
struct RenderBuffer {
	static void StartStoring(int ni, int, RwImVertexIndex **i, RwIm3DVertex **v) { nIdx = ni; *i = idxBuf; *v = vBuf; }
	static void StopStoring() { for(int i = 0; i < nIdx; i++){ RwIm3DVertex &v = vBuf[idxBuf[i]]; game.push_back({ v.u, v.v, v.c, v.x, v.y, v.z }); } }
};
static RwImVertexIndex ShadowIndexList[24] = { 0,2,1, 0,3,2, 0,4,3, 0,5,4, 0,6,5, 0,7,6, 0,8,7, 0,9,8 };
struct CShadows { static CPolyBunch *pEmptyBunchList;
	static void CastShadowEntityXY(CEntity *pEntity, float, float, float, float, CVector *pPosn, float, float, float, float, int16, uint8, uint8, uint8, float, float, CPolyBunch **); };
CPolyBunch *CShadows::pEmptyBunchList;
#include "original.inc"

static float rnd(float a, float b) { return a + (b - a)*(rand()/(float)RAND_MAX); }

// what covers the ground: area, and the texture's and height's averages over it
struct Sum { double area, u, v, x, y, z; };
static Sum sum(const ShadowVert *v, size_t n)
{
	Sum s = {};
	for(size_t i = 0; i + 2 < n; i += 3){
		double a = fabs(((double)v[i+1].x-v[i].x)*((double)v[i+2].y-v[i].y) - ((double)v[i+1].y-v[i].y)*((double)v[i+2].x-v[i].x))/2;
		s.area += a;
		for(int k = 0; k < 3; k++){ s.u += a/3*v[i+k].u; s.v += a/3*v[i+k].v; s.x += a/3*v[i+k].x; s.y += a/3*v[i+k].y; s.z += a/3*v[i+k].z; }
	}
	return s;
}

int main()
{
	srand(7);
	double worstPos = 0, worstUV = 0; long verts = 0, casts = 0, differ = 0, pieces = 0; double worstArea = 0, areaAll = 0;
	for(int t = 0; t < 20000; t++){
		// a bumpy ground of up to 8x8 squares, some triangles upside down or upright
		int n = 1 + rand()%8; float cell = rnd(0.5f, 14.0f);
		std::vector<CompressedVector> vs; std::vector<CColTriangle> ts;
		float bump = rand()%3 == 0 ? 0 : rnd(0, 4);
		for(int i = 0; i <= n; i++) for(int j = 0; j <= n; j++)
			vs.push_back({ (int16)((i - n/2.0f)*cell*128), (int16)((j - n/2.0f)*cell*128), (int16)(rnd(-bump, bump)*128) });
		for(int i = 0; i < n; i++) for(int j = 0; j < n; j++){
			uint16 a = i*(n+1)+j, b = a+1, c = a+n+1, d = c+1;
			CColTriangle p = { a, b, d, 0 }, q = { a, d, c, 0 };
			if(rand()%12 == 0) std::swap(p.a, p.b);
			ts.push_back(p); ts.push_back(q);
		}
		std::vector<CColTrianglePlane> pl(ts.size());
		CColModel col; col.numTriangles = ts.size(); col.triangles = ts.data(); col.vertices = vs.data(); col.trianglePlanes = pl.data();
		float h = rnd(0, 6.2831853f);
		CEntity e; e.col = &col; e.right = CVector(cosf(h), sinf(h), 0); e.forward = CVector(-sinf(h), cosf(h), 0);
		e.pos = CVector(rnd(-1500, 1500), rnd(-1500, 1500), rnd(0, 40));
		CVector at(e.pos.x + rnd(-n*cell/2, n*cell/2), e.pos.y + rnd(-n*cell/2, n*cell/2), e.pos.z + rnd(-3, 8));
		float g = rnd(0, 6.2831853f), len = rnd(0.2f, 6), wid = rnd(0.2f, 6), zd = rnd(2, 15), sc = rand()%2 ? 1.0f : rnd(0.5f, 2);
		float fx = cosf(g)*len, fy = sinf(g)*len, sx = sinf(g)*wid, sy = -cosf(g)*wid;
		if(rand()%2) sx = -sx, sy = -sy;
		game.clear();
		CShadows::CastShadowEntityXY(&e, 0, 0, 0, 0, &at, fx, fy, sx, sy, 180, 10, 20, 30, zd, sc, nil);
		ShadowModel m = {};
		m.verts = (int16*)vs.data(); m.tris = (uint8*)ts.data(); m.numTris = ts.size();
		m.left = m.top = -1e6f; m.right = m.bottom = 1e6f; m.zMin = -1e6f; m.zMax = 1e6f;
		m.rx = e.right.x; m.ry = e.right.y; m.fx = e.forward.x; m.fy = e.forward.y; m.px = e.pos.x; m.py = e.pos.y; m.pz = e.pos.z;
		ShadowCast c = { at.x, at.y, at.z, fx, fy, sx, sy, zd, sc, 10u | 20u<<8 | 30u<<16 | 180u<<24, 1 };
		static ShadowVert out[60000]; ShadowWriter w = { out, 60000, 0, false, c.color, c.scale };
		shadowOnModel(&c, &m, at.x, at.y, at.z, w);
		casts++; verts += game.size();
		for(auto &v : game) v.x -= at.x, v.y -= at.y, v.z -= at.z;
		// what's covered, and with which part of the texture
		Sum A = sum(game.data(), game.size()), B = sum(out, w.count);
		areaAll += A.area;
		worstArea = std::max(worstArea, fabs(A.area - B.area));
		if(A.area > 0.05){
			worstPos = std::max({ worstPos, fabs(A.x-B.x)/A.area, fabs(A.y-B.y)/A.area, fabs(A.z-B.z)/A.area });
			worstUV = std::max({ worstUV, fabs(A.u-B.u)/A.area, fabs(A.v-B.v)/A.area });
		}
		// vertex by vertex where both cut it into the same pieces (slivers may differ)
		if(game.size() == w.count){
			for(size_t i = 0; i < w.count; i++){
				if(game[i].color != out[i].color){ printf("colour wrong\n"); return 1; }
				pieces += fabsf(game[i].x-out[i].x) < 0.02f && fabsf(game[i].y-out[i].y) < 0.02f && fabsf(game[i].z-out[i].z) < 0.05f && fabsf(game[i].u-out[i].u) < 0.02f && fabsf(game[i].v-out[i].v) < 0.02f;
			}
		}else
			differ++;
	}
	printf("shadows: %ld of them, %ld vertices, %.0f m2; worst: area %.4f m2, place %.4f m, texture %.4f; %ld vertices the same, %ld shadows cut into other pieces\n",
		casts, verts, areaAll, worstArea, worstPos, worstUV, pieces, differ);
	if(worstArea > 0.02 || worstPos > 0.02 || worstUV > 0.01 || differ > casts/50 || verts < 100000 || pieces < verts*0.97)
		return printf("FAILED\n"), 1;

	// room: never past the end, and it says so
	// waves
	static WaterJob job; static WaterVert wave[WATER_WAVE_VERTS], mask[WATER_MASK_VERTS + 1];
	waterStart(&job); job.waveOut = wave; job.maskOut = mask; job.color = 200u<<24 | 0x102030;
	double worst = 0, meet = 0; int sparks = 0;
	for(int f = 0; f < 3000; f++){
		job.angle = fmodf(f*0.05f, 6.2831853f); job.wind = rnd(0, 1); job.texU = rnd(0, 1); job.texV = rnd(0, 1);
		job.mask = 1; job.secX = rand()%16; job.secY = rand()%16; job.maskU = rnd(0, 1); job.maskV = rnd(0, 1);
		job.fadeX = job.fadeY = f%3 == 0 ? 16.0f : f%3 == 1 ? 6.4f : 25.6f; job.spark = rand();
		job.minSparkZ = (job.wind*0.1f + 0.05f + job.wind*0.4f + 0.2)*0.98f;
		mask[WATER_MASK_VERTS].color = 0xDEADBEEF;
		waterRun(&job);
		if(mask[WATER_MASK_VERTS].color != 0xDEADBEEF) return printf("past the end\n"), 1;
		sparks += job.numSparks;
		const float k = 80.0f/32768;
		for(int i = 0; i < 17; i++) for(int j = 0; j < 17; j++){
			int n = i*17 + j;
			double x = i == 16 ? 0 : job.x[n]*0.5, y = j == 16 ? 0 : job.y[n]*0.5;
			double z = (job.wind*0.4 + 0.2)*sin((y + x)*(2*M_PI/16) + job.angle) + (job.wind*0.1 + 0.05)*sin((y - x)*(2*M_PI/(16*0.03)) + job.angle);
			worst = std::max(worst, fabs(z - wave[n].z*k));
			if(fabs(job.x[n] - i*2) > 1.0 || fabs(job.y[n] - j*2) > 1.0) return printf("a point wandered off\n"), 1;
			if(wave[n].color != (0x102030u | (200u*192/255)<<24)) return printf("wave colour wrong\n"), 1;
			if(j < 16) meet = std::max({ meet, fabs(wave[j].z*k - wave[16*17+j].z*k), fabs(wave[j*17].z*k - wave[j*17+16].z*k) });
		}
		// the 33x33 square as RenderWavyMask fills it
		auto round = [](int v) { while(v < 0) v += 16; while(v > 16) v -= 16; return v; };
		int idxX = round(job.secX - 1);
		for(int i = 0; i < 17; i++){
			int idxY = round(job.secY - 1);
			if(++idxX > 16) idxX -= 16;
			for(int j = 0; j < 17; j++){
				if(++idxY > 16) idxY -= 16;
				int s = idxY + 17*idxX;
				for(int q = 0; q < 4; q++){
					int I = i + (q & 1 ? 16 : 0), J = j + (q & 2 ? 16 : 0);
					WaterVert &v = mask[I*33 + J];
					double x = job.x[s] - idxX*2 + I*2, y = job.y[s] - idxY*2 + J*2;
					double al = std::max(0.0, 200 - 200*0.4/16*(fabs(I - job.fadeX) + fabs(J - job.fadeY)));
					if(fabs(v.x*k - x) > 0.005 || fabs(v.y*k - y) > 0.005 || fabs(v.z*k - job.z[s]) > 0.005 ||
					   fabs((v.color >> 24) - al*192/255) > 1.6 || fabs(v.u*8/32768.0 - (job.maskU + I*0.125)) > 0.001 || fabs(v.v*8/32768.0 - (job.maskV + J*0.125)) > 0.001)
						return printf("mask %d,%d: %f %f %f\n", I, J, v.x*k - x, v.y*k - y, v.z*k - job.z[s]), 1;
				}
			}
		}
	}
	printf("waves: 3000 frames, worst height %.4f m off, neighbouring squares meet within %.4f m, %d glints\n", worst, meet, sparks);
	return worst > 0.006 || meet > 0.006 || sparks == 0 ? printf("FAILED\n"), 1 : 0;
}
