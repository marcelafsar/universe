@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "OUT=%CD%\build\install"
set "PS=powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts\install.ps1"
echo [1/3] Checking Universe AI prerequisites...
%PS%
if not "%errorlevel%"=="0" goto failed

set "VSROOT="
pushd "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer" || goto failed
for /f "usebackq delims=" %%V in (`vswhere.exe -latest -products * -version "[17.0,)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath`) do set "VSROOT=%%V"
popd
if not defined VSROOT goto failed
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat"
if not "%errorlevel%"=="0" goto failed
set "TOOLS=%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake"
set "CM=%TOOLS%\CMake\bin\cmake.exe"
echo [2/3] Building Universe AI...
"%CM%" -S . -B "%OUT%" -G Ninja "-DCMAKE_MAKE_PROGRAM=%TOOLS%\Ninja\ninja.exe" -DCMAKE_BUILD_TYPE=Release -DUA_USE_KEYAUTH=ON -DUA_USE_DIRECTML=ON -DUA_BUILD_TESTS=OFF
if not "%errorlevel%"=="0" goto failed
"%CM%" --build "%OUT%" --target UniverseAi --parallel 4
if not "%errorlevel%"=="0" goto failed
echo [3/3] Checking runtime files...
%PS% -CheckRuntime
if not "%errorlevel%"=="0" goto failed
if /i "%~1"=="--build-only" goto done
%PS% -OfferDriver
if not "%errorlevel%"=="0" goto failed
start "" /D "%OUT%" "%OUT%\UniverseAi.exe"
if not "%errorlevel%"=="0" goto failed
:done
popd
exit /b 0

:failed
echo Setup stopped. Review the messages above, then run install.bat again.
popd
if /i not "%~1"=="--build-only" pause
exit /b 1
