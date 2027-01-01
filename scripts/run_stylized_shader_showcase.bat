@echo off
setlocal
pushd "%~dp0.."
call scripts\build_game.bat examples\stylized_shader_showcase.c build\bin\stylized_shader_showcase.exe
if errorlevel 1 goto done
build\bin\stylized_shader_showcase.exe
:done
popd
exit /b %ERRORLEVEL%
