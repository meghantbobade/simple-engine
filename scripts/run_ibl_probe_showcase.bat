@echo off
setlocal
pushd "%~dp0.."
if not exist build\bin\r3d\ibl_probe_showcase.exe call scripts\build.bat
if errorlevel 1 goto failed
build\bin\r3d\ibl_probe_showcase.exe %*
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
:failed
set "RESULT=%ERRORLEVEL%"
popd
exit /b 1
