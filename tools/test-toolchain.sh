#!/bin/bash
# Source from the test build scripts. No PATH changes are required.
_sparcos_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
if [ "$(uname -s)" = Darwin ]; then
    gccpath="$_sparcos_root/toolchains/sparc-gcc-14.3.0-macos/bin"
else
    gccpath="$_sparcos_root/gcc-14.3.0/bin"
fi
gcc="$gccpath/sparc-linux-gcc"
gfortran="$gccpath/sparc-linux-gfortran"
objdump="$gccpath/sparc-buildroot-linux-uclibc-objdump"
