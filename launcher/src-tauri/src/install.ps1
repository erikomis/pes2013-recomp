# "Install the game" on Windows: from the player's own files to a build Play can
# run. The Windows counterpart of install.zsh: the launcher (src-tauri/src/lib.rs,
# start_install) writes this script into its data folder and runs it there with
# Windows PowerShell, and reads the "==> <step>" lines for its progress bar. Each
# step skips what an earlier run already finished, so pressing Install again after
# a failure or a Cancel continues where it stopped.
#
# Inputs, all from the environment:
#   PES_DATA        the launcher's data folder (%LOCALAPPDATA%\pes13-recomp)
#   PES_STAGE       the port's sources bundled in the app (resources\port)
#   PES_ISO         the US disc image (BLUS31029); run.ps1 mounts it read-only
#   PES_PKG         the 01.04 update .pkg
#   PES_KEYS        the player's key file (self_keys.txt format); only handed to
#                   tools\decrypt_self.py, never copied or printed
#   PES_PACK        optional: the Data Pack 6 folder (linked) or .pkg (extracted)
#   PES_OPTIONFILE  optional: a folder of PS3 saves, installed as the profile
#   PES_SAVEKEYS    "Option File" by tools\install_savedata.py with this key file
#   PES_STEPS       the steps to run (default: all, in order)
#   JOBS            the lifter's parallel jobs
#
# Steps: sources toolkit venv game decrypt analyse lift spu build optionfile
#
# What it makes, all inside PES_DATA:
#   port\      the port (PES_ROOT for tools\windows\*.ps1): the sources, game\,
#              BLUS31029_DOWNLOAD (a junction or the extracted pack), and what
#              tools\windows\rebuild.ps1 writes (analysis\, recompiled\, port\spu,
#              build\); tools\windows\local.ps1 names the disc image
#   toolkit\   ps3recomp at e85647a3 + patches\ps3recomp-e85647a-pes13-windows.patch
#   venv\      Python 3.12 with the toolkit's requirements.txt and pycryptodome
#   vcpkg\     when install_deps.ps1 made one here
#   profiles\Option File\   when PES_OPTIONFILE is given
$ErrorActionPreference = 'Stop'
if (-not $env:PES_DATA -or -not $env:PES_STAGE) { Write-Output 'ERROR: PES_DATA and PES_STAGE are needed'; exit 1 }
$PORT = Join-Path $env:PES_DATA 'port'
$TK = Join-Path $env:PES_DATA 'toolkit'
$VENV = Join-Path $env:PES_DATA 'venv'
$PY = Join-Path $VENV 'Scripts\python.exe'
$env:PES_ROOT = $PORT
$env:PS3RECOMP_DIR = $TK
$env:PES_VENV = $VENV
$env:PY = $PY
$env:PYTHONUTF8 = '1'
if ($env:JOBS) { $env:LIFT_JOBS = $env:JOBS }
$steps = if ($env:PES_STEPS) { $env:PES_STEPS -split '\s+' } else { @('sources', 'toolkit', 'venv', 'game', 'decrypt', 'analyse', 'lift', 'spu', 'build', 'optionfile') }
function Want([string]$s) { return $steps -contains $s }
function Say([string]$s) { Write-Output "==> $s" }
function Fail([string]$s) { Write-Output "ERROR: $s"; exit 1 }
# a native program's output as text lines (PowerShell 5.1 would turn its stderr
# into error records); the exit code stays in $LASTEXITCODE
function Run {
    $exe = $args[0]; $rest = @($args | Select-Object -Skip 1)
    $eap = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    try { & $exe @rest 2>&1 | ForEach-Object { "$_" } } finally { $ErrorActionPreference = $eap }
}
function Mark([string]$s) { New-Item -ItemType Directory -Force "$PORT\cache" | Out-Null; Set-Content -Path "$PORT\cache\install.$s" -Value '' -Encoding ascii }
# a step rebuild.ps1 runs, skipped when its stamp is newer than game\EBOOT.elf
function DoneSinceElf([string]$s) {
    $m = "$PORT\cache\install.$s"; $e = "$PORT\game\EBOOT.elf"
    return (Test-Path $m) -and (Test-Path $e) -and ((Get-Item $m).LastWriteTimeUtc -gt (Get-Item $e).LastWriteTimeUtc)
}
# tools\windows\local.ps1 of the installed port: one $env:NAME line set (the rest kept)
function Set-Local([string]$name, [string]$value) {
    $f = "$PORT\tools\windows\local.ps1"
    $lines = @()
    if (Test-Path $f) { $lines = @(Get-Content $f | Where-Object { $_ -notmatch "^\s*\`$env:$name\s*=" }) }
    if (-not $lines) { $lines = @('# This installed port''s settings (written by the launcher''s Install the game).') }
    # every mark PowerShell ends a single-quoted string with, doubled: ' and the
    # typographic single quotes U+2018..U+201B (a path must not end the string).
    # Written as regex escapes: inside '...' those marks are quotes themselves,
    # and Windows PowerShell reads this BOM-less file in the ANSI code page.
    $lines += "`$env:$name = '$($value -replace "['\u2018-\u201B]", '$0$0')'"
    Set-Content -Path $f -Value $lines -Encoding utf8
}

if (Want 'sources') {
    Say 'sources'
    if (-not (Test-Path "$env:PES_STAGE\tools\windows\rebuild.ps1")) { Fail "the app carries no port sources ($env:PES_STAGE)" }
    New-Item -ItemType Directory -Force $PORT | Out-Null
    # the sources only: what earlier runs made (game\, build\, local.ps1, ...) stays
    Run robocopy $env:PES_STAGE $PORT /E /NFL /NDL /NJH /NJS /NP /R:1 /W:1 | Out-Null
    if ($LASTEXITCODE -ge 8) { Fail "could not copy the sources (robocopy $LASTEXITCODE)" }
    $info = (Get-Content "$PORT\BUILD_INFO.json" -Raw) -replace '\s', ''
    Write-Output "  $($info.Substring(0, [Math]::Min(120, $info.Length)))"
}

if (Want 'toolkit') {
    Say 'toolkit'
    & "$PORT\tools\windows\setup_toolkit.ps1" -Dest $TK
    if (-not (Test-Path "$TK\tools\ppu_lifter.py")) { Fail "the toolkit is not ready: $TK" }
    # a different toolkit (another base or patch) lifts differently: what earlier
    # runs made from game\EBOOT.elf is redone
    $sha = [Security.Cryptography.SHA256]::Create()
    $bytes = [IO.File]::ReadAllBytes("$PORT\tools\windows\setup_toolkit.ps1") + [IO.File]::ReadAllBytes("$PORT\patches\ps3recomp-e85647a-pes13-windows.patch")
    $tkid = -join ($sha.ComputeHash($bytes) | ForEach-Object { $_.ToString('x2') })
    $idf = "$PORT\cache\install.toolkit-id"
    $old = if (Test-Path $idf) { (Get-Content $idf -Raw).Trim() } else { '' }
    if ($old -ne $tkid) {
        if (Test-Path "$PORT\cache\install.lift") { Write-Output '  new toolkit: the analysis, the lift and the SPU images are redone' }
        Remove-Item -ErrorAction SilentlyContinue "$PORT\cache\install.analyse", "$PORT\cache\install.lift", "$PORT\cache\install.spu"
        New-Item -ItemType Directory -Force "$PORT\cache" | Out-Null
        Set-Content -Path $idf -Value $tkid -Encoding ascii
    }
}

if (Want 'venv') {
    Say 'venv'
    if (-not (Test-Path "$VENV\.pes-ready")) {
        if (Test-Path $VENV) { Remove-Item -Recurse -Force $VENV }
        $pyl = Get-Command py -ErrorAction SilentlyContinue
        if ($pyl) { Run py -3.12 -m venv $VENV } else { Run python -m venv $VENV }
        if (-not (Test-Path $PY)) { Fail 'Python 3.12 is missing (tools\windows\install_deps.ps1 installs it)' }
        Run $PY -m pip install --quiet --disable-pip-version-check -r "$TK\requirements.txt" pycryptodome
        if ($LASTEXITCODE) { Fail 'could not install the Python packages (they come from the internet)' }
        Set-Content -Path "$VENV\.pes-ready" -Value '' -Encoding ascii
    }
    Run $PY -c 'import Crypto, capstone' | Out-Null
    if ($LASTEXITCODE) { Fail "the Python environment is incomplete: $VENV" }
}

if (Want 'game') {
    Say 'game'
    $G = "$PORT\game"
    New-Item -ItemType Directory -Force $G | Out-Null
    $newer = $env:PES_PKG -and (Test-Path "$G\EBOOT.BIN") -and (Test-Path $env:PES_PKG) -and ((Get-Item $env:PES_PKG).LastWriteTimeUtc -gt (Get-Item "$G\EBOOT.BIN").LastWriteTimeUtc)
    if (-not (Test-Path "$G\EBOOT.BIN") -or $newer) {
        if (-not $env:PES_PKG -or -not (Test-Path $env:PES_PKG)) { Fail 'the 01.04 update .pkg was not given or is not there' }
        $tmp = "$PORT\cache\pkg.partial"
        if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
        New-Item -ItemType Directory -Force $tmp | Out-Null
        Run $PY -I "$TK\tools\pkg_extract.py" $env:PES_PKG $tmp
        if ($LASTEXITCODE) { Fail 'could not extract the update .pkg' }
        if (-not (Test-Path "$tmp\USRDIR\EBOOT.BIN")) { Fail 'that .pkg has no USRDIR\EBOOT.BIN: it is not the game''s update' }
        $check = "$PORT\cache\sfo_check.py"
        Set-Content -Path $check -Encoding ascii -Value @'
import struct, sys
d = open(sys.argv[1], 'rb').read()
kt, dt, n = struct.unpack('<III', d[8:20])
v = {}
for i in range(n):
    ko, fmt, ln, mx, off = struct.unpack('<HHIII', d[20 + 16 * i:36 + 16 * i])
    k = d[kt + ko:d.index(b'\0', kt + ko)].decode()
    v[k] = d[dt + off:dt + off + ln].rstrip(b'\0').decode('utf-8', 'replace') if fmt != 0x404 else ''
print('  update:', v.get('TITLE_ID'), v.get('APP_VER'), v.get('TITLE'))
sys.exit(0 if v.get('TITLE_ID') == 'BLUS31029' and v.get('APP_VER') == '01.04' else 1)
'@
        Run $PY -I $check "$tmp\PARAM.SFO"
        if ($LASTEXITCODE) { Fail 'that .pkg is not the BLUS31029 01.04 update' }
        foreach ($f in 'PARAM.SFO', 'ICON0.PNG', 'PS3LOGO.DAT') { if (Test-Path "$tmp\$f") { Copy-Item -Force "$tmp\$f" "$G\$f" } }
        # a new EBOOT.BIN: the decrypted one and everything made from it are stale
        Remove-Item -ErrorAction SilentlyContinue "$G\EBOOT.elf"
        Move-Item -Force "$tmp\USRDIR\EBOOT.BIN" "$G\EBOOT.BIN"
        Remove-Item -Recurse -Force $tmp
    }
    Write-Output "  game\EBOOT.BIN: $((Get-FileHash "$G\EBOOT.BIN" -Algorithm SHA256).Hash.Substring(0, 16).ToLower())"
    if ($env:PES_ISO) {
        if (-not (Test-Path $env:PES_ISO)) { Fail "the disc image is not there: $env:PES_ISO" }
        # run.ps1 mounts PES_ISO read-only on Play
        Set-Local 'PES_ISO' $env:PES_ISO
        Write-Output "  disc image -> $env:PES_ISO"
    }
    if ($env:PES_PACK) {
        $P = "$PORT\BLUS31029_DOWNLOAD"
        if (Test-Path $env:PES_PACK -PathType Container) {
            if (-not (Test-Path "$env:PES_PACK\USRDIR")) { Fail "the data pack folder has no USRDIR: $env:PES_PACK" }
            if (Test-Path $P) {
                $it = Get-Item $P -Force
                if (-not ($it.Attributes -band [IO.FileAttributes]::ReparsePoint)) { Fail "$P is already a folder: remove it to link another pack" }
                $it.Delete()
            }
            # a junction: no administrator needed, and run.ps1 links it into the VFS
            New-Item -ItemType Junction -Path $P -Target $env:PES_PACK | Out-Null
            Write-Output "  data pack -> $env:PES_PACK"
        } elseif (-not (Test-Path "$P\USRDIR") -or ((Get-Item $env:PES_PACK).LastWriteTimeUtc -gt (Get-Item "$P\USRDIR").LastWriteTimeUtc)) {
            $tmp = "$PORT\cache\pack.partial"
            if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
            New-Item -ItemType Directory -Force $tmp | Out-Null
            Run $PY -I "$TK\tools\pkg_extract.py" $env:PES_PACK $tmp
            if ($LASTEXITCODE) { Fail 'could not extract the data pack .pkg' }
            if (-not (Test-Path "$tmp\USRDIR")) { Fail 'that .pkg has no USRDIR: it is not a data pack' }
            if (Test-Path $P) {
                $it = Get-Item $P -Force
                if ($it.Attributes -band [IO.FileAttributes]::ReparsePoint) { $it.Delete() } else { Remove-Item -Recurse -Force $P }
            }
            Move-Item $tmp $P
            Write-Output "  data pack extracted into $P"
        }
    }
}

foreach ($s in 'decrypt', 'analyse', 'lift', 'spu', 'build') {
    if (-not (Want $s)) { continue }
    if ($s -ne 'decrypt' -and $s -ne 'build' -and (DoneSinceElf $s)) {
        Say $s; Write-Output '  done by an earlier run'; continue
    }
    # rebuild.ps1 prints its own "==> <step>"
    & "$PORT\tools\windows\rebuild.ps1" $s
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    if ($s -ne 'decrypt') { Mark $s }
}

if ((Want 'optionfile') -and $env:PES_OPTIONFILE) {
    Say 'optionfile'
    $name = 'Option File'
    $dst = Join-Path $env:PES_DATA "profiles\$name"
    if (Test-Path $dst) {
        Write-Output "  the profile ""$name"" already exists: left as it is"
    } else {
        if (-not $env:PES_SAVEKEYS -or -not (Test-Path $env:PES_SAVEKEYS)) { Fail 'the Option File needs its key file (savedata_keys.txt)' }
        $stage = Join-Path $env:PES_DATA "profiles\.$name.partial"
        if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
        New-Item -ItemType Directory -Force "$stage\dev_hdd0\home\00000001\savedata" | Out-Null
        Run $PY -I "$PORT\tools\install_savedata.py" $env:PES_OPTIONFILE "$stage\dev_hdd0\home\00000001\savedata" --keys $env:PES_SAVEKEYS
        if ($LASTEXITCODE) { Remove-Item -Recurse -Force $stage; Fail 'could not install the Option File' }
        Move-Item $stage $dst
    }
}
Say 'done'
