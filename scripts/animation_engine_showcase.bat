@echo off
setlocal
pushd "%~dp0.."
if not exist "build\bin\r3d\animation_engine_showcase.exe" (
    call scripts\build.bat
    if errorlevel 1 goto failed
)
build\bin\r3d\animation_engine_showcase.exe
set "RESULT=%ERRORLEVEL%"
goto done
:failed
set "RESULT=1"
:done
popd
if not "%RESULT%"=="0" pause
exit /b %RESULT%
