# Run one visible window at a time. Pipe to Export-Csv for comparisons.
param(
    [string] $Build = "$PSScriptRoot/../build/release",
    [string[]] $Examples = @('triangle', 'skia', 'canvas', 'paragraph', 'shader', 'lygia', 'postprocess'),
    [ValidateSet('fifo', 'immediate')] [string[]] $Modes = @('fifo', 'immediate'),
    [ValidateRange(1, 1000)] [int] $Samples = 3
)

$ErrorActionPreference = 'Stop'
foreach ($mode in $Modes) {
    foreach ($example in $Examples) {
        $exe = Join-Path $Build "${example}_demo.exe"
        $options = @('--fullscreen', '--benchmark', '--frames', (30 + 60 * $Samples))
        if ($mode -eq 'immediate') { $options += '--no-vsync' }
        Write-Verbose "Running $exe $options"
        $lines = & $exe @options
        if ($LASTEXITCODE -ne 0) { throw "$exe exited with $LASTEXITCODE" }
        $times = @()
        $size = $null
        foreach ($line in $lines) {
            if ($line -match 'MGFX benchmark: (\d+x\d+) fullscreen (\w+) ([\d.]+) FPS') {
                if ($size -and $size -ne $Matches[1]) { throw "$exe changed resolution" }
                $size = $Matches[1]
                if ($Matches[2] -ne $mode) { throw "$exe does not support $mode" }
                $times += 60.0 / [double]$Matches[3]
            }
        }
        if ($times.Count -ne $Samples) { throw "$exe returned $($times.Count) of $Samples samples" }
        [pscustomobject]@{
            Example = $example
            Mode = $mode
            Pixels = $size
            Frames = 60 * $Samples
            FPS = [math]::Round(60 * $Samples / ($times | Measure-Object -Sum).Sum, 2)
        }
    }
}
