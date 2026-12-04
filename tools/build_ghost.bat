@echo off
rem Ghost worktree build (character ghosting session): Release x64 into C:\VRLab\games\WoLongVR_ghost\build\xinput1_4.dll
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
set CMAKE="C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
cd /d C:\VRLab\games\WoLongVR_ghost\mod
if not exist ..\build mkdir ..\build
if not exist ..\build\cmake\CMakeCache.txt %CMAKE% -S . -B ..\build\cmake -A x64 || exit /b 1
%CMAKE% --build ..\build\cmake --config Release || exit /b 1
