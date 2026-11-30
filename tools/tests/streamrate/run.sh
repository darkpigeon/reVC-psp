#!/bin/sh
# Host test of the stream rate conversion in src/audio/sampman_psp.cpp
set -e
cd "$(dirname "$0")"
tmp=$(mktemp -d)
python3 - ../../../src/audio/sampman_psp.cpp "$tmp/rate.inc" <<'PY'
import sys
src = open(sys.argv[1]).read()
a = src.index('static inline void\nringPutOut')
b = src.index('static const int imaSteps[89]')
open(sys.argv[2], 'w').write(src[a:b])
PY
${CXX:-c++} -O2 -fsanitize=address,undefined -I"$tmp" tsr.cpp -o "$tmp/tsr"
"$tmp/tsr"
rm -rf "$tmp"
