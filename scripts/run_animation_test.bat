@echo off
setlocal
cd /d "%~dp0.."
set "TEST_EXE=build\bin\r3d\animation_test.exe"
if not exist "%TEST_EXE%" (
    echo Animation test executable not found: %TEST_EXE%
    echo Build first with scripts\build.bat
    pause
    exit /b 1
)
"%TEST_EXE%"
set "RESULT=%errorlevel%"
echo.
if "%RESULT%"=="0" (echo Animation test passed.) else (echo Animation test failed with code %RESULT%.)
pause
exit /b %RESULT%
