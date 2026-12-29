@echo off
setlocal
cd /d "%~dp0"
call build.cmd --tests || exit /b 1
powershell.exe -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File "%~dp0tests\native_worker.ps1" || exit /b 1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0launcher\session.ps1" -Smoke
if errorlevel 1 (
  echo Tests failed. See local\session.log and local\xiv_offline_tests.out.
  exit /b 1
)
echo Sapphire and launcher smoke tests passed.
