#!/bin/sh
# The PSP's shadow clipping and waves (src/renderer/shadowjob.h, waterjob.h)
# against the original code, on a PC, without game files.
set -e
R=$(cd "$(dirname "$0")/../../.." && pwd)
T=$(mktemp -d)
awk '/^\/\/ \(tools\/tests\/shadows compares this/ { on = 1; next } on && /^#endif$/ && depth == 0 { exit } on { if($0 ~ /^#if/) depth++; if($0 ~ /^#endif/) depth--; print }' "$R/src/renderer/Shadows.cpp" > "$T/original.inc"
grep -q "numVerts3" "$T/original.inc"
c++ -std=gnu++17 -O1 -w -fsanitize=address,undefined -I"$T" -I"$R/src/renderer" "$R/tools/tests/shadows/tshadow.cpp" -o "$T/tshadow"
"$T/tshadow"
rm -rf "$T"
