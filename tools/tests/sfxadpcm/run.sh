#!/bin/sh
# Host test of the sound effects ADPCM codec in src/audio/sampman_psp.cpp
set -e
cd "$(dirname "$0")"
src=../../../src/audio/sampman_psp.cpp
tmp=$(mktemp -d)
python3 - "$src" "$tmp/codec.inc" <<'PY'
import sys
src = open(sys.argv[1]).read()
a = src.index('static const int imaSteps[89]')
b = src.index('static inline int16\nimaNibble')
nib_end = src.index('}\n', src.index('imaNibble(int nib')) + 2
c0 = src.index('#define SFXA_BLOCK')
c1 = src.index('// read 16-bit samples from SFX.RAW')
open(sys.argv[2], 'w').write(src[a:b] + src[b:nib_end] + "\n" + src[c0:c1])
PY
${CXX:-c++} -O2 -fsanitize=address,undefined -I"$tmp" tsfxa.cpp -o "$tmp/tsfxa"
"$tmp/tsfxa"
rm -rf "$tmp"
