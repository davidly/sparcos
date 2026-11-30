# sparcos
Run Sparc v8 32-bit Linux binaries on Windows, Linux, and macOS on many ISAs.

I built 32-bit sparc v8 compilers on AMD64 and Arm64 running Ubuntu using [buildroot](https://gitlab.com/buildroot.org/buildroot/). I edited the configuration to include C++ and FORTRAN commpilers as well. I also built and tested the sparc compilers on a Raspberry PI 5.

The c_tests and f_tests folders have C/C++ and FORTRAN test source files, build scripts, and test scripts. The build scripts assume the tools have been put in a folder under sparcos called gcc-14.3.0 (the version I built). (I copy buildroot's output/host/* files to the gcc-14.3.0 directory)

I validated sparcos built with the sparc compiler will run itself and pass all of the tests when run nested. I've also tested with my emulators NTVCM, NTVAO, RVOS, ARMOS, M68, X64OS, and X32OS. When those emulators are built for sparc and run in sparcos all of their test cases pass as well.

Supervisor mode is not implemented. Only usermode static binaries will run.

Sparcos was built and tested on Windows running on both AMD64 and Arm64. It was also tested on Ubuntu running on both AMD64 and Arm64. It was built for RISC-V64 and run on RISC-V64 hardware and in my RVOS emulator as well. Also tested on 64-bit Raspbery PI 5 and 32-bit Raspberry PI 4.

## Windows x64 cross-compiler

The Windows tools produce the same 32-bit big-endian SPARC Linux/uClibc
ELF format as the WSL toolchain. The build uses GCC 14.3.0 and binutils
2.43.1 and copies the SPARC headers, startup objects, and libraries from
the GCC 14.3.0 Buildroot toolchain. It builds Windows-native C, C++,
Fortran, assembler, and linker executables. This build supports static
linking and does not enable LTO.

Build from an Ubuntu WSL shell with the existing Buildroot downloads
and Linux-hosted SPARC toolchain. Keep the build directory on the WSL
filesystem. The build can take several minutes and uses parallel jobs
controlled by `JOBS`.

```sh
sudo apt update
sudo apt install build-essential bison flex texinfo xz-utils g++-mingw-w64-x86-64-posix
cd ~/github/sparcos
JOBS=8 bash tools/build-windows-toolchain.sh \
    "$PWD/gcc-14.3.0" "$HOME/github/buildroot/dl" "$HOME/sparcos-win-build"
bash tools/install-windows-toolchain.sh \
    "$HOME/sparcos-win-build/gcc-14.3.0-windows-x64" \
    /mnt/c/Users/david/OneDrive/sparcos \
    /mnt/c/Users/david/AppData/Local/Sparcos/toolchains
```

The build reads the GCC 14.3.0, binutils 2.43.1, GMP 6.3.0, MPFR 4.1.1,
and MPC 1.3.1 release archives from Buildroot's respective download
subdirectories. If those archives are missing, recover them using the
matching Buildroot checkout and its download cache.

The last argument stores the compiler on local NTFS, with a junction named
`gcc-14.3.0-windows-x64` inside `sparcos`. The sysroot has Linux headers
whose names differ only by case, and the installer preserves both names
using NTFS case-sensitive subdirectories. OneDrive can prevent enabling
that setting inside its sync tree. For a nonsynced checkout on NTFS, omit
the last argument to install directly in the checkout. Run the installer
on each Windows machine that needs the toolchain.

To compile and run from Windows PowerShell, change to the Windows
`sparcos` directory and run the following. The `-x c++` flag matches the
existing C test scripts, which compile their `.c` sources as C++.

```powershell
$tc = "$PWD\gcc-14.3.0-windows-x64\bin\sparc-buildroot-linux-uclibc"
& "$tc-g++.exe" --version
& "$tc-gfortran.exe" --version
& "$tc-as.exe" --version

& "$tc-g++.exe" -x c++ -O2 -mcpu=v8 -static c_tests/e.c -o e-cxx.elf
& "$tc-gfortran.exe" -O2 -mcpu=v8 -static f_tests/primes.f90 -o primes-f90.elf
& "$tc-gcc.exe" -mcpu=v8 -static c_tests/esp.s -o e-asm.elf
& "$tc-readelf.exe" -h e-asm.elf

.\sparcos.exe e-cxx.elf
.\sparcos.exe primes-f90.elf
.\sparcos.exe e-asm.elf
```

See the [GCC configure documentation](https://gcc.gnu.org/install/configure.html)
for the build, host, and target options used by the script.
