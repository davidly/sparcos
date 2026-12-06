@echo off
call "%~dp0tools\build-softfloat.bat" || exit /b 1
cl /DSPARCOS /W4 /wd4996 /wd4127 /wd4324 /nologo sparcos.cxx sparc.cxx /I. /EHsc /DNDEBUG /GS- /GL /Ot /Ox /Ob3 /Oi /Qpar /Zi /Fa /FAs /link /OPT:REF user32.lib "%~dp0third_party\softfloat\build-msvc\softfloat.lib"
exit /b %errorlevel%
