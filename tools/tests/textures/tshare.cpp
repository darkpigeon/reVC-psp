// Host test (PC) of the shared texture table in vendor/librw/src/psp/psp.cpp:
// identical textures share one copy, different ones don't, the last one to
// let go frees it (through geDeferFree), and writers get their own copy.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

// what psp.cpp uses from the GE side
extern "C" void sceKernelDcacheWritebackRange(const void*, unsigned int) {}

#include "psp/psp.cpp"

static std::vector<void*> deferred;
namespace rw { namespace psp {
void geDeferFree(void *p) { deferred.push_back(p); }
void evictRaster(rw::Raster*) {}
static int moved; void bakeTexturesMoved(void) { moved++; }
}}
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
#define CHECK(c) do { if(!(c)){ printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while(0)

// a raster as readNativeTexture leaves it: own data and palette
static PspRaster
make(uint8 fill, uint32 palColour, int psm = PSM_T8)
{
	PspRaster r;
	memset(&r, 0, sizeof r);
	r.psm = psm; r.numLevels = 1; r.swizzled = 1;
	r.levelWidth[0] = 128; r.levelHeight[0] = 128;
	r.dataSize = 128*128;
	r.data = (uint8*)alignedAlloc(r.dataSize);
	memset(r.data, fill, r.dataSize);
	r.palette = (uint32*)alignedAlloc(1024);
	for(int i = 0; i < 256; i++) r.palette[i] = palColour;
	r.ownsData = 1;
	return r;
}

int main()
{
	PspRaster a = make(7, 0xFF00FF00), b = make(7, 0xFF00FF00), c = make(7, 0xFF0000FF), d = make(9, 0xFF00FF00);
	shareRaster(&a); shareRaster(&b); shareRaster(&c); shareRaster(&d);
	CHECK(a.shared && b.shared && a.shared == b.shared);		// same pixels + palette
	CHECK(a.data == b.data && a.palette == b.palette);
	CHECK(c.shared != a.shared);				// palette differs
	CHECK(d.shared != a.shared);				// pixels differ
	CHECK(!a.ownsData && !b.ownsData);
	CHECK(sharedTexHits == 1 && sharedTexLive == 3);
	CHECK(sharedTexBytesSaved == 128*128 + 1024);

	// a writer gets its own copy, the other keeps the shared one
	uint8 *before = b.data;
	CHECK(unshareRaster(&b));
	CHECK(b.ownsData && b.shared == nil && b.data != before && a.data == before);
	CHECK(memcmp(b.data, a.data, a.dataSize) == 0);
	CHECK(moved == 1);	// recorded draws hold texture addresses
	b.data[0] = 1;
	CHECK(a.data[0] == 7);
	CHECK(((SharedTexture*)a.shared)->refs == 1);

	// last one lets go: freed through the GE's deferred free list
	size_t n = deferred.size();
	releaseShared(&a);
	CHECK(deferred.size() == n + 2 && sharedTexLive == 2);
	// a new identical texture doesn't find the freed entry
	PspRaster e = make(7, 0xFF00FF00);
	shareRaster(&e);
	CHECK(e.shared && e.data != before && sharedTexHits == 1);

	// sole user that writes: takes the data over without copying
	uint8 *cd = c.data;
	CHECK(unshareRaster(&c));
	CHECK(c.ownsData && c.data == cd && c.shared == nil && sharedTexLive == 2);

	// 4 bit (16 colour palette) and true colour (no palette) layouts
	PspRaster f = make(3, 0, PSM_T4), g = make(3, 0, PSM_T4);
	shareRaster(&f); shareRaster(&g);
	CHECK(f.shared == g.shared);
	PspRaster h = make(5, 0, PSM_8888), i = make(5, 0, PSM_8888);
	alignedFree(h.palette); h.palette = nil; alignedFree(i.palette); i.palette = nil;
	shareRaster(&h); shareRaster(&i);
	CHECK(h.shared && h.shared == i.shared && i.palette == nil);
	// same bytes, different layout: not shared
	PspRaster j = make(5, 0, PSM_8888); alignedFree(j.palette); j.palette = nil; j.swizzled = 0;
	shareRaster(&j);
	CHECK(j.shared != h.shared);

	printf(fails ? "%d FAILED\n" : "shared texture table: all checks passed\n", fails);
	return fails != 0;
}
