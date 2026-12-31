@echo off
setlocal
pushd "%~dp0.."
call scripts\build_game.bat examples\ironcore_fps.c build\ironcore_fps.exe
if errorlevel 1 goto failed
build\ironcore_fps.exe %*
set "RESULT=%ERRORLEVEL%"
goto done
:failed
set "RESULT=1"
:done
popd
if not "%RESULT%"=="0" pause
exit /b %RESULT%
