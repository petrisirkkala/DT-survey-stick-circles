@echo off
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" exit /b 0

set "SURVEY_VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%SURVEY_VSWHERE%" (
    echo Visual Studio Installer could not be found. Install the Visual Studio 2022 x64 C++ build tools. >&2
    exit /b 1
)

set "SURVEY_VCVARS="
for /f "usebackq delims=" %%I in (`call "%SURVEY_VSWHERE%" -latest -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find VC\Auxiliary\Build\vcvars64.bat`) do set "SURVEY_VCVARS=%%I"
if not defined SURVEY_VCVARS (
    echo Visual Studio 2022 x64 C++ build tools could not be found. >&2
    exit /b 1
)

call "%SURVEY_VCVARS%" >nul
exit /b %errorlevel%
