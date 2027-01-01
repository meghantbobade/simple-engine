@echo off
setlocal
pushd "%~dp0.."
call scripts\build_game.bat lighting_showcase\lighting_showcase.c build\bin\lighting_showcase.exe
if errorlevel 1 goto done
build\bin\lighting_showcase.exe
:done
popd
exit /b %ERRORLEVEL%
