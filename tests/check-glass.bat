@echo off
setlocal
call "%~dp0..\build\vs2022.bat"
if errorlevel 1 exit /b 1
cd /d "%~dp0.."
cl /nologo /std:c++17 /EHsc /utf-8 /O2 /MT /Gy /DUNICODE /D_UNICODE /Ithird_party\libcef /Ithird_party\libcef\include /Fo:build\check-glass.obj /Fe:build\check-glass.exe tests\check-glass.cpp build\obj\osr_overlay.obj build\obj\config.obj build\obj\string_util.obj build\obj\log.obj /link /OPT:REF advapi32.lib user32.lib gdi32.lib comctl32.lib dwmapi.lib imm32.lib d3d11.lib dxgi.lib dcomp.lib shell32.lib
if errorlevel 1 exit /b 1
build\check-glass.exe %*
exit /b %errorlevel%
