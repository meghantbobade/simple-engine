@echo off
setlocal
pushd "%~dp0.."
set "BACKEND=r3d"
if /I "%SE_BACKEND%"=="raylib" set "BACKEND=raylib"
set "VARIANT=%BACKEND%"
if /I "%SE_PHYSICS%"=="legacy" set "VARIANT=%BACKEND%-legacy"
call scripts\build.bat
if errorlevel 1 goto failed
build\bin\%VARIANT%\se3_test.exe
if errorlevel 1 goto failed
build\bin\%VARIANT%\asset_test.exe
if errorlevel 1 goto failed
build\bin\%VARIANT%\physics_integration.exe
if errorlevel 1 goto failed
build\bin\%VARIANT%\physics_quality.exe
if errorlevel 1 goto failed
build\bin\%VARIANT%\inspect_test.exe
if errorlevel 1 goto failed
build\bin\%VARIANT%\human_skeleton_test.exe
if errorlevel 1 goto failed
if /I "%BACKEND%"=="r3d" build\bin\%VARIANT%\retarget_test.exe
if errorlevel 1 goto failed
if /I "%BACKEND%"=="r3d" build\bin\%VARIANT%\animation_engine_showcase.exe --test
if errorlevel 1 goto failed
if /I "%BACKEND%"=="r3d" build\bin\%VARIANT%\se_editor.exe --test
if errorlevel 1 goto failed
set "RESULT=%ERRORLEVEL%"
goto done
:failed
set "RESULT=1"
:done
popd
if /I not "%~1"=="--no-pause" pause
exit /b %RESULT%
