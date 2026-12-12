@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0.."
cl /nologo /std:c++17 /EHsc /utf-8 /O2 /Gy /DUNICODE /D_UNICODE /Ithird_party\libcef /Ithird_party\libcef\include /Fo:build\check-scheduler.obj /Fe:build\check-scheduler.exe tests\check-scheduler.cpp /link /OPT:REF advapi32.lib
if errorlevel 1 exit /b 1
build\check-scheduler.exe
exit /b %errorlevel%
