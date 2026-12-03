@echo off
setlocal
set "opt=%~1"
if not defined opt set "opt=3"
for %%o in (0 1 2 3 fast) do if "%opt%"=="%%o" goto opt_ok
echo Invalid optimization level. Use 0, 1, 2, 3, or fast. >&2
exit /b 2

:opt_ok
set "tc=%~dp0..\gcc-14.3.0-windows-x64\bin\sparc-buildroot-linux-uclibc"
pushd "%~dp0" || exit /b 1
rem The Git checkout contains these headers. The OneDrive tree shares them.
"%tc%-g++.exe" -DNDEBUG -DSPARCOS -DTARGET_BIG_ENDIAN -fno-builtin -I.. -I"..\..\djl" -O%opt% -mcpu=v8 -static "..\sparcos.cxx" "..\sparc.cxx" -o sparcos.elf || goto failed
rem Assembly listings (.txt) are off by default; set BUILD_LISTINGS=1 to write them.
if not "%BUILD_LISTINGS%"=="1" goto skip_listing
"%tc%-objdump.exe" -d sparcos.elf > sparcos.txt || goto failed
:skip_listing
popd
exit /b 0

:failed
popd
exit /b 1
