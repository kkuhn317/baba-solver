@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if not "%~1"=="" if /i not "%~1"=="test" (
    echo Usage: build [test]
    exit /b 2
)

rem Find the Visual Studio C++ tools even from a regular command prompt.
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" goto configure
set "finder=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%finder%" goto missing
for /f "usebackq tokens=*" %%i in (`"%finder%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vsRoot=%%i"
if not defined vsRoot goto missing
call "%vsRoot%\Common7\Tools\VsDevCmd.bat" -arch=x64 -no_logo || exit /b 1

:configure
cmake -S . -B build\msvc -G Ninja -DCMAKE_CXX_COMPILER=cl -DCMAKE_BUILD_TYPE=Release || exit /b 1
cmake --build build\msvc --target main --parallel 6 || exit /b 1
copy /y "build\msvc\main.exe" "main.exe" >nul || exit /b 1
copy /y "build\msvc\campaign_runner.exe" "campaign_runner.exe" >nul || exit /b 1
echo Built main.exe
if /i not "%~1"=="test" exit /b 0
cmake --build build\msvc --target solver_tests playback_tests --parallel 6 || exit /b 1
pushd build\msvc || exit /b 1
ctest --output-on-failure
set "result=%errorlevel%"
popd
exit /b %result%

:missing
echo Install Visual Studio with Desktop development with C++ and C++ CMake tools for Windows.
exit /b 1
