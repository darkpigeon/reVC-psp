// Shadows on the ground: the sums that cut a shadow (a flat rectangle, seen
// from above) along the triangles of a building's collision model, and the
// job that has them done on the Media Engine, the PSP's second CPU
// (me_shadows, skel/psp/pspscene.cpp). Shadows.cpp uses the same function on
// the main CPU. What it makes is what CShadows::CastShadowEntityXY makes in
// the other versions (tools/tests/shadows compares them), but the triangles
// that can't be under the shadow are found with whole numbers first, and the
// few that are left get their plane worked out here: the model's kept planes
// (CalculateTrianglePlanes) aren't needed.
#pragma once
#include <stdint.h>

#define SHADOWJOB_KIND 0x53484144
#define SHADOWJOB_MAX 48	// shadows (MAX_STOREDSHADOWS)
#ifdef PSP_LITE
#define SHADOWJOB_MODELS 96	// buildings near them
#define SHADOWJOB_VERTS 1536	// 36 KB
#else
#define SHADOWJOB_MODELS 160
#define SHADOWJOB_VERTS 2730
#endif
#define SHADOW_RAISE 0.03f	// above the ground

// a building's collision model, where it stands
struct ShadowModel
{
	const int16_t *verts;	// CompressedVector: x y z, 1/128 m
	const uint8_t *tris;	// CColTriangle: three uint16, then the surface
	int32_t numTris;
	float left, right, top, bottom;	// bounds in the world (GetBoundRect: top < bottom)
	float zMin, zMax;
	float rx, ry, fx, fy;	// its right and forward (buildings stand upright)
	float px, py, pz;
	int32_t noShadows;	// bDontCastShadowsOn
};
#define SHADOW_TRI_SIZE 8

struct ShadowCast
{
	float x, y, z;
	float frontX, frontY, sideX, sideY;	// half its length and width
	float zDist;		// how far down it reaches
	float scale;		// of the texture
	uint32_t color;		// r g b a
	int32_t onBuildings;	// also on models that don't take shadows
};

struct ShadowVert	// what the GE draws (GeVert3D, pspdevice.cpp)
{
	float u, v;
	uint32_t color;
	float x, y, z;
};

struct ShadowPoint { float x, y, z, u, v; };	// (x and y in the model's axes until the end)

static inline int32_t
shadowFloor(float f)
{
	int32_t i = (int32_t)f;
	return (float)i > f ? i - 1 : i;
}

static inline int32_t
shadowCeil(float f)
{
	int32_t i = (int32_t)f;
	return (float)i < f ? i + 1 : i;
}

// cuts off what's on the wrong side of the line from (ax, ay) along (dx, dy)
static inline int32_t
shadowCut(const ShadowPoint *in, int32_t n, ShadowPoint *out, float ax, float ay, float dx, float dy)
{
	if(n == 0)
		return 0;
	int32_t k = 0;
	float first = (in[0].x - ax)*dy - (in[0].y - ay)*dx;
	float cur = first;
	for(int32_t i = 0; i < n; i++){
		const ShadowPoint *a = &in[i], *b = i+1 < n ? &in[i+1] : &in[0];
		float next = i+1 < n ? (b->x - ax)*dy - (b->y - ay)*dx : first;
		if(cur > 0.0f)
			out[k++] = *a;
		if((cur > 0.0f) != (next > 0.0f)){
			float c = cur < 0.0f ? -cur : cur, d = next < 0.0f ? -next : next;
			float t = c/(c + d), s = 1.0f - t;
			out[k].x = s*a->x + t*b->x;
			out[k].y = s*a->y + t*b->y;
			out[k].u = s*a->u + t*b->u;
			out[k].v = s*a->v + t*b->v;
			k++;
		}
		cur = next;
	}
	return k;
}

// Is the model under the shadow? (CastShadowSectorList)
static inline bool
shadowReaches(const ShadowCast *c, const ShadowModel *m)
{
	if(m->noShadows && !c->onBuildings)
		return false;
	float w = (c->frontX < 0.0f ? -c->frontX : c->frontX) + (c->sideX < 0.0f ? -c->sideX : c->sideX);
	float h = (c->frontY < 0.0f ? -c->frontY : c->frontY) + (c->sideY < 0.0f ? -c->sideY : c->sideY);
	return c->x - w < m->right && c->x + w > m->left &&
		c->y - h < m->bottom && c->y + h > m->top &&
		c->z - c->zDist < m->zMax && m->zMin < c->z;
}

// The pieces of the shadow on one model: emit(points, how many) for each, a
// convex shape of 3 to 7 points in the world, relative to (ox, oy, oz).
template<typename Emit> static inline void
shadowOnModel(const ShadowCast *c, const ShadowModel *m, float ox, float oy, float oz, Emit &emit)
{
	// the shadow in the model's axes
	float frontR = c->frontX*m->rx + c->frontY*m->ry, frontF = c->frontX*m->fx + c->frontY*m->fy;
	float sideR = c->sideX*m->rx + c->sideY*m->ry, sideF = c->sideX*m->fx + c->sideY*m->fy;
	float dx = c->x - m->px, dy = c->y - m->py;
	float atR = dx*m->rx + dy*m->ry, atF = dx*m->fx + dy*m->fy;
	ShadowPoint quad[4];
	quad[0].x = atR + frontR - sideR; quad[0].y = atF + frontF - sideF;
	quad[1].x = atR + frontR + sideR; quad[1].y = atF + frontF + sideF;
	quad[2].x = atR - frontR + sideR; quad[2].y = atF - frontF + sideF;
	quad[3].x = atR - frontR - sideR; quad[3].y = atF - frontF - sideF;
	quad[0].u = 0.0f; quad[0].v = 0.0f;
	quad[1].u = 1.0f; quad[1].v = 0.0f;
	quad[2].u = 1.0f; quad[2].v = 1.0f;
	quad[3].u = 0.0f; quad[3].v = 1.0f;
	float x0 = quad[0].x, x1 = x0, y0 = quad[0].y, y1 = y0;
	for(int32_t i = 1; i < 4; i++){
		if(quad[i].x < x0) x0 = quad[i].x;
		if(quad[i].x > x1) x1 = quad[i].x;
		if(quad[i].y < y0) y0 = quad[i].y;
		if(quad[i].y > y1) y1 = quad[i].y;
	}
	float zTop = c->z - m->pz, zLow = zTop - c->zDist;
	// in the triangles' own units
	int32_t ix0 = shadowFloor(x0*128.0f), ix1 = shadowCeil(x1*128.0f);
	int32_t iy0 = shadowFloor(y0*128.0f), iy1 = shadowCeil(y1*128.0f);
	int32_t iz0 = shadowFloor(zLow*128.0f), iz1 = shadowCeil(zTop*128.0f);

	const uint8_t *tri = m->tris;
	for(int32_t t = 0; t < m->numTris; t++, tri += SHADOW_TRI_SIZE){
		const uint16_t *idx = (const uint16_t*)tri;
		const int16_t *a = m->verts + idx[0]*3, *b = m->verts + idx[1]*3, *d = m->verts + idx[2]*3;
		if((a[0] <= ix0 && b[0] <= ix0 && d[0] <= ix0) ||
		   (a[0] >= ix1 && b[0] >= ix1 && d[0] >= ix1) ||
		   (a[1] <= iy0 && b[1] <= iy0 && d[1] <= iy0) ||
		   (a[1] >= iy1 && b[1] >= iy1 && d[1] >= iy1) ||
		   (a[2] >= iz1 && b[2] >= iz1 && d[2] >= iz1) ||
		   (a[2] <= iz0 && b[2] <= iz0 && d[2] <= iz0))
			continue;
		const float k = 1.0f/128.0f;
		float ax = a[0]*k, ay = a[1]*k, az = a[2]*k;
		float bx = b[0]*k, by = b[1]*k, bz = b[2]*k;
		float cx = d[0]*k, cy = d[1]*k, cz = d[2]*k;
		// its normal (any length). Not on steep ones, and nothing of a
		// triangle that faces down is ever left by the cuts below
		float e1x = cx - ax, e1y = cy - ay, e1z = cz - az;
		float e2x = bx - ax, e2y = by - ay, e2z = bz - az;
		float nx = e1y*e2z - e1z*e2y, ny = e1z*e2x - e1x*e2z, nz = e1x*e2y - e1y*e2x;
		if(nz <= 0.0f || nz*nz <= 0.01f*(nx*nx + ny*ny + nz*nz))
			continue;
		ShadowPoint p1[8], p2[8];
		int32_t n = shadowCut(quad, 4, p1, ax, ay, bx - ax, by - ay);
		n = shadowCut(p1, n, p2, bx, by, cx - bx, cy - by);
		n = shadowCut(p2, n, p1, cx, cy, ax - cx, ay - cy);
		if(n < 3)
			continue;
		if(n > 7)
			n = 7;
		float slopeX = nx/nz, slopeY = ny/nz;
		for(int32_t i = 0; i < n; i++){
			float x = p1[i].x, y = p1[i].y;
			p1[i].z = az - (x - ax)*slopeX - (y - ay)*slopeY + (m->pz - oz);
			p1[i].x = x*m->rx + y*m->fx + (m->px - ox);
			p1[i].y = x*m->ry + y*m->fy + (m->py - oy);
		}
		emit(p1, n);
	}
}

// into triangles for the GE
struct ShadowWriter
{
	ShadowVert *out;
	uint32_t room, count;	// vertices
	bool full;
	uint32_t color;
	float scale;

	void operator()(const ShadowPoint *p, int32_t n)
	{
		if(count + 3*(n - 2) > room){
			full = true;
			return;
		}
		for(int32_t i = 1; i + 1 < n; i++){	// (0 2 1, 0 3 2, ...: ShadowIndexList)
			put(&p[0]);
			put(&p[i+1]);
			put(&p[i]);
		}
	}
	void put(const ShadowPoint *p)
	{
		ShadowVert *v = &out[count++];
		v->u = p->u*scale;
		v->v = p->v*scale;
		v->color = color;
		v->x = p->x;
		v->y = p->y;
		v->z = p->z + SHADOW_RAISE;
	}
};

struct ShadowJob
{
	uint32_t kind, numCasts, numModels;
	float camera[3];
	ShadowVert *out;	// SHADOWJOB_VERTS, relative to the camera
	uint32_t pad0[9];
	// Both CPUs use these lines past their caches (shadowJobLive)
	volatile uint32_t cancel;	// main CPU: stop at the next shadow
	volatile uint32_t finished;	// shadows done, in order
	uint32_t pad1[14];
	volatile uint32_t end[SHADOWJOB_MAX];	// where each one's vertices end in out
	ShadowCast casts[SHADOWJOB_MAX];
	uint32_t pad2[4];
	ShadowModel models[SHADOWJOB_MODELS];
} __attribute__((aligned(64)));

static inline ShadowJob *shadowJobLive(ShadowJob *j) { return (ShadowJob*)((uintptr_t)j | 0x40000000); }

// one shadow on all of the job's models: the vertices written, -1 without
// room for them
static inline int32_t
shadowCastAll(const ShadowJob *job, const ShadowCast *c, ShadowVert *out, uint32_t room)
{
	ShadowWriter w;
	w.out = out;
	w.room = room;
	w.count = 0;
	w.full = false;
	w.color = c->color;
	w.scale = c->scale;
	for(uint32_t i = 0; i < job->numModels; i++)
		if(shadowReaches(c, &job->models[i]))
			shadowOnModel(c, &job->models[i], job->camera[0], job->camera[1], job->camera[2], w);
	return w.full ? -1 : (int32_t)w.count;
}
