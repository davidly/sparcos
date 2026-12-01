#!/usr/bin/env bash
# Build Windows x64 host tools using the existing Linux SPARC toolchain.
set -euo pipefail
if [[ $# != 3 ]]; then
    echo "Usage: $0 LINUX_TOOLCHAIN BUILDROOT_DL WORK_DIRECTORY" >&2
    exit 2
fi
linux=$(realpath "$1")
downloads=$(realpath "$2")
mkdir -p "$3"
work=$(realpath "$3")
prefix="$work/gcc-14.3.0-windows-x64"
target=sparc-buildroot-linux-uclibc
host=x86_64-w64-mingw32
version=14.3.0
gcc_src="$work/src/gcc-$version"
binutils_src="$work/src/binutils-2.43.1"
jobs=${JOBS:-8}

if [[ $("$linux/bin/$target-gcc" -dumpfullversion) != "$version" ||
      $("$linux/bin/$target-gcc" -dumpmachine) != "$target" ]]; then
    echo "Expected GCC $version for $target" >&2
    exit 1
fi
command -v "$host-g++" > /dev/null
build=$(gcc -dumpmachine)
export PATH="$linux/bin:$PATH"
export LDFLAGS=-static
mkdir -p "$work"/{src,binutils-build,gcc-build} "$prefix/$target"
unpack() {
    local package=$1 archive=$2 directory=$3
    if [[ ! -d $directory ]]; then
        tar -xf "$downloads/$package/$archive" -C "$(dirname "$directory")"
    fi
}
unpack gcc "gcc-$version.tar.xz" "$gcc_src"
unpack binutils binutils-2.43.1.tar.xz "$binutils_src"
unpack gmp gmp-6.3.0.tar.xz "$gcc_src/gmp-6.3.0"
unpack mpfr mpfr-4.1.1.tar.xz "$gcc_src/mpfr-4.1.1"
unpack mpc mpc-1.3.1.tar.gz "$gcc_src/mpc-1.3.1"
for prerequisite in gmp-6.3.0 mpfr-4.1.1 mpc-1.3.1; do
    ln -sfn "$prerequisite" "$gcc_src/${prerequisite%%-*}"
done

# The Buildroot target files are SPARC binaries and headers shared by both
# host toolchains. Dereference symlinks so the result can be copied to NTFS.
cp -aL "$linux/$target/include" "$prefix/$target/"
mkdir -p "$prefix/$target/"{lib,sysroot/usr}
for subdir in lib usr/lib usr/include; do
    mkdir -p "$prefix/$target/sysroot/$subdir"
    cp -aL "$linux/$target/sysroot/$subdir/." "$prefix/$target/sysroot/$subdir/"
done
cp -aL "$linux/$target/lib/." "$prefix/$target/lib/"

cd "$work/binutils-build"
"$binutils_src/configure" --build="$build" --host="$host" --target="$target" \
    --prefix="$prefix" --with-sysroot="$prefix/$target/sysroot" \
    --disable-nls --disable-werror --disable-gdb --disable-sim --disable-gprofng --disable-plugins
make -j"$jobs" all-binutils all-gas all-ld
make install-binutils install-gas install-ld

cd "$work/gcc-build"
"$gcc_src/configure" --build="$build" --host="$host" --target="$target" \
    --prefix="$prefix" --with-sysroot="$prefix/$target/sysroot" \
    --with-build-time-tools="$linux/$target/bin" \
    --with-cpu=v8 --enable-languages=c,c++,fortran --enable-__cxa_atexit \
    --enable-threads=posix --enable-tls --with-gnu-as --with-gnu-ld \
    --disable-multilib --disable-nls --disable-libssp --disable-libquadmath \
    --disable-libquadmath-support --disable-decimal-float --without-zstd \
    --disable-plugin --disable-lto
make -j"$jobs" all-gcc
make install-gcc

# install-gcc installs host programs but does not install target libgcc,
# startup objects, or the matching Fortran include files.
runtime="$linux/lib/gcc/$target/$version"
gcc_lib="$prefix/lib/gcc/$target/$version"
cp -aL "$runtime/"*.o "$runtime/"*.a "$gcc_lib/"
if [[ -d $runtime/finclude ]]; then
    cp -aL "$runtime/finclude" "$gcc_lib/"
fi

# Some MinGW programs import runtime DLLs even with static linking requested.
# Include them beside the drivers and child programs.
for dll in libwinpthread-1.dll libgcc_s_seh-1.dll libstdc++-6.dll; do
    host_dll=$("$host-g++" -print-file-name="$dll")
    for directory in "$prefix/bin" "$prefix/$target/bin" "$prefix/libexec/gcc/$target/$version"; do
        cp -L "$host_dll" "$directory/"
    done
done
find "$prefix" -type f -name '*.exe' -exec "$host-strip" --strip-debug {} +
printf 'Windows toolchain staged in %s\n' "$prefix"
