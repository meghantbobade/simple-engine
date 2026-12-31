@echo off
setlocal
pushd "%~dp0.."
call scripts\build_game.bat "%~dp0bloom_test.c" "%~dp0bloom_test.exe"
if errorlevel 1 goto failed
"%~dp0bloom_test.exe" %*
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
:failed
set "RESULT=1"
popd
exit /b %RESULT%
