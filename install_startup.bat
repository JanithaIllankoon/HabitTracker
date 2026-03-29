@echo off
echo Installing HabitTracker server to run on startup...
copy "C:\1 - Knowledge and Skills\SimpleServer\start_server.vbs" "%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup"
if %errorlevel% neq 0 (
    echo Failed to install to startup.
) else (
    echo Successfully installed to startup! The server will now run automatically when you log in.
)
pause
