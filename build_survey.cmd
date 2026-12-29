call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
@echo off
setlocal
cd /d "%~dp0"
if not exist build\imgui mkdir build\imgui
if not exist stick_circles mkdir stick_circles
set CFG=/Ithird_party\imgui-1.92.9-docking /Isdk /DIMGUI_USER_CONFIG="\"imconfig_game.h\""
if not exist build\imgui\imgui.obj cl /nologo /O2 /MT /EHa /std:c++20 /utf-8 /DNDEBUG %CFG% /c /Fobuild\imgui\ third_party\imgui-1.92.9-docking\*.cpp
copy /y loader-license.txt stick_circles\ >nul
cl /nologo /std:c++20 /EHa /O2 /W4 /MT /utf-8 /DNDEBUG %CFG% /LD src\survey.cpp build\imgui\*.obj /Fo:build\survey.obj /Fe:stick_circles\stick_circles.dll /link /IMPLIB:build\circles.lib user32.lib
if errorlevel 1 exit /b 1
copy /y "LICENSE" "stick_circles\LICENSE" >nul || exit /b 1
copy /y "sdk\LICENSE" "stick_circles\SURVEY-SDK-LICENSE.txt" >nul || exit /b 1
copy /y "third_party\imgui-1.92.9-docking\LICENSE.txt" "stick_circles\IMGUI-LICENSE.txt" >nul || exit /b 1

