@echo off
setlocal
set "opt=%~1"
if not defined opt set "opt=2"
for %%a in (sieve e mm ttt) do (
    echo %%a
    call "%~dp0m.bat" %%a "%opt%" || exit /b 1
)
echo primes
call "%~dp0mf90.bat" primes "%opt%" || exit /b 1
exit /b 0
