@echo off
setlocal
rem Test definitions, scheduling, and comparison live in Python.
where py >nul 2>nul
if errorlevel 1 (
    python "%~dp0..\runall.py" --suite c --suite assembly %*
) else (
    py -3 "%~dp0..\runall.py" --suite c --suite assembly %*
)
exit /b %errorlevel%
