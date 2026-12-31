@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq tokens=*" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%v"
if not defined VS exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "out=build"
if /i "%~1"=="preview" set "out=build\preview"
if not exist %out% mkdir %out%
rc /nologo /fo %out%\Journey.res Journey.rc || exit /b 1
for %%f in (Journey.ico Controls.html interpret.py terms.py library.pyw library_key.py story.py field_guide.py research.py journey_ui.py sharing.py portable.py node_pictures.py) do copy /y %%f %out%\ >nul || exit /b 1
cl /nologo /std:c++20 /EHsc /utf-8 /W4 /O2 /MT /DUNICODE /D_UNICODE /Fo:%out%\ /Fe:%out%\JourneyInPerspectives.exe main.cpp %out%\Journey.res /link /SUBSYSTEM:WINDOWS user32.lib shell32.lib comdlg32.lib d3d11.lib d2d1.lib dwrite.lib windowsapp.lib windowscodecs.lib d3dcompiler.lib ole32.lib dxgi.lib || exit /b 1
copy /y sketch.txt %out%\ >nul || exit /b 1
copy /y universe.json %out%\ >nul || exit /b 1
if not exist %out%\art mkdir %out%\art
copy /y art\memory.jpg %out%\art\ >nul || exit /b 1
copy /y art\*.png %out%\art\ >nul || exit /b 1
start "" /wait %out%\JourneyInPerspectives.exe --test
exit /b %errorlevel%
