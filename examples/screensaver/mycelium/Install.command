#!/bin/bash
# Run from the unlocked desktop with the preview closed.
set -euo pipefail
cd "$(dirname "$0")"
sourceBundle="$PWD/dist/Mycelium.saver"
folder="$HOME/Library/Screen Savers"
dest="$folder/Mycelium.saver"
exe="$dest/Contents/MacOS/Mycelium"

hosts() {
    /usr/sbin/lsof -nP -a -u "$(id -un)" -c legacyScreenSav -Fpcin 2>/dev/null |
    awk -v file="n$exe" '
        /^p[0-9]+$/ {pid=substr($0,2); host=0; inode=""}
        /^clegacyScreenSaver$/ {host=1}
        /^f/ {inode=""}
        /^i[0-9]+$/ {inode=substr($0,2)}
        host && $0==file && inode!="" {print pid, inode}'
}
if [[ ${1:-} == --check ]]; then
    if [[ -f "$exe" ]]; then
        echo "Installed version $(plutil -extract CFBundleShortVersionString raw "$dest/Contents/Info.plist") inode $(stat -f %i "$exe")"
    fi
    echo "Loaded Mycelium host PIDs and inodes"
    hosts || true
    exit 0
fi
[[ $# == 0 ]] || exit 2
codesign --verify --strict "$sourceBundle"
[[ $(plutil -extract CFBundleIdentifier raw "$sourceBundle/Contents/Info.plist") == local.mgfx.mycelium ]]
mkdir -p "$folder"
stage=$(mktemp -d "$folder/.mycelium.XXXXXX")
trap 'rm -rf "$stage"' EXIT
ditto "$sourceBundle" "$stage/Mycelium.saver"
codesign --verify --strict "$stage/Mycelium.saver"
# Identify only this user's hosts with this specific saver mapped before replacing it.
old=$(hosts || true)
backup=""
if [[ -e "$dest" ]]; then
    [[ ! -L "$dest" && $(plutil -extract CFBundleIdentifier raw "$dest/Contents/Info.plist") == local.mgfx.mycelium ]]
    backup=$(mktemp -d "$HOME/Library/Mycelium-backup.XXXXXX")
    mv "$dest" "$backup/"
    echo "Previous bundle saved in $backup"
fi
if ! mv "$stage/Mycelium.saver" "$dest"; then
    if [[ -n "$backup" ]]; then mv "$backup/Mycelium.saver" "$dest"; fi
    exit 1
fi
while read -r pid inode; do
    [[ $pid =~ ^[0-9]+$ ]] || continue
    process=$(ps -p "$pid" -o comm= 2>/dev/null || true)
    if [[ ${process##*/} == legacyScreenSaver ]]; then
        echo "Refreshing Mycelium host $pid"
        kill -TERM "$pid" || echo "Log out and back in to refresh the saver."
    fi
done <<< "$old"
echo "Installed Mycelium. Select it in System Settings to test."
