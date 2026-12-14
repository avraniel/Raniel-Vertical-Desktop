@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "raniel_vs=%%i"
if not defined raniel_vs exit /b 1
call "%raniel_vs%\Common7\Tools\VsDevCmd.bat" -arch=amd64
if errorlevel 1 exit /b 1
if not exist build mkdir build
rc /nologo /fo build\settings.res src\settings.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /DUNICODE /D_UNICODE /EHsc /W4 /WX /O2 /MT /utf-8 /Fo:build\ /Fe:build\RanielVerticalDesktop-v0.13.1.exe src\main.cpp build\settings.res /link /SUBSYSTEM:WINDOWS ole32.lib gdi32.lib msimg32.lib windowscodecs.lib user32.lib shell32.lib advapi32.lib d3d11.lib dxgi.lib dcomp.lib dwmapi.lib
exit /b %errorlevel%



















