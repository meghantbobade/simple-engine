@echo off
setlocal
set "BACKEND=r3d"
if /I "%SE_BACKEND%"=="raylib" set "BACKEND=raylib"
set "LIBONLY="
set "PHYSICS=box3d"
if /I "%SE_PHYSICS%"=="legacy" set "PHYSICS=legacy"
:args
if "%~1"=="" goto run
if /I "%~1"=="--raylib" set "BACKEND=raylib"
if /I "%~1"=="--lib-only" set "LIBONLY=-LibOnly"
if /I "%~1"=="--legacy" set "PHYSICS=legacy"
shift /1
goto args
:run
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" -Backend %BACKEND% -Physics %PHYSICS% %LIBONLY%
exit /b %errorlevel%
