@echo off
setlocal
pushd "%~dp0.."
if not exist build\lib\r3d\libse3.a call scripts\build.bat --lib-only
if errorlevel 1 goto failed
if not exist build\bin\r3d mkdir build\bin\r3d
set "CC=..\.deps\gcc\mingw64\bin\gcc.exe"
set "RAY=..\.deps\raylib\raylib-5.5_win64_mingw-w64"
"%CC%" -std=c11 -Wall -Wextra -O2 -Iinclude -Ivendor/r3d-0.10.0/include -Ivendor/box3d-0.1.0/include -DSE_PHYSICS_BOX3D -I"%RAY%\include" -c src/agent.c -o build/obj/r3d/agent.o
if errorlevel 1 goto failed
..\.deps\gcc\mingw64\bin\ar.exe rcs build/lib/r3d/libse3.a build/obj/r3d/agent.o
if errorlevel 1 goto failed
"%CC%" -specs=scripts/windows.specs -std=c11 -Wall -Wextra -O2 -Iinclude -Ivendor/r3d-0.10.0/include -I"%RAY%\include" examples/render_explorer.c -Lbuild/lib/r3d -lse3 -Lbuild/box3d-native/src -lbox3d -Lbuild/r3d/lib -lr3d -lassimp -lzlibstatic -lstdc++ -L"%RAY%\lib" -lraylib -lopengl32 -lgdi32 -lwinmm -static -o build/bin/r3d/render_explorer.exe
if errorlevel 1 goto failed
build\bin\r3d\render_explorer.exe %*
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
:failed
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
