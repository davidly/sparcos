@echo off
setlocal
if "%~1"=="" (
    echo Usage: %~nx0 source-basename [0|1|2|3|fast] >&2
    exit /b 2
)
set "opt=%~2"
if not defined opt set "opt=2"
for %%o in (0 1 2 3 fast) do if "%opt%"=="%%o" goto opt_ok
echo Invalid optimization level. Use 0, 1, 2, 3, or fast. >&2
exit /b 2
:opt_ok
set "tc=%~dp0..\gcc-14.3.0-windows-x64\bin\sparc-buildroot-linux-uclibc"
pushd "%~dp0" || exit /b 1
if not exist "%~1.c" (
    echo Source not found: "%~1.c" >&2
    goto failed
)
if not exist "bin%opt%\" (
    mkdir "bin%opt%" || goto failed
)
rem nantst checks NaNs, infinities, and signed zeros, so it needs IEEE behavior even at -Ofast.
set "fpflags=-O%opt%"
if /i "%~1"=="nantst" if "%opt%"=="fast" set "fpflags=-Ofast -fno-fast-math"
"%tc%-g++.exe" -x c++ %fpflags% -mcpu=v8 -static "%~1.c" -o "bin%opt%\%~1.elf" -latomic || goto failed
rem Assembly listings (.txt) are off by default; set BUILD_LISTINGS=1 to write them.
if not "%BUILD_LISTINGS%"=="1" goto skip_listing
"%tc%-objdump.exe" -d "bin%opt%\%~1.elf" > "bin%opt%\%~1.txt" || goto failed
:skip_listing
popd
exit /b 0

:failed
popd
exit /b 1
