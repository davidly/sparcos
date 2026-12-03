#!/bin/bash
#set -x
set -e

if [ "$1" == "" ]; then
    optlevel="3"
else
    optlevel="$1"
fi

source "$(dirname -- "$0")/../tools/test-toolchain.sh"

"$gcc" -x c++ -DNDEBUG -DSPARCOS -DTARGET_BIG_ENDIAN -fno-builtin -I.. -O$optlevel -mcpu=v8 ../sparcos.cxx ../sparc.cxx -o sparcos.elf -l:libstdc++.a -static
# Assembly listings (.txt) are off by default; set BUILD_LISTINGS=1 to write them.
if [ "${BUILD_LISTINGS:-0}" = 1 ]; then "$objdump" -d sparcos.elf >sparcos.txt; fi

#cp sparcos.elf /mnt/c/users/david/onedrive/sparcos/c_tests
#cp sparcos.txt /mnt/c/users/david/onedrive/sparcos/c_tests
