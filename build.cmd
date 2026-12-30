@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
if not exist out mkdir out
if not exist build\deps\include\mpv\client.h (
  echo Run tools\dependencies.ps1 first.
  exit /b 1
)
if not exist build\Batec.ico powershell.exe -NoProfile -File tools\icon.ps1
if not exist build\Batec.ico exit /b 1
if not defined VSCMD_VER (
  for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat"
)
if errorlevel 1 exit /b 1
if not "%VSCMD_ARG_TGT_ARCH%"=="x64" exit /b 1
rc /nologo /fo build\batec.res src\batec.rc || exit /b 1
cl /nologo /utf-8 /std:c++17 /O2 /MT /W4 /EHsc /permissive- /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Ibuild\deps\include /Fobuild\ /Feout\Batec.exe src\main.cpp src\wave.cpp build\batec.res /link /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA user32.lib gdi32.lib gdiplus.lib dwmapi.lib comdlg32.lib shell32.lib ole32.lib mfplat.lib mfreadwrite.lib mfuuid.lib propsys.lib delayimp.lib /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll || exit /b 1
if not exist out\libmpv-2.dll copy /y build\deps\libmpv-2.dll out\ >nul
exit /b %errorlevel%
