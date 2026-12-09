#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/release"
APP_BUNDLE="$BUILD_DIR/examples/swiftui_glass/swiftui_glass_demo.app"
pkill -f "$APP_BUNDLE/Contents/MacOS/swiftui_glass_demo" >/dev/null 2>&1 || true
export CLANG_MODULE_CACHE_PATH="$BUILD_DIR/swift-module-cache"
cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DMGFX_BUILD_SWIFTUI_DEMO=ON -DCMAKE_OSX_DEPLOYMENT_TARGET=26.0
cmake --build "$BUILD_DIR" --target swiftui_glass_demo
case "${1:-run}" in
  run) /usr/bin/open -n "$APP_BUNDLE" ;;
  --debug) lldb -- "$APP_BUNDLE/Contents/MacOS/swiftui_glass_demo" ;;
  --logs|--telemetry)
    /usr/bin/open -n "$APP_BUNDLE"
    /usr/bin/log stream --info --style compact --predicate 'process == "swiftui_glass_demo"' ;;
  --verify)
    /usr/bin/open -n "$APP_BUNDLE"
    sleep 2
    pgrep -f "$APP_BUNDLE/Contents/MacOS/swiftui_glass_demo" >/dev/null ;;
  *) echo "usage: $0 [run|--debug|--logs|--telemetry|--verify]" >&2; exit 2 ;;
esac
