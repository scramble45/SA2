@echo off
setlocal
cd /d "%~dp0build" || goto missing
if not exist sa2-client.exe goto missing
if not exist SDL2.dll goto missing
sa2-client.exe %*
if errorlevel 1 (
    echo SA2 could not start. See build\sa2-client.log for details.
    pause
    exit /b 1
)
exit /b 0

:missing
echo Extract the entire Windows client ZIP. Keep sa2-client.exe and SDL2.dll together inside build.
pause
exit /b 1
