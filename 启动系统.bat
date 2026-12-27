@echo off
cd /d "%~dp0"
where python >nul 2>nul
if errorlevel 1 (
  echo [ERROR] Python 3.10+ 64-bit was not found in PATH.
  echo Install Python or double-click index.html to use Demo Mode.
  pause
  exit /b 1
)
python server.py data
if errorlevel 1 (
  echo.
  echo [ERROR] The service did not start. See the message above.
  pause
)
