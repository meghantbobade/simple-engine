@echo off
setlocal
set "MODEL=%~1"
if not defined MODEL set "MODEL=%~dp0..\assets\sample.glb"
set "BACKEND=r3d"
if /I "%SE_BACKEND%"=="raylib" set "BACKEND=raylib"
set "VARIANT=%BACKEND%"
if /I "%SE_PHYSICS%"=="legacy" set "VARIANT=%BACKEND%-legacy"
set "CAPTURE="
if /I "%~2"=="--capture" set "CAPTURE=-Capture"
pushd "%~dp0.."
if not exist "build\bin\%VARIANT%\model_viewer.exe" (
    call scripts\build.bat
    if errorlevel 1 goto failed
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "scripts\run_viewer.ps1" -Model "%MODEL%" -Backend "%VARIANT%" %CAPTURE%
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
:failed
popd
exit /b 1
