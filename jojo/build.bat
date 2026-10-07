@echo off
REM Build JOJO OS using GCC (MinGW-w64).
where g++ >nul 2>nul
if errorlevel 1 (
    echo GCC not found. Install MinGW-w64 and add g++ to PATH.
    exit /b 1
)

REM Compile
g++ -std=c++17 -Wall -Wextra -O2 -static -static-libgcc -static-libstdc++ src\main.cpp src\kernel.cpp src\console.cpp src\filesystem.cpp src\nano.cpp src\script.cpp src\network_monitor.cpp src\instalator_tool.cpp src\sysctl.cpp src\jojo\dev\graph\windowmng.cpp src\jojo\dev\drivers\framebuffer\framebuffer.cpp src\jojo\dev\drivers\keyboard\keyboard.cpp src\jojo\dev\drivers\mouse\mouse.cpp -o jojo.exe
if errorlevel 1 (
	echo Build failed.
	exit /b 1
)

echo Build complete!
