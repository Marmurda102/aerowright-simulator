# Pictures of every preset in the wind tunnel, for looking over after a change
# to the physics or the tunnel. Run from anywhere, after a release build:
#   powershell -ExecutionPolicy Bypass -File tools/check-presets.ps1
# Writes build/preset-check/sheet1.png and sheet2.png (12 presets on each).
# -Extra passes more options on, such as -Extra "--airframe-view 0" (side view) or -Extra "--angle 18".
param([string]$Extra = "", [int]$Frames = 24)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$root = Split-Path $PSScriptRoot -Parent
$exe = Join-Path $root "build\release\Aerowright.exe"
$out = Join-Path $root "build\preset-check"
New-Item -ItemType Directory -Force $out | Out-Null

# The presets' names, in order.
$source = Get-Content (Join-Path $root "src\app\Project.cpp") -Raw -Encoding UTF8
$names = @([regex]::Matches($source, '\{"([^"]+)", "[^"]*", DesignKind::Air') | ForEach-Object { $_.Groups[1].Value })

$cellW = 580; $cellH = 385; $perSheet = 12; $failed = @()
$font = New-Object System.Drawing.Font("Segoe UI", 11)
for ($first = 0; $first -lt $names.Count; $first += $perSheet) {
    $sheet = New-Object System.Drawing.Bitmap(($cellW * 3), ($cellH * 4))
    $g = [System.Drawing.Graphics]::FromImage($sheet)
    $g.InterpolationMode = "HighQualityBicubic"
    $g.Clear([System.Drawing.Color]::White)
    for ($i = $first; $i -lt [Math]::Min($first + $perSheet, $names.Count); $i++) {
        $png = Join-Path $out "$i.png"
        if (Test-Path $png) { Remove-Item $png }
        # Planes get their suggested wing (presets that are already a wing ignore it).
        $options = "--screenshot `"$png`" --fresh-layout --size 1280x720 --frames $Frames --template-wing $i --panel `"Wind Tunnel`" $Extra"
        $p = Start-Process $exe $options -PassThru -WindowStyle Hidden
        $null = $p.Handle  # (so its exit code can be read)
        if (-not $p.WaitForExit(30000)) { $p.Kill(); $p.WaitForExit() }
        $x = (($i - $first) % 3) * $cellW; $y = [Math]::Floor(($i - $first) / 3) * $cellH
        $g.DrawString("$i  $($names[$i])", $font, [System.Drawing.Brushes]::Black, $x + 4, $y + 1)
        if ($p.ExitCode -ne 0 -or -not (Test-Path $png)) { $failed += $names[$i]; continue }
        $shot = [System.Drawing.Image]::FromFile($png)
        $g.DrawImage($shot, (New-Object System.Drawing.Rectangle($x, ($y + 22), ($cellW - 4), 360)),
                     (New-Object System.Drawing.Rectangle(368, 62, 1010, 627)), "Pixel")
        $shot.Dispose()
    }
    $sheet.Save((Join-Path $out "sheet$([Math]::Floor($first / $perSheet) + 1).png"))
    $g.Dispose(); $sheet.Dispose()
}
Write-Output "$($names.Count) presets, $($failed.Count) failed. $($failed -join ', ')"
if ($failed.Count -gt 0) { exit 1 }
