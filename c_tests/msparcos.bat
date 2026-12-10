@echo off
setlocal
set "opt=%~1"
if not defined opt set "opt=3"
for %%o in (0 1 2 3 fast) do if "%opt%"=="%%o" goto opt_ok
echo Invalid optimization level. Use 0, 1, 2, 3, or fast. >&2
exit /b 2

:opt_ok
set "root=%~dp0.."
set "tc=%root%\gcc-14.3.0-windows-x64\bin\sparc-buildroot-linux-uclibc"
set "softfloat=%root%\third_party\softfloat"
set "build=%TEMP%\msparcos-softfloat-%RANDOM%-%RANDOM%"
mkdir "%build%" || exit /b 1
pushd "%build%" || (
    rmdir "%build%"
    exit /b 1
)

rem Compile SoftFloat for the SPARC guest, using the same sources as msparcos.sh.
for %%s in ("%softfloat%\source\*.c" "%softfloat%\source\8086-SSE\*.c") do (
    "%tc%-gcc.exe" -x c -O2 -w -mcpu=v8 -DSOFTFLOAT_FAST_INT64 -DINLINE_LEVEL=0 ^
        -I"%softfloat%" -I"%softfloat%\source\include" -I"%softfloat%\source\8086-SSE" ^
        -c "%%~fs" -o "%%~ns.o" || goto failed
    >>softfloat.rsp echo "%%~ns.o"
)

"%tc%-g++.exe" -DNDEBUG -DSPARCOS -DSPARCOS_SOFTFLOAT -DTARGET_BIG_ENDIAN ^
    -I"%root%" -I"%root%\..\djl" -O%opt% -mcpu=v8 -static ^
    "%root%\sparcos.cxx" "%root%\sparc.cxx" @softfloat.rsp -o "%~dp0sparcos.elf" || goto failed

rem Assembly listings (.txt) are off by default; set BUILD_LISTINGS=1 to write them.
if "%BUILD_LISTINGS%"=="1" (
    "%tc%-objdump.exe" -d "%~dp0sparcos.elf" > "%~dp0sparcos.txt" || goto failed
)
set "result=0"
goto cleanup

:failed
set "result=1"

:cleanup
del /q "*.o" "softfloat.rsp" 2>nul
popd
rmdir "%build%"
exit /b %result%
