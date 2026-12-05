#!/bin/sh
# Host test of the sound effects ADPCM codec (src/audio/sfxadpcm.h, sampman_psp.cpp)
set -e
cd "$(dirname "$0")"
src=../../../src/audio/sampman_psp.cpp
tmp=$(mktemp -d)
python3 - "$src" "$tmp/codec.inc" <<'PY'
import sys
src = open(sys.argv[1]).read()
c0 = src.index('static bool sfxAdpcm;')
c1 = src.index('// read 16-bit samples from SFX.RAW')
open(sys.argv[2], 'w').write('#include "sfxadpcm.h"\n' + src[c0:c1])
PY
${CXX:-c++} -O2 -fsanitize=address,undefined -I"$tmp" -I../../../src/audio tsfxa.cpp -o "$tmp/tsfxa"
"$tmp/tsfxa"
rm -rf "$tmp"
