@echo off
setlocal
pushd "%~dp0.."
call scripts\build_game.bat examples\retarget_validation.c build\retarget_validation.exe
if errorlevel 1 (popd & exit /b 1)
if /I "%~1"=="--smoke" (build\retarget_validation.exe --smoke) else (build\retarget_validation.exe)
set "RESULT=%errorlevel%"
popd
exit /b %RESULT%
