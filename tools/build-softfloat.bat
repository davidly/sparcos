@echo off
setlocal
set "softfloat=%~dp0..\third_party\softfloat"
set "build=%softfloat%\build-msvc"
if not exist "%build%\" mkdir "%build%" || exit /b 1
pushd "%build%" || exit /b 1
cl /nologo /c /TC /W0 /O2 /DSOFTFLOAT_FAST_INT64 /DINLINE_LEVEL=0 /I"%softfloat%" /I"%softfloat%\source\include" /I"%softfloat%\source\8086-SSE" "%softfloat%\source\*.c" "%softfloat%\source\8086-SSE\*.c"
if errorlevel 1 goto failed
lib /nologo /out:softfloat.lib *.obj
if errorlevel 1 goto failed
copy /y "%softfloat%\COPYING.txt" "SoftFloat-LICENSE.txt" >nul
if errorlevel 1 goto failed
popd
exit /b 0

:failed
popd
exit /b 1
