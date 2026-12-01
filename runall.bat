@echo off
setlocal
rem Run both suites even if one reports a failure or baseline difference.
set "status=0"
for %%s in (c_tests f_tests) do (
    echo Running %%s
    pushd "%~dp0%%s"
    if errorlevel 1 (
        set "status=1"
    ) else (
        call ".\runall.bat" %*
        if errorlevel 1 set "status=1"
        popd
    )
)
exit /b %status%
