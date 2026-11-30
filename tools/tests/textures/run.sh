#!/bin/sh
# Shared textures (vendor/librw/src/psp/psp.cpp), tested on a PC:
# identical textures share one copy, different ones don't, the last raster
# frees it through geDeferFree and writers get their own copy first.
# Built with AddressSanitizer when the compiler has it.
set -e
R=$(cd "$(dirname "$0")/../../.." && pwd)
T=$(mktemp -d)
for h in pspkernel pspgu pspge; do echo '#pragma once' > "$T/$h.h"; done
SAN=-fsanitize=address
echo 'int main(){}' > "$T/x.cpp"; c++ $SAN "$T/x.cpp" -o "$T/x" 2>/dev/null || SAN=
c++ -std=gnu++17 -g -w -DRW_PSP -I"$T" -I"$R/vendor/librw/src" $SAN \
	-ffunction-sections -fdata-sections "$R/tools/tests/textures/tshare.cpp" -Wl,--gc-sections -o "$T/tshare"
ASAN_OPTIONS=detect_leaks=0 "$T/tshare"
rm -rf "$T"
