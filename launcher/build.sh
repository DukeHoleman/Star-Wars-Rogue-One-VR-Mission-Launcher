#!/bin/sh
# Builds the launcher on Linux with mono and mingw's windres. On Windows: build.cmd.
set -e
cd "$(dirname "$0")"
out="${1:-Star Wars Rogue One VR Mission Launcher.exe}"
res="$(mktemp --suffix=.res)"
x86_64-w64-mingw32-windres --preprocessor=cpp --preprocessor-arg=-E --preprocessor-arg=-xc-header --preprocessor-arg=-DRC_INVOKED -O res -i app.rc -o "$res"
mcs -langversion:5 -sdk:4.5 -optimize -target:winexe -platform:x64 "-win32res:$res" -resource:window.ico,window.ico \
  -r:System.Windows.Forms -r:System.Drawing -r:System.Web.Extensions -r:System.IO.Compression -r:System.IO.Compression.FileSystem \
  "-out:$out" Launcher.cs Builder.cs Updater.cs Player.cs Look.cs Music.cs Click.cs Headset.cs Stick.cs Picker.cs
rm -f "$res"
