@echo off
if not exist client.exe (
    echo client.exe not found. Run compile_client.bat first.
    pause
    exit /b 1
)
client.exe 127.0.0.1 Student-PC-1
pause
