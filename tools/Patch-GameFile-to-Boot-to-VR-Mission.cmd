@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Patch-GameFile-to-Boot-to-VR-Mission.ps1" %*
pause
