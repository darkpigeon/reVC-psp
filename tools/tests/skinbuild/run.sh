#!/bin/sh
# Skinned model instancing (vendor/librw/src/psp/psppipe.cpp): the
# count-then-write version must give the same buffers as the old one with
# its worst-case scratch buffer (ref_old.inc), on random meshes.
set -e
cd "$(dirname "$0")"
SRC=../../../vendor/librw/src/psp/psppipe.cpp
awk '/^\/\/ bones influencing a vertex/{f=1} /^static Matrix skinMatrices/{f=0} f' $SRC | sed 's/^skinInstanceCB(/skinNew(/' > new.inc
g++ -O1 -w -o tskin tskin.cpp
./tskin
rm -f tskin new.inc
