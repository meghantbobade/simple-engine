@echo off
setlocal
if "%~2"=="" goto usage
set "SOURCE=%~f1"
set "OUTPUT=%~f2"
pushd "%~dp0.."
set "BACKEND=r3d"
if /I "%SE_BACKEND%"=="raylib" set "BACKEND=raylib"
set "VARIANT=%BACKEND%"
if /I "%SE_PHYSICS%"=="legacy" set "VARIANT=%BACKEND%-legacy"
call scripts\build.bat --lib-only
if errorlevel 1 goto failed
set "CC=.deps\gcc\mingw64\bin\gcc.exe"
set "RAY=.deps\raylib\raylib-5.5_win64_mingw-w64"
set "EXTRA="
if "%BACKEND%"=="r3d" set "EXTRA=-Lbuild/r3d/lib -lr3d -lassimp -lzlibstatic -lstdc++"
set "BOX=-Lbuild/box3d-native/src -lbox3d"
if /I "%SE_PHYSICS%"=="legacy" set "BOX="
"%CC%" -specs=scripts/windows.specs -std=c11 -Wall -Wextra -O2 -Iinclude -I"%RAY%\include" "%SOURCE%" -Lbuild/lib/%VARIANT% -lse3 %BOX% %EXTRA% -L"%RAY%\lib" -lraylib -lopengl32 -lgdi32 -lwinmm -static -o "%OUTPUT%"
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
:failed
popd
exit /b 1
:usage
echo Usage: build_game.bat source.c output.exe
exit /b 1
