// .ifp animations -> the pre-compressed ANPV format the PSP-1000 build reads
// directly (ANIM_DELTA_COMPRESSION). Same output as tools/animtool.cpp,
// byte for byte (tools/tests/anim/run.sh checks it), but in memory and
// without aborting: a file it can't convert is reported and left as it is
// (the game then compresses it while loading, as before).
#pragma once

#include <stdint.h>
#include <string>
#include <vector>

namespace animconv {

bool isAnpv(const uint8_t *data, size_t size);
bool isIfp(const uint8_t *data, size_t size);	// ANPK (the PC format)
bool ifpToAnpv(const uint8_t *data, size_t size, std::vector<uint8_t> &out, std::string &error);

}
