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
# Older GCC releases infer an invalid deployment target on newer macOS hosts.
# GCC 14 was built for macOS 15; keep that baseline unless explicitly overridden.
deployment_flags=()
if "$CXX" -dM -E -x c++ /dev/null | grep -q '__GNUC__' &&
   ! "$CXX" -dM -E -x c++ /dev/null | grep -q '__clang__'; then
    deployment_flags=("-mmacosx-version-min=${MACOSX_DEPLOYMENT_TARGET:-15.0}")
fi
quad_flags=()
if "$CXX" -dM -E -x c++ /dev/null | grep -Eq '__FLT128_MANT_DIG__ 113|__SIZEOF_FLOAT128__|__FLOAT128__'; then
    quad_flags=(-lquadmath)
fi
"$CXX" -isysroot "$sdk" "${deployment_flags[@]}" -DSPARCOS -O3 -DNDEBUG -fsigned-char -I . sparcos.cxx sparc.cxx -o sparcos "${quad_flags[@]}"
