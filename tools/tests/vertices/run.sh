#!/bin/sh
# Compact vertex formats of the PSP pipeline (vendor/librw/src/psp/psppipe.cpp),
# tested on a PC: GE vertex size rule, what the GE draws vs the float vertex,
# the CPU clipping's decoding and interpolation.
# Needs the PSP SDK headers (pspgu.h for the GU_ constants):
#   PSPSDK_INC=/path/to/pspsdk/include tools/tests/vertices/run.sh
set -e
R=$(cd "$(dirname "$0")/../../.." && pwd)
INC=${PSPSDK_INC:-${PSPDEV:-/usr/local/pspdev}/psp/sdk/include}
T=$(mktemp -d)
SAN=-fsanitize=address,undefined
echo 'int main(){}' > "$T/x.cpp"; c++ $SAN "$T/x.cpp" -o "$T/x" 2>/dev/null || SAN=
c++ -std=gnu++17 -g -w -DRW_PSP -I"$INC" -I"$R/vendor/librw/src" $SAN \
	-ffunction-sections -fdata-sections "$R/tools/tests/vertices/tvert.cpp" -Wl,--gc-sections -o "$T/tvert"
ASAN_OPTIONS=detect_leaks=0 "$T/tvert"
rm -rf "$T"
