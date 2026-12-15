@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
set CMAKE="C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
cd /d C:\VRLab\games\WoLongVR_theater\mod
%CMAKE% -S . -B ..\build\cmake -A x64 || exit /b 1
%CMAKE% --build ..\build\cmake --config Release || exit /b 1
