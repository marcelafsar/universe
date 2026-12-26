@echo off
setlocal

rem Build Universe AI (x64, Release) WITH KeyAuth licensing.
rem Usage: scripts\build-keyauth.bat [debug|release] [clean]
rem
rem Configures with -DUA_USE_KEYAUTH=ON so the app links the official
rem KeyAuth SDK and gates startup behind a license key. Requires the
rem KeyAuth SDK in third_party\keyauth.

set "VCDIR=C:\Program Files\Microsoft Visual Studio\18\Community"
set "VCVARS=%VCDIR%\VC\Auxiliary\Build\vcvars64.bat"
set "CMAKE=%VCDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

if not exist "%VCVARS%" (
    echo [ERROR] vcvars64.bat not found at "%VCVARS%"
    echo         Edit VCDIR at the top of scripts\build-keyauth.bat to match your VS install.
    exit /b 1
)

set "BUILD_TYPE=Release"
set "CLEAN="
for %%a in (%*) do (
    if /I "%%a"=="debug"   set "BUILD_TYPE=Debug"
    if /I "%%a"=="release" set "BUILD_TYPE=Release"
    if /I "%%a"=="clean"   set "CLEAN=1"
)

set "BUILD_DIR=%~dp0..\build-keyauth"

if defined CLEAN (
    echo == Cleaning %BUILD_DIR% ==
    if exist "%BUILD_DIR%" rmdir /s /q "%BUILD_DIR%"
)

echo == Configuring (%BUILD_TYPE%, KeyAuth ON) ==
rem NOTE: `if errorlevel 1` tests "errorlevel >= 1" and therefore misses
rem NEGATIVE exit codes. A link failure (LNK1104, e.g. when the previous exe
rem is still running) exits -1, which slipped through and printed "Build OK"
rem over a stale binary. Every step below compares against 0 explicitly.
call "%VCVARS%" >nul 2>&1
set "UA_ERR=%ERRORLEVEL%"
if not "%UA_ERR%"=="0" (
    echo.
    echo [BUILD FAILED] vcvars64 failed to initialize ^(exit code %UA_ERR%^).
    exit /b 1
)

"%CMAKE%" -G Ninja -DCMAKE_BUILD_TYPE=%BUILD_TYPE% -DUA_USE_KEYAUTH=ON -B "%BUILD_DIR%" -S "%~dp0.."
set "UA_ERR=%ERRORLEVEL%"
if not "%UA_ERR%"=="0" (
    echo.
    echo [BUILD FAILED] CMake configure exited with code %UA_ERR%. See output above.
    exit /b 1
)

echo == Building ==
"%CMAKE%" --build "%BUILD_DIR%"
set "UA_ERR=%ERRORLEVEL%"
if not "%UA_ERR%"=="0" (
    echo.
    echo [BUILD FAILED] cmake --build exited with code %UA_ERR%. See the compiler
    echo                and linker output above. No new binary was produced,
    echo                so any existing UniverseAi.exe is STALE - do not run
    echo                or test it.
    exit /b 1
)

if not exist "%BUILD_DIR%\UniverseAi.exe" (
    echo.
    echo [BUILD FAILED] Build reported success but UniverseAi.exe is missing.
    exit /b 1
)

echo.
echo Build OK (KeyAuth): %BUILD_DIR%\UniverseAi.exe
echo Runtime files (dlls + models) are copied next to the exe automatically.
endlocal
