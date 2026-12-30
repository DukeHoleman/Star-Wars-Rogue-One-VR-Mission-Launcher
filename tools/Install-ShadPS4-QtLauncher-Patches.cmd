@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-ShadPS4-QtLauncher-Patches.ps1" %*
pause
