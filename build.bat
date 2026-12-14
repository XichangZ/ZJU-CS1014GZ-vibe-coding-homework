@echo off
chcp 65001 >nul
taskkill /F /IM maze_studio.exe >nul 2>&1
echo [MazeLab] Compiling Pure-C Native Desktop Studio (maze_studio.exe) ...
gcc -O2 -Wall -Wextra -std=c11 ^
    code/c_core/main.c ^
    code/c_core/maze_utils.c ^
    code/c_core/maze_gen.c ^
    code/c_core/maze_solve.c ^
    code/c_core/gui_win32.c ^
    code/c_core/server_win.c ^
    -o code/maze_studio.exe ^
    -static -lgdi32 -lcomdlg32 -lws2_32 -lshell32 "-Wl,--stack,16777216"

if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Compilation failed! Please check GCC installation or close running maze_studio.exe.
    exit /b %ERRORLEVEL%
)
echo [OK] Build succeeded (Standalone Native Win32 GUI, Zero External Dependencies): code\maze_studio.exe
