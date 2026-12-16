# sparcos
Run Sparc v8 32-bit Linux binaries on Windows, Linux, and macOS on many ISAs.

I built 32-bit sparc v8 compilers on AMD64 and Arm64 running Ubuntu using [buildroot](https://gitlab.com/buildroot.org/buildroot/). I edited the configuration to include C++ and FORTRAN commpilers as well. I also built and tested the sparc compilers on a Raspberry PI 5.

The c_tests and f_tests folders have C/C++ and FORTRAN test source files, build scripts, and test scripts. The build scripts assume the tools have been put in a folder under sparcos called gcc-14.3.0 (the version I built). (I copy buildroot's output/host/* files to the gcc-14.3.0 directory)

I validated sparcos built with the sparc compiler will run itself and pass all of the tests when run nested. I've also tested with my emulators NTVCM, NTVAO, RVOS, ARMOS, M68, X64OS, and X32OS. When those emulators are built for sparc and run in sparcos all of their test cases pass as well.

Supervisor mode is not implemented. Only usermode static binaries will run.

Sparcos was built and tested on Windows running on both AMD64 and Arm64. It was also tested on Ubuntu running on both AMD64 and Arm64. It was built for RISC-V64 and run on RISC-V64 hardware and in my RVOS emulator as well. Also tested on 64-bit Raspbery PI 5 and 32-bit Raspberry PI 4.

## Running all tests

After building the test binaries, run `./runall.sh` on macOS/Linux or
`runall.bat` on Windows from the repository root to run both `c_tests`
and `f_tests`. Emulator selections such as `nested` are forwarded to both
suites: `./runall.sh nested` or `runall.bat nested`. Each suite keeps its
own output file and baseline comparison. Both suites run even if one
reports a failure; the root script returns nonzero if either suite does.

The Fortran suite includes these additional self-checking tests at all five
optimization levels. Each exits nonzero on failure and prints one stable
success line:

- `unformatted`: mixed-kind sequential records, rewind/backspace/EOF, and
  byte-level big-endian stream I/O. Named temporary files are deleted on
  close; scratch files currently hit the emulator's unsupported `umask` syscall.
- `arrays`: allocation with nondefault bounds, negative/nonunit strides,
  array descriptors, copy-in/copy-out temporaries, transpose, reductions,
  and overlapping assignment.
- `complexmath`: single/double complex arithmetic, division, conjugation,
  magnitude, and complex square root with finite-value tolerances.
- `recursion`: 49 recursive frames with live local arrays and mixed arguments
  extending beyond the SPARC argument registers.
- `int64bits`: signed division/remainders, multiword arithmetic, cross-word
  shifts/extraction/rotation, and bit operations.
- `characters`: character results, hidden lengths, substrings, strided
  character arrays, internal formatted I/O, and conversion-error handling.

These tests avoid IEEE special-value assertions that `-Ofast` may invalidate.

## Linux / WSL cross-compiler

The scripts require a 32-bit SPARC v8 Linux/uClibc toolchain with C++,
GNU Fortran, and static target libraries. Installing only a SPARC assembler
or a 64-bit SPARC compiler is insufficient. The following x86-64 Ubuntu/WSL
procedure reproduces the GCC 14.3.0 installation tested with both suites.
It starts with the checksum-verified Bootlin SDK for binutils, libc, and
libstdc++, then builds the compiler programs and missing Fortran runtime.
The SDK alone does not include GNU Fortran.

Install host prerequisites:

```sh
sudo apt update
sudo apt install build-essential bison flex texinfo xz-utils curl dos2unix
```

Download and verify the sources into a work directory outside the checkout:

```sh
cd ~/github/sparcos
repo=$PWD
work=$HOME/sparcos-toolchain-build
prefix=$repo/gcc-14.3.0
target=sparc-buildroot-linux-uclibc
jobs=8                     # Reduce this on machines with less RAM.
mkdir -p "$work/downloads" "$work/src" "$work/linux-gcc-build"
cd "$work/downloads"
curl -fL --retry 3 -o linux-toolchain.tar.xz \
  https://toolchains.bootlin.com/downloads/releases/toolchains/sparcv8/tarballs/sparcv8--uclibc--stable-2025.08-1.tar.xz
curl -fL --retry 3 -o gcc-14.3.0.tar.xz \
  https://ftp.gnu.org/gnu/gcc/gcc-14.3.0/gcc-14.3.0.tar.xz
printf '%s  %s\n' \
  5d099c4ecdac8e030e04e5b5139e635a9a1faa64bb77f452b33ef469f93b6e46 linux-toolchain.tar.xz \
  e0dc77297625631ac8e50fa92fffefe899a4eb702592da5c32ef04e2293aca3a gcc-14.3.0.tar.xz \
  | sha256sum -c -
tar -xf linux-toolchain.tar.xz -C "$work"
tar -xf gcc-14.3.0.tar.xz -C "$work/src"
cd "$work/src/gcc-14.3.0"
./contrib/download_prerequisites --no-isl
```

GCC's downloader verifies its GMP, MPFR, MPC, and gettext archives. Use a
fresh installation prefix for the initial copy; keep the work directory
if resuming a build:

```sh
test ! -e "$prefix" || { echo 'Installation prefix already exists'; exit 1; }
cp -a "$work/sparcv8--uclibc--stable-2025.08-1" "$prefix"
(cd "$prefix" && ./relocate-sdk.sh)
export PATH="$prefix/bin:$PATH"
cd "$work/linux-gcc-build"
"$work/src/gcc-14.3.0/configure" \
  --target="$target" --prefix="$prefix" \
  --with-sysroot="$prefix/$target/sysroot" --with-cpu=v8 \
  --enable-languages=c,c++,fortran --enable-__cxa_atexit \
  --enable-threads=posix --enable-tls --with-gnu-as --with-gnu-ld \
  --disable-multilib --disable-nls --disable-libssp --disable-libquadmath \
  --disable-libquadmath-support --disable-decimal-float --without-zstd \
  --disable-plugin --disable-lto --disable-bootstrap --disable-werror
make MAKEINFO=true -j"$jobs" all-gcc
make MAKEINFO=true install-gcc

# SPARC v8 has no compare-and-swap instruction. Disable libbacktrace's
# cross-configure assumptions about atomic operations.
libbacktrace_cv_sys_sync=no libbacktrace_cv_sys_atomic=no \
  make MAKEINFO=true -j"$jobs" all-target-libgcc configure-target-libbacktrace
# Without atomics, GCC 14's backtrace sources have unused variables.
make -C "$target/libbacktrace" MAKEINFO=true WARN_FLAGS="-Wall -Wextra" -j"$jobs"
libbacktrace_cv_sys_sync=no libbacktrace_cv_sys_atomic=no \
  make MAKEINFO=true -j"$jobs" all-target-libgfortran
make MAKEINFO=true install-target-libgfortran
for tool in gcc g++ gfortran; do
  ln -sf "$target-$tool" "$prefix/bin/sparc-linux-$tool"
done
```

Build the emulator and tests, then run both suites:

```sh
cd "$repo"
bash m.sh
(cd c_tests && bash mall.sh)
(cd f_tests && bash mall.sh)
bash runall.sh
```

The test scripts select `gcc-14.3.0/bin` directly; future shells need no
PATH changes. Run tests in a terminal so terminal-control tests have a TTY.
Baseline comparison normalizes host metadata and known compiler-dependent
fields as described below. Other output differences still make `runall` return
nonzero. The binary128 baseline requires `tf128` to succeed.

Keep the work directory until the Windows build below is complete if both
host toolchains are needed. Afterwards it contains only disposable sources,
archives, and build objects; the installed toolchains are self-contained.

## macOS Apple Silicon cross-compiler

The native macOS tools use GCC 14.3.0 and binutils 2.43.1 to produce static,
32-bit big-endian SPARC v8 Linux/uClibc executables. C, C++, fixed-form
Fortran, free-form Fortran, and assembly are supported. Target headers,
startup objects, libgcc, and libstdc++ come from the checksum-verified
Bootlin `sparcv8--uclibc--stable-2025.08-1` SDK; the compiler programs,
binutils, and libgfortran are built from source on the Mac. Linux host
executables from that SDK are not used. LTO and libquadmath are disabled.

Install Xcode Command Line Tools and Homebrew prerequisites, then build:

```sh
xcode-select --install  # Only if developer tools are not already installed.
brew install gmp mpfr libmpc isl
cd ~/github/sparcos
JOBS=8 bash tools/build-macos-toolchain.sh /private/tmp/sparcos-macos-build
```

The build downloads its source archives, checks SHA-256 hashes, and installs
under `toolchains/sparc-gcc-14.3.0-macos`. Keep the work directory to resume
a build; use a fresh work directory if changing the installation prefix
(the optional second argument). The installed tools depend on the Homebrew
libraries in `/opt/homebrew`.

The test scripts select this compiler on macOS and keep the existing
`gcc-14.3.0` toolchain on Linux. No shell PATH changes are needed. Run the
scripts from their test directory:

```sh
cd c_tests
./m.sh e 2           # Compile the .c source as C++, matching the Linux scripts.
./ma.sh esp          # Assembly with the C runtime.
./maa.sh tf128       # Assembly without the C runtime.
./mall.sh           # All C/C++ and assembly tests, plus nested sparcos.
../sparcos bin2/e.elf
cd ../f_tests
./m.sh mm 2          # Fixed-form Fortran.
./mf90.sh primes 2   # Free-form Fortran.
./mall.sh           # All Fortran tests at all five optimization levels.
../sparcos bin2/primes.elf
```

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
    /mnt/c/github/sparcos
```

The build reads the GCC 14.3.0, binutils 2.43.1, GMP 6.3.0, MPFR 4.1.1,
and MPC 1.3.1 release archives from Buildroot's respective download
subdirectories. If those archives are missing, recover them using the
matching Buildroot checkout and its download cache.

### Windows build without a Buildroot download cache

If you built the Linux compiler using the procedure above, its verified
GCC prerequisite sources can also build the Windows tools. These are GMP
6.2.1, MPFR 4.1.0, and MPC 1.2.1. Prepare the cache layout and a work copy
of the Windows helper selecting those versions (the helper's defaults
instead match the original Buildroot cache):

```sh
cd ~/github/sparcos
repo=$PWD
work=$HOME/sparcos-toolchain-build
src=$work/src/gcc-14.3.0
dl=$work/windows-downloads
mkdir -p "$dl"/{gcc,binutils,gmp,mpfr,mpc}
ln -sf "$work/downloads/gcc-14.3.0.tar.xz" "$dl/gcc/"
curl -fL --retry 3 -o "$dl/binutils/binutils-2.43.1.tar.xz" \
  https://ftp.gnu.org/gnu/binutils/binutils-2.43.1.tar.xz
printf '%s  %s\n' \
  13f74202a3c4c51118b797a39ea4200d3f6cfbe224da6d1d95bb938480132dfd \
  "$dl/binutils/binutils-2.43.1.tar.xz" | sha256sum -c -
ln -sf "$src/gmp-6.2.1.tar.bz2" "$dl/gmp/"
ln -sf "$src/mpfr-4.1.0.tar.bz2" "$dl/mpfr/"
ln -sf "$src/mpc-1.2.1.tar.gz" "$dl/mpc/"
sed -e 's/gmp-6.3.0.tar.xz/gmp-6.2.1.tar.bz2/g' \
    -e 's/gmp-6.3.0/gmp-6.2.1/g' \
    -e 's/mpfr-4.1.1.tar.xz/mpfr-4.1.0.tar.bz2/g' \
    -e 's/mpfr-4.1.1/mpfr-4.1.0/g' \
    -e 's/mpc-1.3.1/mpc-1.2.1/g' \
    tools/build-windows-toolchain.sh > "$work/build-windows.sh"
JOBS=8 bash "$work/build-windows.sh" "$repo/gcc-14.3.0" "$dl" "$work/windows"

# Include the Fortran C interoperability header installed by the Linux
# runtime build; the Windows helper already copies libgfortran and finclude.
target=sparc-buildroot-linux-uclibc
staged=$work/windows/gcc-14.3.0-windows-x64
cp "$repo/gcc-14.3.0/lib/gcc/$target/14.3.0/include/ISO_Fortran_binding.h" \
   "$staged/lib/gcc/$target/14.3.0/include/"
bash tools/install-windows-toolchain.sh "$staged" /mnt/c/github/sparcos
```

Install the MinGW prerequisites from the preceding Windows section first,
and finish the Linux Fortran runtime build before starting the Windows
helper so that it copies the complete target libraries. Use a fresh
Windows work directory if changing prerequisites or configure options.
The installer expects its destination not to exist.

The optional third installer argument stores the compiler on local NTFS, with a junction named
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


## Parallel regression tests

Python 3.7 or newer runs the regression tests on macOS, Linux, and Windows.
Build the emulator and guest test binaries first using the instructions above.
From the repository root:

```sh
python3 runall.py -j 4
python3 runall.py --only nantst --opt fast -j 4
python3 runall.py --suite c --no-compare -j 4
python3 runall.py --list
```

On Windows use `py -3 runall.py` (or `python runall.py`). Existing `runall.sh`
and `runall.bat` commands are thin launchers and forward their arguments.
Python owns the test lists, scheduling, output collection, and baseline comparison;
there is no separate shell/batch test list. `test_suites.json` defines this
repository's suites. The identical `runall.py` engine is vendored in each emulator
repository so normal testing needs no sibling checkout or Python packages.

The default worker count is the smaller of eight and the CPU count. Output is
collected in the original test order, regardless of completion order. The
`scheduling` policies in `test_suites.json` identify filesystem readers, writers,
and tests that can run freely. Writers that share a fixture group retain their
original order. Different fixture groups (for example `trw.dat`, `trw2.dat`, and
`sorted.txt`) can overlap, as can unrelated CPU tests. Directory scanners read
all fixture groups and exclude writers, while other readers can overlap them.
Waiting for a resource does not occupy a worker, so the scheduler can run
independent tests further down the queue.

`sleeptm` runs in parallel: its busy loop stops after elapsed wall time, so it
does not require a dedicated core. Explicit barriers and interactive terminal
tests still drain the pool. Scripts retain a global barrier unless their segment
explicitly sets `serial: false` and has an audited scheduling policy.
Noninteractive terminal tests are skipped without draining it. A checkout lock
prevents two runners from modifying the same fixtures simultaneously. `--list` shows resource constraints and global barriers.
Profiles without an audited scheduling policy retain the conservative legacy behavior.

Fortran array, complex arithmetic, recursion, and character tests run in parallel.
The `unformatted` variants share temporary files and serialize with each other.

The original transcript filenames and baselines are retained. Each transcript
also has a `.stderr` companion, and mismatches produce a `.diff`. A JSON results
report records test status, commands, exit codes, and duration. Comparison
normalizes checkout prefixes, inherited host timezone observations, address fields,
and file-search metadata; filenames and source sizes remain checked. Optional
termios header features accept only their known constant values. m68's compiler
transcript also ignores blank lines in legacy compiler banners.

The deliberately overflow-heavy `ttypes` test documents compiler-dependent
results. Comparison permits bounded float rounding (relative tolerance `2e-6`)
and `sumB` variations for its affected `int32/int16`, `uint32/int32`, and
`uint64/float` pairs, while preserving the operation, types, dimensions, other
integer totals, and row count. Rust's `r32 acos` display permits `1e-6` relative
rounding. These are specific field rules, not a general numeric tolerance;
NaN/infinity, signed zero, missing rows, matrix results, and other output remain
strict. The JSON report records accepted numeric-line counts, and raw transcripts
retain the original values.

`--output-dir PATH` places reports outside the checkout. A nonzero runner exit
status indicates execution failures or remaining baseline differences.

`--only` accepts an application name or test-name glob (quote globs in the shell).
`--opt` selects optimization levels; both options disable full-suite baseline
comparison because they produce partial transcripts. Repeat `--suite` to select
multiple suites; use `--list` to inspect their tests. `--no-compare` checks execution
without comparing historical output. Missing binaries fail by default;
`--skip-missing` explicitly reports them as skipped. `--timeout SECONDS` limits
each process and kills its process tree on expiry; the default is unlimited.

The default run also discovers every `tests/test_*.py` module in the `unit`
suite. Failures fail the overall command; optional dependencies and platform
checks retain their prerequisite skips. `--suite unit` runs only Python tests;
`--skip-unit-tests` runs only guest regressions. Both options also work with
`runall.bat`. Modules in a unittest segment's `opt_in_modules` run only when
named with `--enable-unit-test MODULE` (repeatable); `--list` shows them.
`test_matrix_sqrt` is opt-in because it compiles `c_tests/mm.c` natively with
a sanitizer, which can take minutes on small hosts under a parallel run.
Unit diagnostics and status appear under `tests/unit_tests.txt`,
`tests/unit_tests.txt.stderr`, and `runall_results.json` (or `--output-dir`).
Unit diagnostics have no
historical baseline; guest transcripts and baseline checks are retained.

Audited modules that use isolated fixtures start alongside guest work in the
same worker pool. New modules stay behind guest execution until audited in
`guest_safe_modules`. Modules that modify shared artifacts remain isolated;
Selected modules with independent methods are split into separate Python
processes (`split_modules`); discovery still finds every method automatically,
and unittest initializes its fixtures in each process. Other modules keep their
class fixtures together. Reports retain their original order.

`-j` defaults to all CPUs available to the process, respecting CPU affinity
where supported; `-j N` sets an explicit worker count. Long random-program
checks compile their fast and reference harnesses concurrently when more than
one worker is available. Coverage and corpus sizes remain unchanged.

The positional emulator selection is retained, for example `python3 runall.py nested`
or `python3 runall.py rvos` where supported by the built guest emulators. `native`
executes test binaries directly on a compatible host. `--emulator PATH` overrides
the executable, and repeatable `--emulator-arg=-h:200` supplies arguments.

Runner scheduling, ordering, fixtures, failure handling, and timeout behavior can
be checked without building guest programs:

```sh
python3 -m unittest discover -s tests -p test_runall.py
```

Release builds made with g++ or clang++ run common instructions in a second,
faster instruction loop, `run_fast()` in `sparc.cxx`. Debug and MSVC builds don't.
Build with `CXXFLAGS=-DSPARC_NO_FAST_TIER ./mr.sh` to turn it off.
`tests/test_fast_tier.py` runs random programs through it and the original loop, and
requires identical registers, condition codes, memory, and instruction counts.
`FAST_TIER_PROGRAMS` and `FAST_TIER_SEED` change the number of programs and the seed.
`tests/fast_tier_fuzz.cxx` describes how to replay the same programs on big-endian
hosts.

The `f_tests/runall.sh` and `f_tests/runall.bat` launchers select the Fortran suite
through the same root Python runner.

The `c_tests/runall.sh` and `c_tests/runall.bat` launchers select C and assembly
through that runner as well.


### Native macOS build and binary128

Use `./mr.sh` to build the host emulator with the default compiler (Apple Clang),
or select another with `CXX=/path/to/compiler`. It uses the SDK selected by
`xcrun`. Quad math comes from the bundled SoftFloat (see below), so neither GCC
nor libquadmath is needed. For GCC, the script defaults to a macOS 15.0
deployment target to avoid older GCC releases inferring invalid version numbers
on newer hosts. Override this with `MACOSX_DEPLOYMENT_TARGET` if needed. The
guest SPARC cross-compiler is separate from this host compiler.


### Cross-built nested emulators

With all sibling emulator checkouts and their cross-compilers installed, build
all six emulators for all six ISAs from the rvos checkout. The same command also
builds the ntvdm (8086 + DOS), ntvcm (Z80 + CP/M) and ntvao (6502 + Apple 1)
emulators from their sibling checkouts for each ISA:

```sh
python3 tools/build-nested-emulators.py -j 4
```

The builder writes `<target-repository>/bin/<inner-emulator>`; 32-bit x86 uses
`x64os/x32bin/<inner-emulator>` alongside the x64 `bin` directory. m68's startup
and newlib BSP objects are built privately, without replacing test objects.
`--target m68` or `--inner rvos` restricts the matrix (both are repeatable);
`--inner` also accepts ntvdm, ntvcm and ntvao.
`--build-dir PATH` retains objects and logs at a chosen location; the default is
a fresh temporary directory. `NESTED_<TARGET>_CXX` overrides a target compiler,
for example `NESTED_RVOS_CXX=/usr/bin/riscv64-linux-gnu-g++`.

In the repository whose test suite you want to run, choose the outer emulator:

```sh
python3 runall.py --outer rvos -j 4
python3 runall.py rvos --only tcmp --opt 2 --no-compare
python3 runall.py nested --only tcmp --opt 2 --no-compare
```

`--outer rvos` and positional `rvos` select the sibling RISC-V host executable
and its `bin/<this-emulator>` binary, even when this emulator is rvos itself.
`nested` selects this emulator as the outer host. Omitting an outer/mode retains
normal execution through the host executable. `--emulator PATH` overrides the
outer executable while retaining automatic inner-binary selection. Legacy
suffixed binary locations are fallback options; canonical `bin` builds win.
For x32 tests use `--variant x32os`; as an outer host, `--outer x32os` selects
`x64os/x32bin/<inner-emulator>`.

## Host builds on Linux and macOS

```sh
./m.sh     # Debug: -O0 -g3, DEBUG defined, assertions enabled
./mr.sh    # Release: -O3, NDEBUG defined
./ms.sh    # Sanitized debug build with ASan and UBSan at -O1
```

Run `./runall.sh` after `./ms.sh` to test with sanitizers.
The sanitized emulator keeps assertions enabled and stops on the first sanitizer error.
Use a compiler with the AddressSanitizer and UndefinedBehaviorSanitizer runtimes.

All three launchers work from any current directory and write the named emulator in
the checkout. Linux sanitizer builds use dynamic linking. Debug and release builds
on Linux link statically by default. Set `STATIC=0` for dynamic linking. macOS uses the selected SDK and normal system linking. The shared
`tools/build-host.py` contains the platform and compiler selection. The shell and batch launchers require Python 3.

On macOS and Linux, native builds and C++ unit-test harnesses prefer `clang++`
when available, falling back to `g++`. An explicit `CXX` takes precedence.

Set `CXX` to a compiler executable (for example `CXX=clang++ ./mr.sh`).
`CPPFLAGS`, `CXXFLAGS`, `LDFLAGS`, and `LDLIBS` accept whitespace-separated
flags; additional quoted compiler arguments may be passed to any launcher.
Use `OUTPUT=/path/to/emulator` to choose another output, or
`CXXFLAGS=-flto ./mr.sh` to enable link-time optimization. `--help` lists the
interface. Old platform/compiler-specific host launchers have been removed;
Windows batch files and guest cross-compilation scripts retain their own roles.

On macOS the deployment-target workaround for older GCC is preserved and
`MACOSX_DEPLOYMENT_TARGET` is honored.

### Register windows and C++ exception unwinding

The Linux `ta 3` handler spills live caller register windows to big-endian guest ABI
stack slots and makes subsequent restores reload callers from memory. Window
overflow and underflow use the same endian-aware spill/fill operations. This
allows GCC's unwinder to inspect and edit saved registers.

`c_tests/twindow.s` checks register spill bytes, frames beyond the hardware window
count, and reloads after edits to saved local/input registers. `tunwind.c` checks
exception payloads and identity across rethrows, live local values, and exactly
one destructor per frame in reverse order at depths 0, 3, 12, and 40. Both are
part of the normal build and regression lists; `tunwind` runs at all five
optimization levels.

Every SPARCOS build, on every host and compiler, implements SPARC quad (IEEE
binary128) instructions with the bundled Berkeley SoftFloat in
`third_party/softfloat`, so quad results are identical and correctly rounded
everywhere. Host implementations differ: for example, Ubuntu 22.04's libquadmath
returns `sqrtq(2)` one ulp too large.
`tools/build-host.py` compiles it for Windows, Linux and
macOS (defining `SPARCOS_SOFTFLOAT`), and the nested builder compiles it for each
target with that target's byte order and places the required
`SoftFloat-LICENSE.txt` beside the executable.
