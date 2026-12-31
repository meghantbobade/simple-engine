@echo off
setlocal
if "%~2"=="" goto usage
set "SOURCE=%~f1"
set "OUTPUT=%~f2"
set "SIZE=%~3"
if "%SIZE%"=="" set "SIZE=2048"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0prepare_model.ps1" -Source "%SOURCE%" -Output "%OUTPUT%" -MaxTexture %SIZE%
exit /b %errorlevel%
:usage
echo Usage: prepare_model.bat input.glb output.glb [max-texture-size]
exit /b 1
