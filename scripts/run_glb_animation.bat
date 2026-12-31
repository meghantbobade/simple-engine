@echo off
setlocal
if "%~1"=="" (
    echo Usage: scripts\run_glb_animation.bat path\to\animated.glb [clip-index]
    pause
    exit /b 2
)
cd /d "%~dp0.."
set "RUNNER=build\bin\r3d\run_glb_animation.exe"
if not exist "%RUNNER%" (
    echo Runner executable is missing. Build with scripts\build.bat first.
    pause
    exit /b 1
)
set "NONNUM="
if not "%~2"=="" for /f "delims=0123456789" %%A in ("%~2") do set "NONNUM=%%A"
if defined NONNUM (
    "%RUNNER%" "%~f1" "%~f2" %3
) else (
    "%RUNNER%" "%~f1" %2
)
if errorlevel 1 pause
