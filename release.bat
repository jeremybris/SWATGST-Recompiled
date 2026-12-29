@echo off
rem Packs a release: release.bat v0.1.0 makes SWATGST-v0.1.0-Windows-x64.zip. It holds no game code and no game data.
set "GAME_EXE=SWATGST"
cd /d "%~dp0"
if "%~1"=="" (echo usage: release.bat ^<version^>, for example release.bat v0.1.0 & exit /b 1)
rem the system and processor in the name: launchers pick the file by them
set "ZIP=%GAME_EXE%-%~1-Windows-x64.zip"
set "PATH=%PATH%;%ProgramFiles%\7-Zip"
where 7z >nul 2>nul || (echo 7z not found: install 7-Zip & exit /b 1)
set "OUT=out\build\release"
set "D3DCOMPILER=%ProgramFiles(x86)%\Windows Kits\10\Redist\D3D\x64\d3dcompiler_47.dll"
if not exist "%D3DCOMPILER%" (echo d3dcompiler_47.dll not found: install the Windows SDK from the Visual Studio Installer & exit /b 1)
rem the Visual C++ runtime beside the executable, so a fresh Windows install needs nothing more
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
for /d %%v in ("%VSDIR%\VC\Redist\MSVC\1*") do for /d %%c in ("%%v\x64\Microsoft.VC*.CRT") do set "VCRUNTIME=%%c"
if not exist "%VCRUNTIME%\vcruntime140.dll" (echo Visual C++ runtime not found: install Visual Studio with the C++ workload & exit /b 1)
if not exist "%OUT%\%GAME_EXE%.exe" call build.bat || exit /b 1
if not exist "%OUT%\%GAME_EXE%_Videos.exe" echo %GAME_EXE%_Videos.exe is missing, build first (tools\build.bat) & exit /b 1
rem the configure step writes where the SDK is
if not exist "%OUT%\sdk_dir.txt" cmake --preset release >nul || exit /b 1
if not exist "%OUT%\sdk_dir.txt" echo %OUT%\sdk_dir.txt was not written, update the SDK. && exit /b 1
set /p SDK=<out\build\release\sdk_dir.txt
del /q "%ZIP%" 2>nul
rem an empty assets folder beside the exe, where the game (files or .iso) goes
rd /s /q "%OUT%\release" 2>nul
mkdir "%OUT%\release\assets"
rem only the runtime DLLs the executables import; xbe_recomp.exe needs its own copy, Windows only looks beside the
rem exe it starts
del /q "%OUT%\compiler\*.dll" 2>nul
for %%f in (msvcp140 vcruntime140 vcruntime140_1) do copy /y "%VCRUNTIME%\%%f.dll" "%OUT%\compiler\" >nul
rem the SDK's licence goes with the SDK's code, as in the Linux release
copy /y "%SDK%\LICENSE" "%OUT%\compiler\LICENSE" >nul
rem the compiler folder without its work folder: no game code goes in the zip, the first start builds it
rem recomplauncher.json at the top, beside the exe: RecompLauncher reads it there, so every release needs it
7z a "%ZIP%" ".\%OUT%\%GAME_EXE%.exe" ".\%OUT%\%GAME_EXE%_Videos.exe" ".\%OUT%\release\assets" ".\%OUT%\compiler" ".\%OUT%\dxcompiler.dll" ".\%OUT%\dxil.dll" .\README.md .\LICENSE .\recomplauncher.json "%SDK%\THIRD_PARTY.txt" "%D3DCOMPILER%" "%VCRUNTIME%\msvcp140.dll" "%VCRUNTIME%\vcruntime140.dll" "%VCRUNTIME%\vcruntime140_1.dll" -xr!work
