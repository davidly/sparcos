#!/bin/bash
#set -x
set -e

if [ "$1" == "" ]; then
    echo "Usage: m.sh <sourcefile> [optlevel]"
    echo "  optlevel: 0, 1, 2 (default), 3, fast"
    exit 1
fi

if ! test -f "$1.c"; then
    echo "File $1.c not found!"
    exit 1
fi

if [ "$2" == "" ]; then
    optlevel="2"
else
    optlevel="$2"
fi

source "$(dirname -- "$0")/../tools/test-toolchain.sh"

mkdir -p "bin$optlevel"

# nantst checks NaNs, infinities, and signed zeros, so it needs IEEE behavior even at -Ofast.
fpflags=(-O"$optlevel")
if [ "$1" = nantst ] && [ "$optlevel" = fast ]; then fpflags+=(-fno-fast-math); fi

# use -mcpu=v7 to generate mulscc instructions for integer multiplication
"$gcc" -x c++ "${fpflags[@]}" -mcpu=v8 "$1.c" -o "bin$optlevel/$1.elf" -l:libstdc++.a -latomic -static

# generate s file for reference
#"$gcc" -x c++ -O"$optlevel" -S -fverbose-asm -mcpu=v8 "$1.c" -o "bin$optlevel/$1.s"

# generate disassembly
# Assembly listings (.txt) are off by default; set BUILD_LISTINGS=1 to write them.
if [ "${BUILD_LISTINGS:-0}" = 1 ]; then "$objdump" -d "bin$optlevel/$1.elf" >"bin$optlevel/$1.txt"; fi

#cp $1.c /mnt/c/users/david/onedrive/sparcos/c_tests
#cp bin$optlevel/$1.elf /mnt/c/users/david/onedrive/sparcos/c_tests/bin$optlevel
#cp bin$optlevel/$1.txt /mnt/c/users/david/onedrive/sparcos/c_tests/bin$optlevel
