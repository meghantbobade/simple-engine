@echo off
setlocal
pushd "%~dp0.."
set "SE_PHYSICS=box3d"
set "BACKEND=r3d"
if /I "%SE_BACKEND%"=="raylib" set "BACKEND=raylib"
call scripts\build.bat
if errorlevel 1 goto failed
build\bin\%BACKEND%\physics_showcase.exe
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
:failed
popd
exit /b 1
