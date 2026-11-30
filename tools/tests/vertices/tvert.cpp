// Host test (PC) of the compact vertex formats of the PSP pipeline
// (vendor/librw/src/psp/psppipe.cpp, makeLayout and friends):
//  - offsets and stride match the GE's own rule for the vertex type
//    (each element aligned to its component size, the vertex to the biggest)
//  - what the GE would draw (16 bit position q -> q/32768 through the world
//    matrix of setAtomicWorldMatrix, 16 bit UV q -> q/32768*scale + offset)
//    lands where the float vertex would
//  - the CPU clipping's decoding (vertexPos) and interpolation (clipLerp)
//  - models with normals, skinned and huge UV ranges keep the float formats
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <random>

#include "psp/psppipe.cpp"

// what the test captures from the device
static rw::Matrix lastWorld;
static float texScale[2] = { 1, 1 }, texOffset[2] = { 0, 0 };
namespace rw { namespace psp {
void setWorldMatrix(Matrix *m) { lastWorld = *m; }
void bakeInvalidate(void) {}
}}
extern "C" {
void sceGuTexScale(float u, float v) { texScale[0] = u; texScale[1] = v; }
void sceGuTexOffset(float u, float v) { texOffset[0] = u; texOffset[1] = v; }
}
namespace rw {
static void *hmalloc(size_t sz, uint32) { return malloc(sz); }
static void *hrealloc(void *p, size_t sz, uint32) { return realloc(p, sz); }
static void hfree(void *p) { free(p); }
MemoryFunctions Engine::memfuncs = { hmalloc, hrealloc, hfree, hmalloc, hrealloc };
const char *allocLocation;
}
using namespace rw;
using namespace rw::psp;

static int fails;
#define CHECK(c, ...) do { if(!(c)){ printf("FAIL line %d: %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); fails++; } } while(0)

// the GE's vertex size rule, from the vertex type alone
struct GeLayout { int uv, col, nrm, pos, stride; };
static GeLayout
geLayoutOf(uint32 vtype)
{
	static const int tcSize[] = { 0, 1, 2, 4 }, colSize[] = { 0, 0, 0, 0, 2, 2, 2, 4 }, nrmSize[] = { 0, 1, 2, 4 }, posSize[] = { 0, 1, 2, 4 }, wSize[] = { 0, 1, 2, 4 };
	int tc = vtype & 3, col = (vtype >> 2) & 7, nrm = (vtype >> 5) & 3, pos = (vtype >> 7) & 3, w = (vtype >> 9) & 3, nw = ((vtype >> 14) & 7) + 1;
	GeLayout g = { -1, -1, -1, -1, 0 };
	int off = 0, biggest = 1;
	auto align = [](int x, int a){ return (x + a - 1) / a * a; };
	if(w){ off = align(off, wSize[w]); off += nw*wSize[w]; if(wSize[w] > biggest) biggest = wSize[w]; }
	if(tc){ off = align(off, tcSize[tc]); g.uv = off; off += 2*tcSize[tc]; if(tcSize[tc] > biggest) biggest = tcSize[tc]; }
	if(col){ off = align(off, colSize[col]); g.col = off; off += colSize[col]; if(colSize[col] > biggest) biggest = colSize[col]; }
	if(nrm){ off = align(off, nrmSize[nrm]); g.nrm = off; off += 3*nrmSize[nrm]; if(nrmSize[nrm] > biggest) biggest = nrmSize[nrm]; }
	off = align(off, posSize[pos]); g.pos = off; off += 3*posSize[pos]; if(posSize[pos] > biggest) biggest = posSize[pos];
	g.stride = align(off, biggest);
	return g;
}

static Geometry*
makeGeo(std::mt19937 &rng, int n, uint32 flags, float size, float uvSpan, V3d offset)
{
	Geometry *g = (Geometry*)calloc(1, sizeof(Geometry));
	g->flags = flags;
	g->numVertices = n;
	g->numMorphTargets = 1;
	g->morphTargets = (MorphTarget*)calloc(1, sizeof(MorphTarget));
	g->morphTargets[0].vertices = (V3d*)calloc(n, sizeof(V3d));
	std::uniform_real_distribution<float> u(-1, 1);
	for(int i = 0; i < n; i++)
		g->morphTargets[0].vertices[i] = { offset.x + u(rng)*size, offset.y + u(rng)*size*0.3f, offset.z + u(rng)*size*0.1f };
	if(flags & Geometry::NORMALS){
		g->morphTargets[0].normals = (V3d*)calloc(n, sizeof(V3d));
		for(int i = 0; i < n; i++) g->morphTargets[0].normals[i] = normalize(V3d{u(rng), u(rng), u(rng) + 2});
	}
	if(flags & Geometry::TEXTURED){
		g->numTexCoordSets = 1;
		g->texCoords[0] = (TexCoords*)calloc(n, sizeof(TexCoords));
		for(int i = 0; i < n; i++) g->texCoords[0][i] = { 3.0f + (u(rng)+1)*0.5f*uvSpan, -2.0f + (u(rng)+1)*0.5f*uvSpan };
	}
	if(flags & Geometry::PRELIT){
		g->colors = (RGBA*)calloc(n, sizeof(RGBA));
		for(int i = 0; i < n; i++) g->colors[i] = { (uint8)(i*7), (uint8)(i*13), (uint8)(i*29), (uint8)(200 + i%56) };
	}
	return g;
}

static V3d
xform(const Matrix &m, float x, float y, float z)
{
	return { m.right.x*x + m.up.x*y + m.at.x*z + m.pos.x,
	         m.right.y*x + m.up.y*y + m.at.y*z + m.pos.y,
	         m.right.z*x + m.up.z*y + m.at.z*z + m.pos.z };
}

static void
testOne(std::mt19937 &rng, const char *name, uint32 flags, float size, float uvSpan, int numWeights, bool expectPos, bool expectUV)
{
	const int n = 500;
	Geometry *geo = makeGeo(rng, n, flags, size, uvSpan, V3d{ 431.5f, -1210.25f, 12.0f });
	VertLayout l;
	makeLayout(&l, geo, numWeights);
	rw::psp::InstanceDataHeader h;
	memset(&h, 0, sizeof h);
	applyLayout(&h, &l);
	CHECK(l.compactPos == expectPos, "%s compactPos %d", name, l.compactPos);
	CHECK(l.compactUV == expectUV, "%s compactUV %d", name, l.compactUV);

	GeLayout ge = geLayoutOf(h.vertexType);
	CHECK(ge.stride == (int)h.stride, "%s stride %d, GE %d (vtype %x)", name, h.stride, ge.stride, h.vertexType);
	CHECK(ge.pos == h.offPos && ge.uv == h.offUV && ge.col == h.offColor && ge.nrm == h.offNormal,
		"%s offsets uv %d/%d col %d/%d nrm %d/%d pos %d/%d", name, h.offUV, ge.uv, h.offColor, ge.col, h.offNormal, ge.nrm, h.offPos, ge.pos);
	if(numWeights) { free(geo); return; }

	h.vertexBuffer = (uint8*)calloc(n, h.stride);
	for(int i = 0; i < n; i++)
		writeVertex(h.vertexBuffer + i*h.stride, &l, geo, i);

	// a rotated, far away model
	Frame f; memset(&f, 0, sizeof f);
	Matrix ltm; memset(&ltm, 0, sizeof ltm);
	float a = 0.7f;
	ltm.right = { cosf(a), sinf(a), 0 }; ltm.up = { -sinf(a), cosf(a), 0 }; ltm.at = { 0, 0, 1 }; ltm.pos = { -812.0f, 1530.0f, 6.0f };
	Matrix world = ltm;
	if(h.compactPos){
		float32 s = h.posStep*32768.0f;
		const V3d &c = h.posCenter;
		world.right = scale(ltm.right, s); world.up = scale(ltm.up, s); world.at = scale(ltm.at, s);
		world.pos.x = ltm.pos.x + ltm.right.x*c.x + ltm.up.x*c.y + ltm.at.x*c.z;
		world.pos.y = ltm.pos.y + ltm.right.y*c.x + ltm.up.y*c.y + ltm.at.y*c.z;
		world.pos.z = ltm.pos.z + ltm.right.z*c.x + ltm.up.z*c.y + ltm.at.z*c.z;
	}
	beginCompactUV(&h);
	float worstPos = 0, worstUV = 0, worstDecode = 0;
	for(int i = 0; i < n; i++){
		const uint8 *v = h.vertexBuffer + i*h.stride;
		float gx, gy, gz;	// what the GE reads
		if(h.compactPos){ const int16 *q = (const int16*)(v + h.offPos); gx = q[0]/32768.0f; gy = q[1]/32768.0f; gz = q[2]/32768.0f; }
		else{ const float *p = (const float*)(v + h.offPos); gx = p[0]; gy = p[1]; gz = p[2]; }
		V3d got = xform(world, gx, gy, gz);
		const V3d &o = geo->morphTargets[0].vertices[i];
		V3d want = xform(ltm, o.x, o.y, o.z);
		worstPos = fmaxf(worstPos, length(sub(got, want)));
		float tmp[3];
		const float32 *dp = vertexPos(&h, i, tmp);
		worstDecode = fmaxf(worstDecode, length(sub(V3d{dp[0], dp[1], dp[2]}, o)));
		if(h.offUV >= 0){
			float gu, gv;
			if(h.compactUV){
				const uint16 *q = (const uint16*)(v + h.offUV);
				gu = q[0]/32768.0f*texScale[0] + texOffset[0];
				gv = q[1]/32768.0f*texScale[1] + texOffset[1];
				// the same read as signed 16 bit must not differ (kept to 0..32767)
				CHECK(q[0] <= 32767 && q[1] <= 32767, "%s uv q %u %u", name, q[0], q[1]);
			}else{ const float *p = (const float*)(v + h.offUV); gu = p[0]; gv = p[1]; }
			worstUV = fmaxf(worstUV, fmaxf(fabsf(gu - geo->texCoords[0][i].u), fabsf(gv - geo->texCoords[0][i].v)));
		}
		if(h.offColor >= 0)
			CHECK(*(const uint32*)(v + h.offColor) == (uint32)(geo->colors[i].red | geo->colors[i].green<<8 | geo->colors[i].blue<<16 | (uint32)geo->colors[i].alpha<<24), "%s colour", name);
	}
	endCompactUV(&h);
	CHECK(texScale[0] == 1 && texScale[1] == 1 && texOffset[0] == 0 && texOffset[1] == 0, "%s texture scale not put back", name);
	float posTol = h.compactPos ? h.posStep*1.01f + 1e-3f : 1e-3f;
	float uvTol = h.compactUV ? fmaxf(h.uvRange[0], h.uvRange[1])/32767.0f + 1e-5f : 1e-6f;
	CHECK(worstPos <= posTol, "%s world position off by %g m (step %g)", name, worstPos, h.posStep);
	CHECK(worstDecode <= posTol, "%s vertexPos off by %g", name, worstDecode);
	CHECK(worstUV <= uvTol, "%s uv off by %g", name, worstUV);

	// clipping: a corner interpolated between two vertices
	float worstLerp = 0;
	for(int i = 0; i + 1 < n; i += 2){
		ClipPoly a, b, o;
		memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
		memcpy(a.data, h.vertexBuffer + i*h.stride, h.stride);
		memcpy(b.data, h.vertexBuffer + (i+1)*h.stride, h.stride);
		float t = (i % 7)/7.0f;
		clipLerp(&o, &a, &b, t, &h);
		rw::psp::InstanceDataHeader one = h; one.vertexBuffer = o.data;
		float tmp[3];
		const float32 *p = vertexPos(&one, 0, tmp);
		V3d pa = geo->morphTargets[0].vertices[i], pb = geo->morphTargets[0].vertices[i+1];
		V3d want = add(pa, scale(sub(pb, pa), t));
		worstLerp = fmaxf(worstLerp, length(sub(V3d{p[0], p[1], p[2]}, want)));
	}
	CHECK(worstLerp <= posTol*1.5f, "%s clip lerp off by %g", name, worstLerp);
	printf("  %-28s stride %2u (float %2u)  pos %-5s err %.4f m  uv %-5s err %.6f\n", name, h.stride,
		geLayoutOf(((h.vertexType & ~GU_VERTEX_BITS) | GU_VERTEX_32BITF) & ~GU_TEXTURE_BITS | ((h.vertexType & GU_TEXTURE_BITS) ? GU_TEXTURE_32BITF : 0)).stride,
		h.compactPos ? "16bit" : "float", worstPos, h.compactUV ? "16bit" : (h.offUV >= 0 ? "float" : "-"), worstUV);
	free(h.vertexBuffer);
}

int main()
{
	std::mt19937 rng(7);
	const uint32 T = Geometry::TEXTURED, P = Geometry::PRELIT, N = Geometry::NORMALS;
	testOne(rng, "building (tex, prelit)", T|P, 40, 6, 0, true, true);
	testOne(rng, "ground tile 200 m", T|P, 200, 15, 0, false, true);
	testOne(rng, "ground tile 120 m", T|P, 60, 15, 0, true, true);
	testOne(rng, "road 50 m, UVs over 16", T|P, 50, 60, 0, true, false);
	testOne(rng, "road 150 m, UVs over 16", T|P, 150, 60, 0, false, false);
	testOne(rng, "untextured prelit", P, 30, 0, 0, true, false);
	testOne(rng, "textured only", T, 10, 2, 0, true, true);
	testOne(rng, "car part (normals)", T|N, 3, 1, 0, false, false);
	testOne(rng, "lit prelit (normals)", T|P|N, 20, 3, 0, false, false);
	testOne(rng, "skinned (weights)", T|N, 2, 1, 4, false, false);
	compactVertices = 0;
	testOne(rng, "setting off", T|P, 40, 6, 0, false, false);
	compactVertices = 1;
	printf(fails ? "%d FAILED\n" : "compact vertices: all checks passed\n", fails);
	return fails != 0;
}
