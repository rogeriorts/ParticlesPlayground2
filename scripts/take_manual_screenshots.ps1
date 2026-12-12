# Makes the pictures of the ParticlesPlayground2 window used in docs/user_manual.md.
#
# Run it after changing the window, so the manual shows the window as it is:
#   powershell -ExecutionPolicy Bypass -File scripts\take_manual_screenshots.ps1
#
# It copies examples\03_dam_break_3d.json to tmp\ (ignored by git) and runs
#   ppg_gui.exe --manual-screenshots docs\images tmp\03_dam_break_3d.json
# Then, for the picture of a geometry (the dam break has none), it does the same with
# examples\05_open_box.json and keeps only ui_geometry.png.
# The window selects the tree items itself and draws itself into the PNG files, then quits.
# No mouse clicks, key presses or screen captures are used: other windows on the screen can
# never be clicked or end up in the pictures, and you can keep working while it runs.
param(
    [string]$Preset = "release"
)
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$exe = Join-Path $root "build\$Preset\src\gui\ppg_gui.exe"
$images = Join-Path $root "docs\images"
if (-not (Test-Path $exe)) { throw "Build first: $exe not found" }
New-Item -ItemType Directory -Force $images | Out-Null

# Work on a copy, so examples\ can never be saved over
$tmp = Join-Path $root "tmp"
New-Item -ItemType Directory -Force $tmp | Out-Null
$example = Join-Path $tmp "03_dam_break_3d.json"
Copy-Item (Join-Path $root "examples\03_dam_break_3d.json") $example -Force

$process = Start-Process $exe -ArgumentList "--manual-screenshots", "`"$images`"", "`"$example`"" `
    -PassThru -Wait
if ($process.ExitCode -ne 0) { throw "ppg_gui could not save the pictures (exit code $($process.ExitCode))" }
$box = Join-Path $tmp "05_open_box.json"
Copy-Item (Join-Path $root "examples\05_open_box.json") $box -Force
Copy-Item (Join-Path $root "examples\open_box.stl") (Join-Path $tmp "open_box.stl") -Force
$boxImages = Join-Path $tmp "screenshots_open_box"
New-Item -ItemType Directory -Force $boxImages | Out-Null
$process = Start-Process $exe -ArgumentList "--manual-screenshots", "`"$boxImages`"", "`"$box`"" `
    -PassThru -Wait
if ($process.ExitCode -ne 0) { throw "ppg_gui could not save the geometry picture (exit code $($process.ExitCode))" }
Copy-Item (Join-Path $boxImages "ui_geometry.png") (Join-Path $images "ui_geometry.png") -Force

Get-ChildItem $images -Filter "ui_*.png" | ForEach-Object { Write-Host "saved docs\images\$($_.Name)" }
