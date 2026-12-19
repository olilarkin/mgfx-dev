#!/usr/bin/env python3
"""Correct the platform tags of the objects in a static library, in place.

Usage: set-archive-platform.py <ios|iossim|visionos|visionossim> <library.a>

Some prebuilt Skia libraries have objects with the wrong platform: Dawn is tagged
as iOS in the visionOS archives, and ICU's data as macOS in the iOS one. This
edits LC_BUILD_VERSION without unpacking the archive: many members share a file
name, so `ar -x` would overwrite, and lose, some of them.

macOS objects are only retagged if they hold no code. Anything else unexpected
is an error.
"""
import mmap
import struct
import sys

# Platforms from <mach-o/loader.h>
MACOS, IOS, IOS_SIMULATOR, VISIONOS, VISIONOS_SIMULATOR = 1, 2, 7, 11, 12
# Target name -> (platform, platform it may replace, minimum OS version)
TARGETS = {
    "ios": (IOS, None, 0x00100400),  # 16.4, as in cmake/toolchains/ios.cmake
    "iossim": (IOS_SIMULATOR, None, 0x00100400),
    "visionos": (VISIONOS, IOS, 0x00010000),
    "visionossim": (VISIONOS_SIMULATOR, IOS_SIMULATOR, 0x00010000),
}
MH_MAGIC_64 = 0xFEEDFACF
LC_BUILD_VERSION = 0x32
LC_VERSION_MIN_IPHONEOS = 0x25
LC_SEGMENT_64 = 0x19
CODE_FLAGS = 0x80000400  # S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS


def segment_has_code(data, command):
    """True if a section of this LC_SEGMENT_64 is not empty and holds instructions."""
    for i in range(struct.unpack_from("<I", data, command + 64)[0]):
        section = command + 72 + 80 * i
        size = struct.unpack_from("<Q", data, section + 40)[0]
        flags = struct.unpack_from("<I", data, section + 64)[0]
        if size and flags & CODE_FLAGS:
            return True
    return False


def retag(data, target, source, version):
    if data[:8] != b"!<arch>\n":
        raise ValueError("not a thin static library")
    changed = total = 0
    pos = 8
    while pos + 60 <= len(data):
        header = data[pos:pos + 60]
        if header[58:60] != b"`\n":
            raise ValueError(f"bad archive member header at {pos}")
        start = pos + 60
        size = int(header[48:58])
        pos = start + size + (size & 1)
        if header[:3] == b"#1/":  # BSD long name, stored before the contents
            start += int(header[3:16])
        if start + 32 > len(data) or struct.unpack_from("<I", data, start)[0] != MH_MAGIC_64:
            continue  # the symbol table
        total += 1
        found = has_code = False
        command = start + 32
        for _ in range(struct.unpack_from("<I", data, start + 16)[0]):
            cmd, cmdsize = struct.unpack_from("<II", data, command)
            if cmd == LC_VERSION_MIN_IPHONEOS:
                raise ValueError(f"object at {start} has an old-style iOS version command")
            if cmd == LC_SEGMENT_64:
                has_code = has_code or segment_has_code(data, command)
            if cmd == LC_BUILD_VERSION:
                found = True
                platform = struct.unpack_from("<I", data, command + 8)[0]
                if platform == source or (platform == MACOS and not has_code):
                    struct.pack_into("<III", data, command + 8, target, version, version)
                    changed += 1
                elif platform != target:
                    raise ValueError(f"object at {start} is for platform {platform}")
            command += cmdsize
        if not found:
            raise ValueError(f"object at {start} has no platform")
    return changed, total


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in TARGETS:
        sys.exit(__doc__)
    with open(sys.argv[2], "r+b") as file, mmap.mmap(file.fileno(), 0) as data:
        try:
            changed, total = retag(data, *TARGETS[sys.argv[1]])
        except ValueError as error:
            sys.exit(f"{sys.argv[2]}: {error}")
    print(f"Retagged {changed} of {total} objects as {sys.argv[1]}")


if __name__ == "__main__":
    main()
