@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq tokens=*" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%v"
if not defined VS exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
cl /nologo /std:c++20 /EHsc /utf-8 /W4 /O2 /MT /DUNICODE /D_UNICODE /Fo:build\ /Fe:build\JourneyInPerspectives.exe main.cpp /link /SUBSYSTEM:WINDOWS user32.lib shell32.lib d3d11.lib d2d1.lib dwrite.lib windowsapp.lib dxgi.lib || exit /b 1
copy /y universe.json build\ >nul || exit /b 1
start "" /wait build\JourneyInPerspectives.exe --test
exit /b %errorlevel%
