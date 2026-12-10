@echo off
rem Configure and build the Relay server.
rem
rem   build.bat            debug build (build\debug)
rem   build.bat release    release build (build\release)
rem   build.bat -c [preset] remove the preset build directory first
rem
rem Run from a "Developer Command Prompt for VS" so the compiler is on PATH.
setlocal
cd /d "%~dp0"

set CLEAN=0
if "%~1"=="-c" (
    set CLEAN=1
    shift
)
set PRESET=%~1
if "%PRESET%"=="" set PRESET=debug

if "%CLEAN%"=="1" if exist "build\%PRESET%" rmdir /s /q "build\%PRESET%"

cmake --preset %PRESET% || exit /b 1
cmake --build --preset %PRESET% --parallel || exit /b 1

echo.
echo Built build\%PRESET%\relay_socket_server.exe
