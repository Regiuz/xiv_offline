@echo off
setlocal
cd /d "%~dp0"
python -B tools\release.py %*
exit /b %errorlevel%
