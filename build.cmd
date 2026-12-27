@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER (
  for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat"
)
rem Ninja inherits its standard header search paths from this shell on every build.
if not defined VSCMD_VER goto install_sdk
where cl.exe >nul 2>&1 || goto install_sdk
cl.exe /nologo /Zs /TP cmake\CheckToolchain.cpp || goto toolchain_error
if /i "%~1"=="--check-toolchain" (
  echo MSVC x64 and Windows SDK headers are available.
  echo Windows SDK "%WindowsSdkDir%" version "%WindowsSDKVersion%"
  exit /b 0
)
rem A partial CLion install may still contain Ninja but no longer include CMake.
for %%D in ("CLion 2" "CLion") do (
  if exist "%LOCALAPPDATA%\Programs\%%~D\plugins\cmake\bin\cmake\win\x64\bin\cmake.exe" if exist "%LOCALAPPDATA%\Programs\%%~D\bin\ninja\win\x64\ninja.exe" (
    set "PATH=%LOCALAPPDATA%\Programs\%%~D\plugins\cmake\bin\cmake\win\x64\bin;%LOCALAPPDATA%\Programs\%%~D\bin\ninja\win\x64;%PATH%"
    goto tools_ready
  )
)
:tools_ready
rem Initialize missing dependencies on a plain clone without changing existing checkouts.
for %%D in (deps/RmlUi deps/freetype server/Sapphire) do (
  if not exist "%%D/CMakeLists.txt" (
    git submodule update --init --recursive -- "%%D" || exit /b 1
  )
)
cmake -P cmake/InstallMariaDB.cmake || exit /b 1
set "JOBS=6"
set "UI=build/ui"
set "SERVER=build/server"
set "OUT=%CD%"
set "INTREE=ON"
set "TESTS="
if /i "%~1"=="--tests" set "TESTS=xiv_offline_tests"
set "MODE=%~1"
if /i "%MODE%"=="--release-ui" set "MODE=--release"
if /i "%MODE%"=="--release" (
  set "UI=build/release-ui"
  set "SERVER=build/release-server"
  set "OUT=%CD%\build\release-ui"
  set "INTREE=OFF"
  set "TESTS=xiv_offline_tests"
)
rem Keep local builds aligned with the server selected by launcher/session.ps1.
if exist "local\use-release-server" if not exist "local\use-release-server\" (
  set "SERVER=build/release-server"
  set "INTREE=OFF"
)
cmake -S . -B %UI% -G Ninja -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release "-DXIV_LAUNCHER_OUTPUT=%OUT%" || exit /b 1
cmake --build %UI% -j %JOBS% || exit /b 1
if /i "%~1"=="--release-ui" exit /b 0
cmake -S server/Sapphire -B %SERVER% -G Ninja -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release -DSAPPHIRE_BUILD_IN_TREE=%INTREE% -DSAPPHIRE_BUILD_TOOLKIT=OFF "-DMYSQL_HOME=%CD%\runtime\mariadb" || exit /b 1
cmake --build %SERVER% -j %JOBS% --target copy_runtime_files server api lobby dbm nav_export script_action script_common script_instances script_mechanics script_opening script_quest script_statuseffect script_territory %TESTS% || exit /b 1
echo Built XIV_OFFLINE.exe and the Sapphire runtime.
exit /b 0

:toolchain_error
echo Could not compile the MSVC x64 and Windows SDK header check.
echo Windows SDK "%WindowsSdkDir%" version "%WindowsSDKVersion%"
echo Universal CRT "%UniversalCRTSdkDir%" version "%UCRTVersion%"
set "UCRT_HEADERS=%UniversalCRTSdkDir%Include\%UCRTVersion%\ucrt"
if not defined UniversalCRTSdkDir goto install_sdk
if not defined UCRTVersion goto install_sdk
if not exist "%UCRT_HEADERS%\math.h" goto missing_ucrt
if not exist "%UCRT_HEADERS%\stdlib.h" goto missing_ucrt
echo Found math.h and stdlib.h in "%UCRT_HEADERS%".
echo If either header failed to open, check the INCLUDE environment and any /X compiler flag.
echo Retry build.cmd in a fresh x64 Native Tools Command Prompt.
exit /b 1

:missing_ucrt
echo Missing math.h or stdlib.h under "%UCRT_HEADERS%".
:install_sdk
echo In Visual Studio Installer, choose Modify and select Desktop development with C++.
echo Include MSVC x64/x86 build tools and a Windows 10 or 11 SDK.
echo If math.h or stdlib.h is missing, install or repair the SDK for the Universal CRT headers.
echo Open a new x64 Native Tools Command Prompt and run build.cmd --check-toolchain.
exit /b 1
