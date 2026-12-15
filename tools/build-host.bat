@echo off
setlocal
where py >nul 2>nul
if errorlevel 1 (
    python "%~dp0build-host.py" --windows-launcher sparcos %*
) else (
    py -3 "%~dp0build-host.py" --windows-launcher sparcos %*
)
exit /b %errorlevel%
