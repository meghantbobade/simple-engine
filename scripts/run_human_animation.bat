@echo off
setlocal
cd /d "%~dp0.."
set "SHOWCASE=build\bin\r3d\human_animation.exe"
if not exist "%SHOWCASE%" (
    echo Human animation showcase not found. Building it now...
    call scripts\build.bat
    if errorlevel 1 (
        pause
        exit /b 1
    )
)
"%SHOWCASE%"
if errorlevel 1 (
    echo Showcase exited with an error.
    pause
)
