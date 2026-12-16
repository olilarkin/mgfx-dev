# Requires a WebGL + LabSound MGFX CLI, Node 24, FFmpeg and Three.js r180.
param(
    [string]$Cli = "$PSScriptRoot/../../build/cli/mgfx.exe",
    [string]$Output = "$PSScriptRoot/../../build/PrismOutput",
    [switch]$SkipFilm
)
$ErrorActionPreference = 'Stop'
$Cli = (Resolve-Path $Cli).Path
$Output = (New-Item -ItemType Directory -Force -Path $Output).FullName
$stage = (New-Item -ItemType Directory -Force -Path "$Output/source").FullName
$three = "$PSScriptRoot/../three_js/node_modules/three"
Copy-Item "$PSScriptRoot/*.js","$PSScriptRoot/score.mjs","$three/build/three.module.min.js","$three/build/three.core.min.js" $stage
Copy-Item "$three/LICENSE" "$stage/THREE-LICENSE.txt"
Push-Location $stage
try {
    node score.mjs
    if ($LASTEXITCODE) { throw 'Score render failed' }
    & $Cli compile main.js --include Prism.wav --include THREE-LICENSE.txt -o "$Output/Prism.exe"
    if ($LASTEXITCODE) { throw 'Packaging failed' }
    if (!$SkipFilm) {
        & $Cli run film.js --headless --no-hidpi --width 1920 --height 1080 --frames 5400 --fps 30 --video picture.mp4
        if ($LASTEXITCODE) { throw 'Frame render failed' }
        ffmpeg -y -v error -i picture.mp4 -i Prism.wav -map 0:v -map 1:a -c:v copy -c:a aac -b:a 320k -movflags +faststart "$Output/Prism.mp4"
        if ($LASTEXITCODE) { throw 'Mux failed' }
    }
} finally {
    Pop-Location
}
