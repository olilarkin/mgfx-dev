---
name: mgfx-compress
description: Shrink and verify standalone MGFX Windows builds. Use for runnable UPX copies, ZIP or 7z release packages, Brotli downloads, and binary size comparisons.
---

# Compress an MGFX release

Use the requested artifact. For a smaller download, prefer 7z for size or ZIP for convenience. For a smaller runnable Windows executable, try UPX on a separate copy. Use Brotli when the receiver can decode a stream. If the goal is ambiguous, compare an archive and a runnable copy. Keep compression opt-in and preserve the original build.

## Identify the payload

- Check the actual target, architecture, build type and `MGFX_STATIC` in the build tree. A shared build's small EXE can hide most of the size in DLLs. If needed, use `make release STATIC=1` or configure a separate Release directory with `-DMGFX_STATIC=ON` and build only the requested target.
- Consult **Distributing a Windows App** in `Documentation/README.md`. Include `icudtl.dat` beside the EXE for SkParagraph, Markdown or Canvas text layout. An app using only ImGui text can omit it. Check runtime DLLs, external scripts, fonts and other assets. Preserve their relative paths.
- Stage only the files to ship in a fresh directory. Keep PDBs, maps, tools and the original build elsewhere. Use fresh output names outside the staging folder since 7-Zip updates existing archives. Run the following PowerShell examples from staging, substituting the real target. Check native exit codes after each command and stop on failure.

## Package the complete app

```powershell
7z a -t7z -mx=9 ..\my_app.7z .\*
7z t ..\my_app.7z
7z a -tzip -mx=9 ..\my_app.zip .\*
7z t ..\my_app.zip
```

Extract the selected archive into an empty directory. Compare relative paths and SHA-256 hashes against staging. Launch from the extracted directory so files in the build tree cannot mask missing dependencies. Archive the original executable for a fair comparison with UPX.

## Produce a runnable copy

Use a trusted UPX installation and an unsigned standalone Windows EXE. For an already signed release, archive it intact or obtain the unsigned build and pack before signing. Keep plugins, DLLs and app bundles out of this standalone workflow.

```powershell
upx --best -o my_app-packed.exe my_app.exe
upx -t my_app-packed.exe
.\my_app.exe --headless --frames 3
.\my_app-packed.exe --headless --frames 3
```

For maximum compression also try `upx --lzma -9 -o my_app-lzma.exe my_app.exe` and repeat both checks. LZMA can add noticeable launch time. For distribution, stage only the chosen executable under its expected filename with the same sidecars. Verify the signed result if signing applies.

`--headless --frames 3` stands for whatever makes the app draw a few frames and exit. Use it only if the app has such options. Exercise the actual feature that needs the sidecars, such as paragraph rendering. A passing UPX integrity check alone says nothing about rendering or release compatibility.

## Measure Brotli

With Node.js, write a separate stream and verify a byte-for-byte round trip. Quality 5 is useful for quick trials and 11 for final comparisons. A raw `.br` needs decoding before Windows can launch the EXE.

```powershell
@'
const fs = require('node:fs'), z = require('node:zlib');
const file = process.argv[2], input = fs.readFileSync(file);
const packed = z.brotliCompressSync(input, {params: {
  [z.constants.BROTLI_PARAM_QUALITY]: 5,
  [z.constants.BROTLI_PARAM_LGWIN]: 24
}});
if (!z.brotliDecompressSync(packed).equals(input)) throw Error('Brotli mismatch');
fs.writeFileSync(file + '.br', packed, {flag: 'wx'});
console.log(input.length, packed.length);
'@ | node - my_app.exe
```

## Report results

Separate EXE-only sizes from complete distribution sizes. Give paths, settings, savings against the same input, whether extraction is required, and checks performed. For launch comparisons, alternate several runs of each variant and report median elapsed time for the same workload. Three frames include initialization, rendering and shutdown. Flag missing tools or untested compatibility explicitly.
