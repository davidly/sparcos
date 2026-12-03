@echo off
setlocal
if "%~1"=="" (
    echo Usage: %~nx0 source-basename >&2
    exit /b 2
)
set "tc=%~dp0..\gcc-14.3.0-windows-x64\bin\sparc-buildroot-linux-uclibc"
pushd "%~dp0" || exit /b 1
if not exist "%~1.s" (
    echo Source not found: "%~1.s" >&2
    goto failed
)
"%tc%-gcc.exe" -nostdlib -mcpu=v8 -static "%~1.s" -o "%~1.elf" || goto failed
rem Assembly listings (.txt) are off by default; set BUILD_LISTINGS=1 to write them.
if not "%BUILD_LISTINGS%"=="1" goto skip_listing
"%tc%-objdump.exe" -d "%~1.elf" > "%~1.txt" || goto failed
:skip_listing
popd
exit /b 0

:failed
popd
exit /b 1
