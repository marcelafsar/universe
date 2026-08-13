@echo off
setlocal

rem Build Universe AI (x64, Release) with the VS2026 toolchain + Ninja.
rem Usage: scripts\build.bat [debug|release] [clean]

set "VCDIR=C:\Program Files\Microsoft Visual Studio\18\Community"
set "VCVARS=%VCDIR%\VC\Auxiliary\Build\vcvars64.bat"
set "CMAKE=%VCDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

if not exist "%VCVARS%" (
    echo [ERROR] vcvars64.bat not found at "%VCVARS%"
    echo         Edit VCDIR at the top of scripts\build.bat to match your VS install.
    exit /b 1
)

set "BUILD_TYPE=Release"
set "CLEAN="
for %%a in (%*) do (
    if /I "%%a"=="debug"   set "BUILD_TYPE=Debug"
    if /I "%%a"=="release" set "BUILD_TYPE=Release"
    if /I "%%a"=="clean"   set "CLEAN=1"
)

set "BUILD_DIR=%~dp0..\build"

if defined CLEAN (
    echo == Cleaning %BUILD_DIR% ==
    if exist "%BUILD_DIR%" rmdir /s /q "%BUILD_DIR%"
)

echo == Configuring (%BUILD_TYPE%) ==
call "%VCVARS%" >nul 2>&1
if errorlevel 1 (
    echo [ERROR] vcvars64 failed to initialize.
    exit /b 1
)

"%CMAKE%" -G Ninja -DCMAKE_BUILD_TYPE=%BUILD_TYPE% -B "%BUILD_DIR%" -S "%~dp0.."
if errorlevel 1 exit /b 1

echo == Building ==
"%CMAKE%" --build "%BUILD_DIR%"
if errorlevel 1 exit /b 1

echo.
echo Build OK: %BUILD_DIR%\UniverseAi.exe
echo Runtime files (dlls + models) are copied next to the exe automatically.
endlocal
