@echo off
setlocal
pushd "%~dp0.."
set "BACKEND=r3d"
if /I "%SE_BACKEND%"=="raylib" set "BACKEND=raylib"
set "VARIANT=%BACKEND%"
if /I "%SE_PHYSICS%"=="legacy" set "VARIANT=%BACKEND%-legacy"
call scripts\build.bat
if errorlevel 1 goto failed
build\bin\%VARIANT%\render_gallery.exe %*
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
:failed
popd
exit /b 1
