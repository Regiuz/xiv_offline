@echo off
setlocal
cd /d "%~dp0"
echo Restore the last release and its saved game? The current state will also be backed up.
choice /M "Proceed" || exit /b 1
if errorlevel 2 exit /b 0
if not exist updates mkdir updates
copy /y "launcher\XIV_worker.exe" "updates\XIV_worker.exe" >nul || exit /b 1
"updates\XIV_worker.exe" restore
if errorlevel 1 pause
