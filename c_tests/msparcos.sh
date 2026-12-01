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
"$objdump" -d sparcos.elf >sparcos.txt

#cp sparcos.elf /mnt/c/users/david/onedrive/sparcos/c_tests
#cp sparcos.txt /mnt/c/users/david/onedrive/sparcos/c_tests
