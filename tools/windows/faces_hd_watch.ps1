# HD faces while the game runs: every minute, and once after it closes, the
# faces the texture dump caught and the faces-hd pack lacks go through
# tools\upscale_faces.py (Real-ESRGAN). The game re-reads the pack when it
# changes, so a face is HD from the next time the game loads it.
#
# Started by run.ps1 when PES_ESRGAN names realesrgan-ncnn-vulkan.exe; it reads
# PS3_MODS_DUMP and PS3_MODS_DIR from the environment run.ps1 sets up.
param([int]$Every = 60)
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$tool = Join-Path $root 'tools\upscale_faces.py'
$pack = Join-Path $env:PS3_MODS_DIR 'faces-hd'
$logf = Join-Path $root 'cache\faces-hd.log'

function Invoke-Faces {
    if (-not (Test-Path (Join-Path $env:PS3_MODS_DUMP 'textures.txt'))) { return }
    & python $tool --dump $env:PS3_MODS_DUMP --pack $pack --esrgan $env:PES_ESRGAN *>> $logf
}

# Wait for the game to start (the dump folder is made on its first upload).
$t0 = Get-Date
while (-not (Get-Process PES2013Recomp -ErrorAction SilentlyContinue)) {
    if (((Get-Date) - $t0).TotalSeconds -gt 120) { return }
    Start-Sleep 2
}
while (Get-Process PES2013Recomp -ErrorAction SilentlyContinue) {
    Start-Sleep $Every
    Invoke-Faces
}
Invoke-Faces
