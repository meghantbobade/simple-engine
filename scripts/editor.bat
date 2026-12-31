@echo off
setlocal
pushd "%~dp0.."
if "%~1"=="" (
  echo Usage: scripts\editor.bat path\to\game.c
  popd
  exit /b 2
)
if not exist "build\bin\r3d\se_editor.exe" call scripts\build.bat
if errorlevel 1 goto failed
start "SE Build Runner" "build\bin\r3d\se_editor.exe" --source "%~f1"
popd
exit /b 0
:failed
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
