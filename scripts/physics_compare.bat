@echo off
setlocal
set "SE_PHYSICS=box3d"
pushd "%~dp0.."
call scripts\build.bat --raylib
if errorlevel 1 goto failed
call scripts\build.bat --raylib --legacy
if errorlevel 1 goto failed
echo.
echo Box3D
build\bin\raylib\physics_benchmark.exe %*
if errorlevel 1 goto failed
echo Legacy
build\bin\raylib-legacy\physics_benchmark.exe %*
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
:failed
popd
exit /b 1
