@echo off
set "NCM_VSROOT="
for /f "delims=" %%V in ('call "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "NCM_VSROOT=%%V"
if not defined NCM_VSROOT (
  echo Visual Studio 2022 with MSVC x64 tools not found. 1>&2
  exit /b 1
)
if /i "%~1"=="-Path" goto printPath
call "%NCM_VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
exit /b %errorlevel%

:printPath
echo %NCM_VSROOT%
exit /b 0
