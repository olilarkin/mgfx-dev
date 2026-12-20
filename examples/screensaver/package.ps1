param([string]$Sketch, [string]$Mode, [string]$OutputDir)
$ErrorActionPreference = 'Stop'

$root = Get-Item -LiteralPath $Sketch -Force
$out = (Get-Item -LiteralPath $OutputDir).FullName
$resources = Join-Path $out 'payload'
if (!$root.PSIsContainer -or ($root.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
    ($root.FullName + '\').StartsWith($resources + '\', [StringComparison]::OrdinalIgnoreCase) -or
    ($out + '\').StartsWith($root.FullName.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Use a dedicated sketch directory separate from the build output'
}
function Copy-SketchTree($source, $dest) {
    [void][IO.Directory]::CreateDirectory($dest)
    foreach ($item in Get-ChildItem -LiteralPath $source -Force) {
        if ($item.Name.StartsWith('.') -or $item.Name -eq 'node_modules' -or
            ($item.Attributes -band [IO.FileAttributes]::Hidden)) { continue }
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Use regular files in the sketch directory: $item"
        }
        if ($item.PSIsContainer) {
            Copy-SketchTree $item.FullName (Join-Path $dest $item.Name)
        } else {
            Copy-Item -LiteralPath $item.FullName -Destination $dest
        }
    }
}

# Stage before replacing the previous resources so a failed bundle stays out of the package.
$temp = Join-Path $out ([IO.Path]::GetRandomFileName())
try {
    $dest = Join-Path $temp 'sketch'
    Copy-SketchTree $root.FullName $dest
    $main = Join-Path $dest 'main.js'
    $ts = Test-Path -LiteralPath (Join-Path $dest 'main.ts') -PathType Leaf
    if (!$ts -and !(Test-Path -LiteralPath $main -PathType Leaf)) { throw 'Expected main.js or main.ts' }
    $entry = Join-Path $root.FullName $(if ($ts) { 'main.ts' } else { 'main.js' })
    $code = [IO.File]::ReadAllText($entry)
    if ($Mode -like 'p5*') {
        if ($ts -or !(Test-Path -LiteralPath "$dest\p5.min.js")) { throw 'p5 requires main.js and p5.min.js' }
        if ($Mode -eq 'p5-sound' -and !(Test-Path -LiteralPath "$dest\p5.sound.js")) { throw 'Missing p5.sound.js' }
        [void][IO.Directory]::CreateDirectory("$temp\p5")
        foreach ($script in 'host.js','sound.js') {
            Copy-Item -LiteralPath "$PSScriptRoot\..\js_canvas\scripts\p5\$script" -Destination "$temp\p5"
        }
    } elseif ($ts -or $env:MGFX_SAVER_BUNDLE -eq '1' -or $code -cmatch '(?m)(^|[;\s])(import|export)([\s({*]|$)') {
        $tool = if ($env:MGFX_ESBUILD) { $env:MGFX_ESBUILD } else { 'esbuild' }
        & $tool $entry --bundle --platform=neutral --format=iife --target=es2022 "--outfile=$main"
        if ($LASTEXITCODE) { throw 'esbuild failed' }
    }
    # Resource IDs and staged filenames are numeric so the RC parser never
    # has to interpret sketch filenames. The UTF-8 manifest preserves them.
    $rc = [Text.StringBuilder]::new()
    $files = @(Get-ChildItem -LiteralPath $temp -File -Recurse)
    $prefix = $resources.Replace('\','/')
    if ($files.Count -eq 1) {
        [void]$rc.AppendLine("SKETCH RCDATA `"$prefix/sketch/main.js`"")
    } else {
        if ($files.Count -gt 65535) { throw 'Too many sketch files' }
        $names = for ($i = 0; $i -lt $files.Count; ++$i) {
            $id = $i + 1
            $files[$i].FullName.Substring($temp.Length + 1).Replace('\','/')
            Move-Item -LiteralPath $files[$i].FullName -Destination "$temp\$id"
            [void]$rc.AppendLine("$id RCDATA `"$prefix/$id`"")
        }
        [IO.File]::WriteAllText("$temp\files.txt", ($names -join "`n"))
        [void]$rc.AppendLine("SKETCH_FILES RCDATA `"$prefix/files.txt`"")
    }
    if ($code -cmatch '(?m)^// MGFXSaver: independent-frames\r?$') {
        [void]$rc.AppendLine('INDEPENDENT_FRAMES RCDATA BEGIN 1 END')
    }
    if (Test-Path -LiteralPath $resources) {
        Remove-Item -LiteralPath $resources -Recurse -Force
    }
    Move-Item -LiteralPath $temp -Destination $resources
    [IO.File]::WriteAllText("$out\sketch.rc", $rc.ToString())
} finally {
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
}
