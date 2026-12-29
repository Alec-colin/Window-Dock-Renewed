@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup.ps1" -Uninstall %*
set "result=%errorlevel%"
if "%~1"=="" pause
exit /b %result%
