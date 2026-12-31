@echo off
setlocal
if "%~1"=="" goto plain
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0test_glb_tools.ps1" -Ktx2 "%~f1"
exit /b %errorlevel%
:plain
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0test_glb_tools.ps1"
exit /b %errorlevel%
