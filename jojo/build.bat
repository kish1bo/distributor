@echo off
setlocal
cd /d "%~dp0"
REM Build JOJO OS using GCC (MinGW-w64).
where g++ >nul 2>nul
if errorlevel 1 (
    echo GCC not found. Install MinGW-w64 and add g++ to PATH.
    exit /b 1
)

REM Compile
if not exist build mkdir build
g++ -std=c++17 -Wall -Wextra -O2 -static -static-libgcc -static-libstdc++ src\main.cpp src\kernel.cpp src\console.cpp src\filesystem.cpp src\nano.cpp src\script.cpp src\network_monitor.cpp src\instalator_tool.cpp src\sysctl.cpp -o build\jojo.exe
if errorlevel 1 (
	echo Build failed.
	exit /b 1
)

if not exist build\modules mkdir build\modules
if not exist build\config mkdir build\config
xcopy /E /I /Y modules\repository build\modules\repository >nul
copy /Y config\startup.jojo build\config\startup.jojo >nul

echo Build complete!
echo Launch build\jojo.exe to start JOJO OS.
endlocal
