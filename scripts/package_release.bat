@echo off
setlocal

rem Build UniverseAi (x64, Release), verify it, and stage a clean
rem distributable package in dist\UniverseAi\ (+ dist\UniverseAi.zip).
rem Usage: scripts\package_release.bat [clean]
rem
rem The development build\ tree is never distributed; only audited
rem runtime files are copied into dist\.

set "VCDIR=C:\Program Files\Microsoft Visual Studio\18\Community"
set "VCVARS=%VCDIR%\VC\Auxiliary\Build\vcvars64.bat"
set "CMAKE=%VCDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
set "ROOT=%~dp0.."
set "BUILD_DIR=%ROOT%\build"
set "DIST_DIR=%ROOT%\dist\UniverseAi"

if not exist "%VCVARS%" (
    echo [ERROR] vcvars64.bat not found at "%VCVARS%"
    exit /b 1
)
call "%VCVARS%" >nul 2>&1
if errorlevel 1 (
    echo [ERROR] vcvars64 failed to initialize.
    exit /b 1
)

if /I "%~1"=="clean" (
    echo == Cleaning %BUILD_DIR% and %ROOT%\dist ==
    if exist "%BUILD_DIR%" rmdir /s /q "%BUILD_DIR%"
    if exist "%ROOT%\dist" rmdir /s /q "%ROOT%\dist"
)

echo == Configuring (Release) ==
"%CMAKE%" -G Ninja -DCMAKE_BUILD_TYPE=Release -B "%BUILD_DIR%" -S "%ROOT%"
if errorlevel 1 exit /b 1

echo == Building (app + tests) ==
"%CMAKE%" --build "%BUILD_DIR%" --target UniverseAi aim_controller_smoke low_fov_smoke crosshair_smoke dist_check
if errorlevel 1 exit /b 1

echo == Running smoke tests ==
"%BUILD_DIR%\aim_controller_smoke.exe"
if errorlevel 1 (
    echo [ERROR] aim_controller_smoke failed.
    exit /b 1
)
"%BUILD_DIR%\low_fov_smoke.exe"
if errorlevel 1 (
    echo [ERROR] low_fov_smoke failed.
    exit /b 1
)
"%BUILD_DIR%\crosshair_smoke.exe"
if errorlevel 1 (
    echo [ERROR] crosshair_smoke failed.
    exit /b 1
)

echo == Staging release package ==
"%CMAKE%" --build "%BUILD_DIR%" --target package_universe_zip
if errorlevel 1 exit /b 1

echo == Verifying staged inference (DirectML backend, dist files only) ==
pushd "%DIST_DIR%"
"%BUILD_DIR%\dist_check.exe"
set "DIST_CHECK_CODE=%ERRORLEVEL%"
popd
if not "%DIST_CHECK_CODE%"=="0" (
    echo [ERROR] dist_check failed with code %DIST_CHECK_CODE%.
    exit /b 1
)

echo.
echo Release package ready:
echo   %DIST_DIR%
echo   %ROOT%\dist\UniverseAi.zip
echo Contents:
dir /b "%DIST_DIR%"
dir /b "%DIST_DIR%\interception"
endlocal
