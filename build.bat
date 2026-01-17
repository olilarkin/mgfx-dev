@echo off
setlocal enabledelayedexpansion

:: MGFX Windows Build Script
:: Usage: build.bat [debug|release|clean]

set "BUILD_TYPE=%~1"
if "%BUILD_TYPE%"=="" set "BUILD_TYPE=release"

:: Find Visual Studio installation using vswhere
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo Error: vswhere not found. Please install Visual Studio 2019 or later.
    exit /b 1
)

:: Get VS installation path
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    set "VS_PATH=%%i"
)

if "%VS_PATH%"=="" (
    echo Error: Visual Studio with C++ tools not found.
    exit /b 1
)

:: Set up Visual Studio environment (x64)
set "VCVARSALL=%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARSALL%" (
    echo Error: vcvars64.bat not found at %VCVARSALL%
    exit /b 1
)

:: Only set up environment if not already done
if "%VSCMD_VER%"=="" (
    echo Setting up Visual Studio environment...
    call "%VCVARSALL%" >nul 2>&1
)

:: FetchContent cache (shared across builds)
set "FETCHCONTENT_CACHE=-DFETCHCONTENT_BASE_DIR=%~dp0..\mgfx-cache\win"

:: Local Skia build (if available, built with skia-builder)
set "SKIA_LOCAL_BUILD=%~dp0..\skia-builder\build"
if exist "%SKIA_LOCAL_BUILD%\include" (
    set "SKIA_LOCAL_DIR=-DSKIA_LOCAL_DIR=%SKIA_LOCAL_BUILD%"
    echo Using local Skia build: %SKIA_LOCAL_BUILD%
) else (
    set "SKIA_LOCAL_DIR="
)

:: Static linking (avoids ImGui DLL boundary issues)
set "STATIC_FLAG=-DMGFX_STATIC=ON"

:: Handle build types
if /i "%BUILD_TYPE%"=="debug" (
    echo Building Debug ^(static^)...
    cmake -B build\debug -G Ninja -DCMAKE_BUILD_TYPE=Debug %STATIC_FLAG% %FETCHCONTENT_CACHE% %SKIA_LOCAL_DIR%
    if errorlevel 1 exit /b 1
    cmake --build build\debug
    if errorlevel 1 exit /b 1
    :: Copy icudtl.dat for ICU support
    if exist "%~dp0..\mgfx-cache\win\skia_prebuilt-src\share\icudtl.dat" (
        copy /y "%~dp0..\mgfx-cache\win\skia_prebuilt-src\share\icudtl.dat" build\debug\ >nul
    )
    exit /b 0
)

if /i "%BUILD_TYPE%"=="release" (
    echo Building Release ^(static^)...
    cmake -B build\release -G Ninja -DCMAKE_BUILD_TYPE=Release %STATIC_FLAG% %FETCHCONTENT_CACHE% %SKIA_LOCAL_DIR%
    if errorlevel 1 exit /b 1
    cmake --build build\release
    if errorlevel 1 exit /b 1
    :: Copy icudtl.dat for ICU support
    if exist "%~dp0..\mgfx-cache\win\skia_prebuilt-src\share\icudtl.dat" (
        copy /y "%~dp0..\mgfx-cache\win\skia_prebuilt-src\share\icudtl.dat" build\release\ >nul
    )
    exit /b 0
)

if /i "%BUILD_TYPE%"=="clean" (
    echo Cleaning build directories...
    if exist build\debug rmdir /s /q build\debug
    if exist build\release rmdir /s /q build\release
    echo Done.
    exit /b 0
)

echo Usage: build.bat [debug^|release^|clean]
echo.
echo Commands:
echo   debug    - Build debug configuration (with debug Skia)
echo   release  - Build release configuration (default)
echo   clean    - Remove build directories
exit /b 1
