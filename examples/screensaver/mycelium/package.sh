#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mode=${1:-auto}
case "$mode" in auto|gpu|raster) ;; *) echo 'Usage: ./package.sh [auto|gpu|raster]' >&2; exit 1;; esac
host=build/Mycelium
[[ -x "$host" ]] || host=dist/Mycelium.saver/Contents/MacOS/Mycelium
mkdir -p dist
tmp=$(mktemp -d dist/.pack.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
contents="$tmp/Mycelium.saver/Contents"
mkdir -p "$contents/MacOS" "$contents/Resources/sketch"
cp -X "$host" "$contents/MacOS/Mycelium"
cp -X src/Info.plist "$contents/"
plutil -insert MGFXMode -string "$mode" "$contents/Info.plist"
"${MGFX_ESBUILD:-esbuild}" sketch/main.ts --bundle --platform=neutral --format=iife --target=es2022 --outfile="$contents/Resources/sketch/main.js"
codesign --force --sign - "$tmp/Mycelium.saver"
codesign --verify --strict "$tmp/Mycelium.saver"
rm -rf dist/Mycelium.saver
mv "$tmp/Mycelium.saver" dist/
