#!/usr/bin/env bash
# Compile XSYStudio.exe (Windows 64 bits, autonome) depuis Linux avec MinGW-w64.
#   Debian/Ubuntu : sudo apt install cmake g++-mingw-w64-x86-64-posix
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j"$(nproc)"
mkdir -p dist
cp build-win/XSYStudio.exe dist/
x86_64-w64-mingw32-strip dist/XSYStudio.exe || true
echo "→ dist/XSYStudio.exe"
