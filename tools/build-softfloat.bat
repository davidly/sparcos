@echo off
call "%~dp0build-host.bat" softfloat
exit /b %errorlevel%
