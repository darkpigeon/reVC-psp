// Models (.dff) made ready for the PSP's GE on the PC, like the Dreamcast
// port (dca3) does for its own GPU. Each geometry the PSP would convert at
// its first draw (not skinned, one morph target) is replaced by its GE copy
// (vendor/librw/src/psp/pspmodel.h): the PC's float positions, normals,
// UVs, colours and its two copies of the triangles (the triangle list and
// the per-material index lists) give way to the GE's vertex buffer and one
// 16 bit index list. Everything else in the file is copied as it is.
#pragma once

#include <stdint.h>
#include <string>
#include <vector>

namespace modelconv {

struct Stats {
	int geometries = 0;	// seen
	int converted = 0;
	int skinned = 0;	// left as they are (the skinning is set up on the PSP)
	int otherKept = 0;	// left as they are for another reason
	int64_t geometryBytesIn = 0, geometryBytesOut = 0;
};

// false: not a model file this can read (copy it as it is); error says why
bool convertDff(const uint8_t *data, size_t size, std::vector<uint8_t> &out, Stats &stats, std::string &error);

}
