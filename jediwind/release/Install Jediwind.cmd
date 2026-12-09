@echo off
rem Jediwind setup: installs for this Windows user, no administrator rights needed.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup\install.ps1" %*
if errorlevel 1 pause
