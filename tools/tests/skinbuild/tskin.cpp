#include <stddef.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cassert>
#include <vector>
typedef uint8_t uint8; typedef uint16_t uint16; typedef uint32_t uint32; typedef int32_t int32; typedef int bool32;
#define nil NULL
#define GU_TRIANGLES 3
struct RGBA { uint8 r,g,b,alpha; };
struct Mesh { uint16 *indices; uint32 numIndices; };
struct MeshHeader { enum { TRISTRIP = 1 }; uint32 flags; uint32 numMeshes; Mesh *meshes; Mesh *getMeshes(void){ return meshes; } };
struct Geometry { enum { PRELIT = 8 }; int32 numVertices; uint32 flags; RGBA *colors; MeshHeader *meshHeader; void *skin; };
struct Skin { float *weights; uint8 *indices; static Skin *get(Geometry *g){ return (Skin*)g->skin; } };
struct SkinBatch { uint8 bones[8]; uint32 numBones; uint32 vertexOffset; uint32 numVertices; uint32 vertexType; uint32 indexOffset; uint32 primType; };
struct InstanceData { uint32 firstBatch, numBatches, vertexAlpha, indexOffset, numIndex; };
struct InstanceDataHeader { InstanceData *inst; uint32 numMeshes; uint16 *indexBuffer; uint8 *vertexBuffer; SkinBatch *batches; uint32 numBatches, totalNumIndex, totalNumVertex, primType, vertexType; };
struct VertLayout { uint32 stride; int32 offWeights; };
static void makeLayout(VertLayout *l, Geometry*, int){ l->stride = 16; l->offWeights = 8; }
static void layoutFor(VertLayout *l, Geometry *g, int n){ makeLayout(l, g, n); }
static void applyLayout(InstanceDataHeader*, VertLayout*){}
static void writeVertex(uint8 *dst, VertLayout*, Geometry*, int32 v){ memcpy(dst, &v, 4); dst[4] = v*7; }
// (the old builder doesn't set vertexType and indexOffset: the fields before them)
static bool sameBatches(const SkinBatch *a, const SkinBatch *b, uint32 n){ for(uint32 i = 0; i < n; i++) if(memcmp(&a[i], &b[i], offsetof(SkinBatch, vertexType))) return false; return true; }
static void *instMalloc(uint32 n){ return malloc(n ? n : 1); }
static void *instMalloc16(uint32 n){ return malloc(n + 16); }
static void free16(void *p){ free(p); }
#define rwFree free
static void sceKernelDcacheWritebackRange(void*, uint32){}
#include "new.inc"	// (vertexBones and the current skinBuild/skinInstanceCB, from psppipe.cpp)
#include "ref_old.inc"
static uint32 rnd = 12345; static uint32 R(uint32 n){ rnd = rnd*1103515245 + 12345; return (rnd >> 8) % n; }
int main(void){
	for(int test = 0; test < 3000; test++){
		Geometry g; MeshHeader mh; Skin sk;
		g.numVertices = 3 + R(400); g.flags = R(2) ? Geometry::PRELIT : 0;
		std::vector<RGBA> col(g.numVertices); for(auto &c : col){ c.alpha = R(10) ? 255 : 128; }
		g.colors = col.data();
		int nb = 2 + R(40);
		std::vector<float> w(g.numVertices*4); std::vector<uint8> bi(g.numVertices*4);
		for(int v = 0; v < g.numVertices; v++) for(int k = 0; k < 4; k++){ w[v*4+k] = R(3) ? (R(100)/100.0f) : 0.0f; bi[v*4+k] = R(nb); }
		sk.weights = w.data(); sk.indices = bi.data(); g.skin = &sk;
		mh.flags = R(2) ? MeshHeader::TRISTRIP : 0; mh.numMeshes = 1 + R(5);
		std::vector<Mesh> meshes(mh.numMeshes); std::vector<std::vector<uint16>> idx(mh.numMeshes);
		for(uint32 m = 0; m < mh.numMeshes; m++){ int n = R(600); if(!mh.flags) n -= n%3; idx[m].resize(n+1); for(int i = 0; i < n; i++) idx[m][i] = R(g.numVertices); meshes[m].indices = idx[m].data(); meshes[m].numIndices = n; }
		mh.meshes = meshes.data(); g.meshHeader = &mh;
		InstanceDataHeader h[2]; std::vector<InstanceData> inst[2];
		for(int k = 0; k < 2; k++){ memset(&h[k], 0, sizeof(h[k])); inst[k].assign(mh.numMeshes, InstanceData()); memset(inst[k].data(), 0x55, mh.numMeshes*sizeof(InstanceData)); h[k].inst = inst[k].data(); h[k].numMeshes = mh.numMeshes; h[k].indexBuffer = (uint16*)malloc(8); }
		skinOld(&g, &h[0], 0); skinNew(&g, &h[1], 0);
		bool ok = h[0].totalNumIndex == h[1].totalNumIndex && h[0].totalNumVertex == h[1].totalNumVertex && h[0].numBatches == h[1].numBatches && h[0].primType == h[1].primType;
		if(ok) ok = !memcmp(h[0].indexBuffer, h[1].indexBuffer, h[0].totalNumIndex*2) && !memcmp(h[0].vertexBuffer, h[1].vertexBuffer, h[0].totalNumVertex*16)
			&& sameBatches(h[0].batches, h[1].batches, h[0].numBatches) && !memcmp(inst[0].data(), inst[1].data(), mh.numMeshes*sizeof(InstanceData));
		if(!ok){ printf("MISMATCH test %d: idx %u/%u verts %u/%u batches %u/%u\n", test, h[0].totalNumIndex, h[1].totalNumIndex, h[0].totalNumVertex, h[1].totalNumVertex, h[0].numBatches, h[1].numBatches); return 1; }
	}
	printf("3000 random skinned meshes: same buffers, batches and mesh ranges\n");
	return 0;
}
