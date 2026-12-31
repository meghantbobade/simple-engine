@echo off
setlocal
pushd "%~dp0.."
call scripts\build_game.bat examples\ww2_frontline.c build\ww2_frontline.exe
if errorlevel 1 goto failed
build\ww2_frontline.exe %*
set "RESULT=%ERRORLEVEL%"
goto done
:failed
set "RESULT=1"
:done
popd
if not "%RESULT%"=="0" pause
exit /b %RESULT%
