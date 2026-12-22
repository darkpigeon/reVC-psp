#!/bin/sh
# Round trip of the delta-compressed animations (ANIM_DELTA_COMPRESSION),
# on a PC, without game files: mkifp.py writes a synthetic .ifp, which is
#  - encoded at load the way CAnimManager::LoadAnimFile does it, and
#  - converted by tools/animtool.cpp to ANPV,
# then both are decoded with the game's CAnimBlendPlayer and compared with
# the source keyframes.  usage: tools/tests/anim/run.sh [seed]
set -e
R=$(cd "$(dirname "$0")/../../.." && pwd)
T=$(mktemp -d)
INC=""
for d in $(find "$R/src" -type d -not -path '*/skel/3ds*'); do INC="$INC -I$d"; done
mkdir -p "$T/stub"; for h in pspkernel pspthreadman pspfpu; do echo '#pragma once' > "$T/stub/$h.h"; done
# every PSP build has them: the PSP-1000 one (PSP_LITE) and the other
for lite in "-DPSP_LITE" ""; do
c++ -std=gnu++17 -O1 -w -DPSP $lite -DRW_PSP -DLIBRW -DNDEBUG -DPSP_PORT \
	-I"$R" -I"$R/vendor/librw" -I"$R/vendor/librw/src" -I"$T/stub" $INC \
	"$R/tools/tests/anim/tanim.cpp" "$R/src/animation/AnimBlendSequence.cpp" "$R/src/math/Quaternion.cpp" -o "$T/tanim${lite:+-lite}"
done
# the second CPU's poses (me_poses) against the game's
c++ -std=gnu++17 -O1 -w -DPSP -DPSP_LITE -DRW_PSP -DLIBRW -DNDEBUG -DPSP_PORT \
	-I"$R" -I"$R/vendor/librw" -I"$R/vendor/librw/src" -I"$T/stub" $INC \
	"$R/tools/tests/anim/tpose.cpp" "$R/src/animation/AnimBlendSequence.cpp" "$R/src/animation/AnimBlendNode.cpp" \
	"$R/src/animation/FrameUpdate.cpp" "$R/src/math/Quaternion.cpp" -o "$T/tpose"
"$T/tpose"
c++ -std=c++17 -O2 -w "$R/tools/animtool.cpp" -o "$T/animtool"
python3 "$R/tools/tests/anim/mkifp.py" "$T/a.ifp" "$T/a.txt" "${1:-1}"
"$T/animtool" "$T/a.ifp" "$T/a.anpv"
for b in tanim-lite tanim; do
	echo "$b, load-time encoding:"; "$T/$b" "$T/a.ifp" "$T/a.txt"
	echo "$b, animtool ANPV:"; "$T/$b" "$T/a.anpv" "$T/a.txt"
done
rm -rf "$T"
