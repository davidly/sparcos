#!/usr/bin/env bash
# Copy a staged Windows toolchain from WSL into a Windows checkout.
set -euo pipefail
if (( $# < 2 || $# > 3 )); then
    echo "Usage: $0 STAGED_TOOLCHAIN WINDOWS_SPARCOS_DIRECTORY [LOCAL_WINDOWS_STORE]" >&2
    exit 2
fi
source_dir=$(realpath "$1")
checkout=$(realpath "$2")
name=gcc-14.3.0-windows-x64
target=sparc-buildroot-linux-uclibc
destination="$checkout/$name"
store=$checkout
if [[ $# == 3 ]]; then
    mkdir -p "$3"
    store=$(realpath "$3")
fi
package="$store/$name"
[[ -f "$source_dir/bin/$target-gfortran.exe" &&
   -f "$source_dir/lib/gcc/$target/14.3.0/libgcc.a" ]] || {
    echo "The staged toolchain is incomplete." >&2
    exit 1
}
for directory in "$destination" "$package"; do
    if [[ -e $directory || -L $directory ]]; then
        echo "Destination already exists: $directory" >&2
        exit 1
    fi
done
stage=$(mktemp -d "$store/.$name.XXXXXX")
trap 'rm -rf -- "$stage"' EXIT
# Preserve Linux UAPI headers whose names differ only by case.
for netfilter in netfilter netfilter_ipv4 netfilter_ipv6; do
    directory="$stage/$target/sysroot/usr/include/linux/$netfilter"
    mkdir -p "$directory"
    fsutil.exe file setCaseSensitiveInfo "$(wslpath -w "$directory")" enable
    touch "$directory/.case-probe"
    if [[ -e $directory/.CASE-PROBE ]]; then
        echo 'Use a local NTFS store outside OneDrive as the third argument.' >&2
        exit 1
    fi
    rm -- "$directory/.case-probe"
done
cp -rL "$source_dir/." "$stage/"
diff -qr -- "$source_dir/$target/sysroot/usr/include/linux" \
    "$stage/$target/sysroot/usr/include/linux"
mv -T --no-clobber "$stage" "$package"
if [[ -e $stage ]]; then
    echo "Destination appeared during installation: $package" >&2
    exit 1
fi
trap - EXIT
if [[ $package != "$destination" ]]; then
    win_destination=$(wslpath -w "$destination" | sed "s/'/''/g")
    win_package=$(wslpath -w "$package" | sed "s/'/''/g")
    powershell.exe -NoProfile -Command "\$ErrorActionPreference='Stop'; New-Item -ItemType Junction -Path '$win_destination' -Target '$win_package' | Out-Null"
fi
printf 'Installed %s\n' "$destination"
