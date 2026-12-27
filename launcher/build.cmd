@echo off
rem Builds the launcher with the compiler that comes with Windows.
setlocal
cd /d "%~dp0"
set "OUT=%~1"
if "%OUT%"=="" set "OUT=Star Wars Rogue One VR Mission Launcher.exe"
"%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /optimize /target:winexe /platform:x64 /win32icon:icon.ico /win32manifest:app.manifest /resource:window.ico,window.ico /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.Web.Extensions.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll "/out:%OUT%" Launcher.cs Builder.cs Updater.cs Player.cs Look.cs Music.cs Click.cs Headset.cs Stick.cs Picker.cs
exit /b %errorlevel%
