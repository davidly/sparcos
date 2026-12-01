@echo off
setlocal
for %%a in (sieve e mm ttt) do (
    echo %%a
    for %%o in (0 1 2 3 fast) do (
        call "%~dp0m.bat" %%a %%o || exit /b 1
    )
)
for %%a in (primes unformatted arrays complexmath recursion int64bits characters) do (
    echo %%a
    for %%o in (0 1 2 3 fast) do (
        call "%~dp0mf90.bat" %%a %%o || exit /b 1
    )
)
exit /b 0
