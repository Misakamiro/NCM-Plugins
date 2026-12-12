@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
set "ROOT=%~dp0.."
cd /d "%ROOT%"
if not exist "third_party\detours\lib.X64\detours.lib" (
  set "DETOURS_TARGET_PROCESSOR=X64"
  pushd "third_party\detours\src" || exit /b 1
  nmake /nologo
  if errorlevel 1 exit /b 1
  popd
)
if not exist "build\obj" mkdir "build\obj"
if not exist "dist" mkdir "dist"
pwsh -NoProfile -File build\pack-web.ps1
if errorlevel 1 exit /b 1
rc /nologo /fo build\obj\web.res build\web.rc
if errorlevel 1 exit /b 1
cl /nologo /c /std:c++17 /utf-8 /EHsc /MT /O2 /W3 /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DUNICODE /D_UNICODE /I"third_party\libcef" /I"third_party\libcef\include" /I"third_party\detours\src" /I"src" /Fo"build\obj\\" src\*.cpp
if errorlevel 1 exit /b 1
link /nologo /DLL /MACHINE:X64 /OUT:"dist\WINMM.dll" /DEF:"src\winmm.def" /OPT:REF /OPT:ICF build\obj\*.obj build\obj\web.res "build\winmm_orig.lib" "third_party\detours\lib.X64\detours.lib" user32.lib advapi32.lib shell32.lib dbghelp.lib version.lib ole32.lib ws2_32.lib dwmapi.lib psapi.lib gdi32.lib msimg32.lib dcomp.lib d3d11.lib dxgi.lib comctl32.lib imm32.lib
if errorlevel 1 exit /b 1
echo BUILD_OK
