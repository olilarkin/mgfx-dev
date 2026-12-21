#!/bin/bash
# Both the standalone target and the CLI package inside a staging directory.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
host=$1
sketch=$2
mode=$3
out=$4
fail() { echo "MGFX screen saver: $*" >&2; exit 1; }

case "$mode" in
    auto|gpu|raster|p5|p5-sound) ;;
    *) fail "Unknown mode: $mode" ;;
esac
entry="$sketch/main.js"
if [[ -f "$sketch/main.ts" ]]; then entry="$sketch/main.ts"; fi
if [[ $# == 6 ]]; then entry="$sketch/$5"; fi
[[ -f "$entry" ]] || fail "Expected main.js or main.ts in $sketch"
[[ ! -L "$sketch" && -z "$(find "$sketch" -name node_modules -prune -o -type l -print -quit)" ]] || fail "Use regular files in the sketch directory"
case "$(cd "$out" && pwd -P)/" in
    "$(cd "$sketch" && pwd -P)/"*) fail "Use a dedicated sketch directory outside the build tree" ;;
esac

tmp=$(mktemp -d "$out/.saver.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
bundle="$tmp/MGFX Sketch.saver"
resources="$bundle/Contents/Resources"
mkdir -p "$bundle/Contents/MacOS" "$resources"
cp -X "$host" "$bundle/Contents/MacOS/MGFXSaver"
cp -X "$here/Info.plist" "$bundle/Contents/"

plist="$bundle/Contents/Info.plist"
plutil -insert MGFXMode -string "$mode" "$plist"

if [[ $# == 6 ]]; then
    # The CLI already collected the project and transpiled TypeScript.
    cp -R "$sketch" "$resources/sketch"
    plutil -insert MGFXEntry -string "$5" "$plist"
    plutil -replace CFBundleName -string "$6" "$plist"
    identifier=$(printf '%s' "$6" | shasum -a 256 | cut -c1-16)
    plutil -replace CFBundleIdentifier -string "local.mgfx.sketchsaver.$identifier" "$plist"
    plutil -replace NSPrincipalClass -string "MGFXSketchSaverView_$identifier" "$plist"
else
    rsync -r --exclude='.*' --exclude=node_modules "$sketch/" "$resources/sketch/"
    if [[ "$mode" == p5* ]]; then
        [[ "$entry" == *.js && -f "$sketch/p5.min.js" ]] || fail "p5 requires main.js and p5.min.js"
        [[ "$mode" != p5-sound || -f "$sketch/p5.sound.js" ]] || fail "Missing p5.sound.js"
        mkdir "$resources/p5"
        cp -X "$here"/../js_canvas/scripts/p5/{host,sound}.js "$resources/p5/"
    elif [[ "$entry" == *.ts || "${MGFX_SAVER_BUNDLE:-0}" == 1 ]] || grep -Eq '(^|[;[:space:]])(import|export)([[:space:]({*]|$)' "$entry"; then
        tool=${MGFX_ESBUILD:-esbuild}
        command -v "$tool" >/dev/null || fail "Install esbuild or set MGFX_ESBUILD to its executable"
        "$tool" "$entry" --bundle --platform=neutral --format=iife --target=es2022 --outfile="$resources/sketch/main.js"
    fi
fi
if grep -q '^// MGFXSaver: independent-frames$' "$entry"; then
    plutil -insert MGFXIndependentFrames -bool YES "$plist"
fi

# Render once through the staged saver so both sizes show the same frame.
capture="$(dirname "$host")/screensaver_thumbnail"
[[ -x "$capture" ]] || fail "Build the screensaver_thumbnail target first"
"$capture" "$bundle" "$tmp/frame.png" || fail "Could not capture sketch thumbnail"
sips -z 58 90 "$tmp/frame.png" --out "$resources/thumbnail.png" >/dev/null
sips -z 116 180 "$tmp/frame.png" --out "$resources/thumbnail@2x.png" >/dev/null

codesign --force --sign - "$bundle"
codesign --verify --strict "$bundle"
rm -rf "$out/MGFX Sketch.saver"
mv "$bundle" "$out/"
echo "$out/MGFX Sketch.saver"
