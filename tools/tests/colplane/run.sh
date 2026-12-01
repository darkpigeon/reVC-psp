#!/bin/sh
# Collision planes in 8 bytes (PSP builds): checked against the float ones.
set -e
cd "$(dirname "$0")"
R=../../..
INC=$(find $R/src $R/vendor/librw/src -type d | sed 's/^/-I/' | tr '\n' ' ')
g++ -std=gnu++11 -O1 -w -DPSP -DPSP_LITE -DLIBRW -DRW_PSP -I$R/vendor/librw $INC -o tcolplane tcolplane.cpp $R/src/collision/ColTriangle.cpp $R/src/math/Vector.cpp
./tcolplane
rm -f tcolplane
