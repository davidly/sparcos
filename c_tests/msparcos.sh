#!/bin/bash
#set -x
set -e

if [ "$1" == "" ]; then
    optlevel="3"
else
    optlevel="$1"
fi

source "$(dirname -- "$0")/../tools/test-toolchain.sh"

# SPARC quad math always uses the bundled SoftFloat, as in tools/build-host.sh.
softfloat=../third_party/softfloat
softfloat_dir=$(mktemp -d "${TMPDIR:-/tmp}/msparcos-softfloat.XXXXXX")
trap 'rm -rf -- "$softfloat_dir"' EXIT
softfloat_objects=()
for source in "$softfloat"/source/*.c "$softfloat"/source/8086-SSE/*.c; do
    object="$softfloat_dir/$(basename "$source" .c).o"
    "$gcc" -x c -O2 -w -mcpu=v8 -DSOFTFLOAT_FAST_INT64 -DINLINE_LEVEL=0 \
        -I "$softfloat" -I "$softfloat/source/include" -I "$softfloat/source/8086-SSE" \
        -c "$source" -o "$object"
    softfloat_objects+=("$object")
done

"$gcc" -x c++ -DNDEBUG -DSPARCOS -DSPARCOS_SOFTFLOAT -DTARGET_BIG_ENDIAN -I.. -O$optlevel -mcpu=v8 ../sparcos.cxx ../sparc.cxx -x none "${softfloat_objects[@]}" -o sparcos.elf -l:libstdc++.a -static
# Assembly listings (.txt) are off by default; set BUILD_LISTINGS=1 to write them.
if [ "${BUILD_LISTINGS:-0}" = 1 ]; then "$objdump" -d sparcos.elf >sparcos.txt; fi

#cp sparcos.elf /mnt/c/users/david/onedrive/sparcos/c_tests
#cp sparcos.txt /mnt/c/users/david/onedrive/sparcos/c_tests
