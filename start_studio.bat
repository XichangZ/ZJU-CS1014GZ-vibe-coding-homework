@echo off
chcp 65001 >nul
cd /d "%~dp0"
call "%~dp0build.bat"
if %ERRORLEVEL% NEQ 0 (
    pause
    exit /b %ERRORLEVEL%
)
echo [MazeLab] Opening Native Desktop Studio Window ...
start "" "%~dp0code\maze_studio.exe"
