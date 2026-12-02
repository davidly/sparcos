#!/bin/bash
# GCC/libquadmath provides binary128 on Apple Silicon; Apple Clang does not.
set -e
script_dir="$(cd -- "$(dirname -- "$0")" && pwd)"
cd "$script_dir"
if [ -z "${CXX:-}" ]; then
    if command -v g++-14 >/dev/null 2>&1; then
        CXX=g++-14
    else
        CXX=g++
    fi
fi
sdk="$(xcrun --show-sdk-path)"
quad_flags=()
if "$CXX" -dM -E -x c++ /dev/null | grep -Eq '__FLT128_MANT_DIG__ 113|__SIZEOF_FLOAT128__|__FLOAT128__'; then
    quad_flags=(-lquadmath)
fi
"$CXX" -isysroot "$sdk" -DSPARCOS -O3 -DNDEBUG -fsigned-char -fno-builtin -I . sparcos.cxx sparc.cxx -o sparcos "${quad_flags[@]}"
