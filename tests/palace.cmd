@echo off
setlocal
cd /d "%~dp0.."
rem Uses an existing out-of-tree Release build. No client, database or install.
set "stage=build\palace-stage"
if not "%~1"=="" set "stage=%~1"
set "nav=%stage%\bin\navi\f1c1\f1c1.nav"
if not "%~2"=="" set "nav=%~2"
set "detour=%stage%\deps\recastnavigation\Detour\Detour.lib"
if not exist "%detour%" (
  echo Missing staged Detour library at "%detour%".
  exit /b 1
)
if not defined VSCMD_VER (
  for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VSCMD_VER exit /b 1
set "rc=server\Sapphire\deps\recastnavigation"
cl /nologo /EHsc /std:c++17 /Fo"%stage%\floor.obj" /Fe"%stage%\floor.exe" tools\palace_test.cpp || exit /b 1
"%stage%\floor.exe" || exit /b 1
cl /nologo /EHsc /std:c++17 /MD /DDT_POLYREF64 /Iserver\Sapphire\deps ^
  /I%rc%\Detour\Include /I%rc%\DetourTileCache\Include /I%rc%\DetourCrowd\Include ^
  /Fo"%stage%\\" /Fe"%stage%\floor_nav.exe" tools\palace_nav.cpp ^
  server\Sapphire\src\common\Navi\NavMeshCacheIO.cpp "%detour%" || exit /b 1
python -B tools\check_palace_routes.py "%stage%\floor_nav.exe" "%nav%"
exit /b %errorlevel%
