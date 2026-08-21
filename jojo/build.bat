@echo off
REM Build script for JOJO OS

REM Set paths for Visual Studio 2026 Professional
set VS_PATH="C:\Program Files\Microsoft Visual Studio\18\Professional"
set MSVC_PATH=%VS_PATH%\VC\Tools\MSVC\14.50.35717
set WIN_KITS="C:\Program Files (x86)\Windows Kits\10"

REM Set environment
call %VS_PATH%\VC\Auxiliary\Build\vcvarsall.bat x64

REM Compile
g++ -std=c++17 -Wall -Wextra -O2 src\main.cpp src\kernel.cpp src\console.cpp src\filesystem.cpp src\nano.cpp src\script.cpp src\network_monitor.cpp src\instalator_tool.cpp src\sysctl.cpp -o jojo.exe
if errorlevel 1 (
	echo Build failed.
	exit /b 1
)

echo Build complete!
