@echo off
rem Builds Nightsweep. The finished program is build\Nightsweep.exe
setlocal
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VS=%%i
if not defined VS (echo Install Visual Studio with "Desktop development with C++" first. & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set "PATH=%PATH%;%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
if not defined OUT set OUT=build
cmake -S "%~dp0." -B "%~dp0%OUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release %* >nul || exit /b 1
cmake --build "%~dp0%OUT%"
