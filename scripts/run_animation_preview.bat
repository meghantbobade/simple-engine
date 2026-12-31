@echo off
setlocal
cd /d "%~dp0.."
set "PREVIEW=build\bin\r3d\animation_preview.exe"
if not exist "%PREVIEW%" (
    call scripts\build.bat
    if errorlevel 1 (
        pause
        exit /b 1
    )
)
"%PREVIEW%"
if errorlevel 1 pause
