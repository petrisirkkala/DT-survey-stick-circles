@echo off
setlocal
cd /d "%~dp0"
call build_survey.cmd
if errorlevel 1 exit /b 1
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /std:c++20 /EHa /O2 /W4 /MT /utf-8 /Ithird_party\imgui-1.92.9-docking /Isdk /DIMGUI_USER_CONFIG="\"imconfig_game.h\"" tests\native_lines.cpp build\imgui\*.obj /Fo:build\native_lines.obj /Fe:build\native_lines.exe /link user32.lib
if errorlevel 1 exit /b 1
build\native_lines.exe
