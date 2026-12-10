#!/usr/bin/env python3
"""Reassemble the data-only ICU member incorrectly tagged macOS in m158 iOS Skia."""
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile


def main():
    source, destination, minimum_os = sys.argv[1:]
    destination = Path(destination).resolve()
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent) as temporary:
        directory = Path(temporary)
        archive = directory / "libskunicode_icu.a"
        if Path(source).read_bytes()[:4] == bytes.fromhex("cafebabe"):
            subprocess.run(["lipo", source, "-thin", "arm64", "-output", str(archive)], check=True)
        else:
            shutil.copyfile(source, archive)
        members = subprocess.check_output(["ar", "-t", str(archive)], text=True).splitlines()
        member = next((name for name in members if name.endswith("icudtl_dat.o")), None)
        if member is None:
            shutil.copyfile(archive, destination)
            return
        subprocess.run(["ar", "-x", str(archive), member], cwd=directory, check=True)
        obj = directory / member
        contents = obj.read_bytes()
        magic, cpu, _, kind, commands = struct.unpack_from("<5I", contents)
        if (magic, cpu, kind) != (0xFEEDFACF, 0x0100000C, 1):
            sys.exit("Unexpected ICU object format; refusing to alter it.")
        offset, platform, data = 32, None, None
        for _ in range(commands):
            command, length = struct.unpack_from("<2I", contents, offset)
            if command == 0x32:  # LC_BUILD_VERSION
                platform = struct.unpack_from("<I", contents, offset + 8)[0]
            if command == 0x19:  # LC_SEGMENT_64
                count = struct.unpack_from("<I", contents, offset + 64)[0]
                for index in range(count):
                    section = offset + 72 + index * 80
                    name = contents[section:section + 16].split(b"\0")[0]
                    size, start = struct.unpack_from("<QI", contents, section + 40)
                    relocations = struct.unpack_from("<I", contents, section + 60)[0]
                    if size:
                        if name != b"__const" or relocations or data is not None:
                            sys.exit("ICU member contains more than constant data; refusing to alter it.")
                        data = contents[start:start + size]
            offset += length
        if platform == 1:  # macOS: rebuild the identical bytes for iOS.
            symbols = subprocess.check_output(["nm", "-g", str(obj)], text=True).strip()
            symbol = re.fullmatch(r"[0-9a-fA-F]+ [SD] (_icudt\d+_dat)", symbols)
            if not symbol or data is None:
                sys.exit("Unexpected ICU data symbol; refusing to alter it.")
            (directory / "icu.dat").write_bytes(data)
            assembly = directory / "icu.s"
            assembly.write_text(f'.section __TEXT,__const\n.p2align 4\n.globl {symbol[1]}\n'
                                f'{symbol[1]}:\n.incbin "icu.dat"\n')
            sdk = subprocess.check_output(["xcrun", "--sdk", "iphoneos", "--show-sdk-path"], text=True).strip()
            subprocess.run(["xcrun", "--sdk", "iphoneos", "clang", "-target", f"arm64-apple-ios{minimum_os}",
                            "-isysroot", sdk, "-c", str(assembly), "-o", str(obj)], cwd=directory, check=True)
            subprocess.run(["ar", "-r", str(archive), member], cwd=directory, check=True)
            subprocess.run(["ranlib", str(archive)], check=True)
            print("Reassembled Skia's constant ICU data for iOS (upstream object was tagged macOS).")
        elif platform != 2:
            sys.exit(f"Unexpected ICU platform {platform}; refusing to alter it.")
        shutil.copyfile(archive, destination)


if __name__ == "__main__":
    main()
