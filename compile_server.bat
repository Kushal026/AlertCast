@echo off
echo Compiling AlertCast server...
gcc server.c -o server.exe -Wall -Wextra -std=c11 -lws2_32
if errorlevel 1 (
    echo Server compilation failed.
    pause
    exit /b 1
)
echo Server compiled successfully: server.exe
pause
