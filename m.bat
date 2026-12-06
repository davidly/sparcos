@echo off
call "%~dp0tools\build-softfloat.bat" || exit /b 1
cl /DSPARCOS /nologo sparcos.cxx sparc.cxx /I. /EHsc /DDEBUG /O2 /Oi /Fa /Qpar /Zi /link /OPT:REF user32.lib "%~dp0third_party\softfloat\build-msvc\softfloat.lib"
exit /b %errorlevel%
