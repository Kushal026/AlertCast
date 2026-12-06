@echo off
echo Compiling AlertCast client...
gcc client.c -o client.exe -Wall -Wextra -std=c11 -lws2_32
if errorlevel 1 (
    echo Client compilation failed.
    pause
    exit /b 1
)
echo Client compiled successfully: client.exe
pause
