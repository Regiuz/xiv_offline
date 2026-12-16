@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER (
  for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VSCMD_VER (
  echo Open an x64 Visual Studio developer prompt before building.
  exit /b 1
)
if exist "%LOCALAPPDATA%\Programs\CLion 2\bin\ninja\win\x64\ninja.exe" set "PATH=%LOCALAPPDATA%\Programs\CLion 2\plugins\cmake\bin\cmake\win\x64\bin;%LOCALAPPDATA%\Programs\CLion 2\bin\ninja\win\x64;%PATH%"
if not exist runtime\mariadb\lib\libmariadb.lib (
  echo Extract the MariaDB x64 portable distribution into runtime\mariadb first.
  exit /b 1
)
set "JOBS=6"
cmake -S . -B build/ui -G Ninja -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release || exit /b 1
cmake --build build/ui -j %JOBS% || exit /b 1
cmake -S server/Sapphire -B build/server -G Ninja -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release -DSAPPHIRE_BUILD_TOOLKIT=OFF "-DMYSQL_HOME=%CD%\runtime\mariadb" || exit /b 1
cmake --build build/server -j %JOBS% --target copy_runtime_files server api lobby dbm script_action script_common script_instances script_opening script_quest script_statuseffect script_territory || exit /b 1
echo Built XIV_OFFLINE.exe and the Sapphire runtime.
