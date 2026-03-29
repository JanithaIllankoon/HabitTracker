@echo off
echo Building C++ Server...
g++ server.cpp -o server.exe -lws2_32
if %errorlevel% neq 0 (
    echo Build failed! Please make sure you have MinGW/g++ installed.
    exit /b %errorlevel%
)
echo Build successful! 
echo Starting server...
echo.
server.exe
