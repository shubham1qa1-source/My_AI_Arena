#!/bin/sh
# Build MyAI-Arena6.exe with MinGW-w64 (x86_64-w64-mingw32-g++, GCC 13)
set -e
cd "$(dirname "$0")"
x86_64-w64-mingw32-windres app.rc -O coff -o app.res.o
x86_64-w64-mingw32-g++ -std=c++17 -O2 -municode -mwindows -static -static-libgcc -static-libstdc++ \
  arena.cpp app.res.o -o ../MyAI-Arena6.exe \
  -lcomctl32 -lcomdlg32 -lole32 -loleaut32 -luuid -ldwmapi -lshell32 -luser32 -lgdi32 -ladvapi32
echo built ../MyAI-Arena6.exe
