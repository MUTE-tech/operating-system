@echo off
echo =======================================================
echo Compiling Mini-OS GUI Simulator for Windows...
echo =======================================================

:: Check for GCC
where gcc >nul 2>nul
if errorlevel 1 goto check_msvc

echo GCC detected. Compiling with MinGW...
gcc -Wall -Wextra -O2 main.c pcb.c scheduler.c memory.c deadlock.c ipc.c fs.c server.c -o mini_os_sim.exe -lws2_32 -pthread
if errorlevel 1 (
    echo GCC Compilation failed.
    pause
    exit /b 1
)
echo Compilation successful! Created mini_os_sim.exe
echo Run mini_os_sim.exe to start the server.
pause
exit /b 0

:check_msvc
where cl >nul 2>nul
if errorlevel 1 goto no_compiler

echo MSVC cl compiler detected. Compiling...
cl.exe /O2 /MT main.c pcb.c scheduler.c memory.c deadlock.c ipc.c fs.c server.c /FEmini_os_sim.exe ws2_32.lib
if errorlevel 1 (
    echo MSVC Compilation failed.
    pause
    exit /b 1
)
echo Compilation successful! Created mini_os_sim.exe
echo Run mini_os_sim.exe to start the server.
del *.obj >nul 2>nul
pause
exit /b 0

:no_compiler
echo ERROR: Neither GCC (MinGW) nor MSVC (cl.exe) compilers were detected on your PATH.
echo Please install GCC (via MSYS2 or MinGW) or open this in a Developer Command Prompt for Visual Studio.
pause
exit /b 1
