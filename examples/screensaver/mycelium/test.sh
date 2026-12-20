#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p build
xcrun clang -fobjc-arc src/Test.m -framework AppKit -framework ScreenSaver -o build/test
build/test "$PWD/dist/Mycelium.saver" "$PWD/build/preview.png"
