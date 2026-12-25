@echo off
rem First set-up only: builds the scanner and recompiler and scans both programs side by side, into analysis\*.toml
setlocal
call "%~dp0env.bat" || exit /b 1
cd /d "%~dp0.."
if not exist out\build\release\build.ninja call tools\configure.bat || exit /b 1
cmake --build out\build\release -j 8 --target xbe_symbols xbe_recomp || exit /b 1
