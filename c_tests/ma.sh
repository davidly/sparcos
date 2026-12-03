#!/bin/bash
#set -x
set -e

if [ "$1" == "" ]; then
    echo "Usage: m.sh <sourcefile> [optlevel]"
    echo "  optlevel: 0, 1, 2 (default), 3, fast"
    exit 1
fi

if ! test -f "$1.s"; then
    echo "File $1.s not found!"
    exit 1
fi

if [ "$2" == "" ]; then
    optlevel="2"
else
    optlevel="$2"
fi

source "$(dirname -- "$0")/../tools/test-toolchain.sh"

# use -mcpu=v7 to generate mulscc instructions for integer multiplication
"$gcc" -mcpu=v8 $1.s -o $1.elf -l:libstdc++.a -static

# generate disassembly
# Assembly listings (.txt) are off by default; set BUILD_LISTINGS=1 to write them.
if [ "${BUILD_LISTINGS:-0}" = 1 ]; then "$objdump" -d $1.elf >$1.txt; fi

#cp $1.s /mnt/c/users/david/onedrive/sparcos/c_tests
#cp $1.elf /mnt/c/users/david/onedrive/sparcos/c_tests
#cp $1.txt /mnt/c/users/david/onedrive/sparcos/c_tests
