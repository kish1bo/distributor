@echo off
REM Build script for JOJO OS

REM Set paths for Visual Studio 2026 Professional
set VS_PATH="C:\Program Files\Microsoft Visual Studio\18\Professional"
set MSVC_PATH=%VS_PATH%\VC\Tools\MSVC\14.50.35717
set WIN_KITS="C:\Program Files (x86)\Windows Kits\10"

REM Compile
C:\msys64\mingw64\bin\g++.exe -std=c++17 -Wall -Wextra -O2 -static -static-libgcc -static-libstdc++ src\main.cpp src\kernel.cpp src\console.cpp src\filesystem.cpp src\nano.cpp src\script.cpp src\network_monitor.cpp src\instalator_tool.cpp src\sysctl.cpp src\jojo\dev\graph\windowmng.cpp src\jojo\dev\drivers\framebuffer\framebuffer.cpp src\jojo\dev\drivers\keyboard\keyboard.cpp src\jojo\dev\drivers\mouse\mouse.cpp -o jojo.exe
if errorlevel 1 (
	echo Build failed.
	exit /b 1
)

echo Build complete!
