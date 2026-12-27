@echo off
setlocal
cd /d "%~dp0"
echo Restore the last release and its saved game? The current state will also be backed up.
choice /M "Proceed" || exit /b 1
if errorlevel 2 exit /b 0
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File launcher\maintenance.ps1 -Root "%CD%" -Restore
if errorlevel 1 pause
