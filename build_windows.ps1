# Build Ikari Warriors for the Mega Drive on Windows 10 / 11, natively (no WSL, no Docker, no compiler).
# Works with Windows PowerShell 5.1 (the one that comes with Windows 10) and with PowerShell 7.
#
#   powershell -ExecutionPolicy Bypass -File .\build_windows.ps1 -Disk "YOUR_DISK.adf" [-Arcade ikari.zip] [-Sega "Altered Beast (USA, Europe).zip"] [-Out ikari.md] [-MdPlus] [-Mame "C:\MAME\mame.exe"]
#
# What it does: finds Python 3 and a Java JDK (offers to install them with winget if they are missing), makes a Python
# environment in .venv with numpy, scipy and pillow, builds the ROM, and prints the
# file sizes and the ROM's MD5. Run it again any time; finished setup steps are skipped.
# -ExecutionPolicy Bypass only lets this one script run on a default Windows; it changes nothing permanently.
param(
    [Parameter(Mandatory = $true)][string]$Disk,
    [string]$Arcade,
    [string]$Sega,
    [string]$Out = 'ikari.md',
    [switch]$Unlimited,
    [switch]$MdPlus,
    [string]$Mame
)

# Native programs write progress to stderr; with 'Stop' Windows PowerShell 5.1 would treat that as an error. Check exit codes ourselves.
$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
if (-not $here) { $here = (Get-Location).Path }

function Fail([string]$msg) {
    Write-Host ''
    Write-Host ('ERROR: ' + $msg) -ForegroundColor Red
    exit 1
}

function Full([string]$p, [string]$what) {
    if (-not (Test-Path -LiteralPath $p)) { Fail ($what + ' not found: ' + $p) }
    return (Resolve-Path -LiteralPath $p).Path
}

function Refresh-Path {
    $m = [Environment]::GetEnvironmentVariable('Path', 'Machine')
    $u = [Environment]::GetEnvironmentVariable('Path', 'User')
    $env:Path = $m + ';' + $u
}

function Test-Python([string]$exe, [string[]]$extra) {
    # Returns the real interpreter path if this program is a working Python 3, else $null.
    try {
        $r = & $exe @extra -c "import sys; print(sys.executable if sys.version_info[0] == 3 else '')" 2>$null
    } catch { return $null }
    if ($LASTEXITCODE -eq 0 -and $r) {
        $p = ([string]($r | Select-Object -First 1)).Trim()
        if ($p -and (Test-Path -LiteralPath $p)) { return $p }
    }
    return $null
}

function Find-Python {
    # Every python / py on the PATH (not just the first: the Microsoft Store stub in WindowsApps often comes first and does not count),
    # then the usual install folders.
    $cands = @()
    foreach ($n in @('py', 'python', 'python3')) {
        foreach ($c in @(Get-Command $n -All -ErrorAction SilentlyContinue)) {
            if ($c.CommandType -ne 'Application') { continue }
            if ($c.Source -like '*\WindowsApps\*') { continue }
            $e = @(); if ($n -eq 'py') { $e = @('-3') }
            $cands += ,@($c.Source, $e)
        }
    }
    foreach ($root in @((Join-Path $env:LOCALAPPDATA 'Programs\Python'), $env:ProgramFiles, (Join-Path $env:LOCALAPPDATA 'Programs'))) {
        if (-not $root -or -not (Test-Path -LiteralPath $root)) { continue }
        foreach ($d in @(Get-ChildItem -LiteralPath $root -Directory -Filter 'Python3*' -ErrorAction SilentlyContinue | Sort-Object Name -Descending)) {
            $exe = Join-Path $d.FullName 'python.exe'
            if (Test-Path -LiteralPath $exe) { $cands += ,@($exe, @()) }
        }
    }
    foreach ($c in $cands) {
        $p = Test-Python $c[0] $c[1]
        if ($p) { return $p }
    }
    return $null
}

function Find-Javac {
    $c = Get-Command javac -ErrorAction SilentlyContinue
    if ($c) { return $c.Source }
    $roots = @($env:JAVA_HOME, (Join-Path $env:ProgramFiles 'Eclipse Adoptium'), (Join-Path $env:ProgramFiles 'Java'),
               (Join-Path $env:ProgramFiles 'Microsoft'), (Join-Path $env:ProgramFiles 'Zulu'), (Join-Path $env:ProgramFiles 'Amazon Corretto'))
    foreach ($r in $roots) {
        if (-not $r -or -not (Test-Path -LiteralPath $r)) { continue }
        $hit = Get-ChildItem -LiteralPath $r -Recurse -Depth 3 -Filter javac.exe -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    return $null
}

function Offer-Install([string]$name, [string]$wingetId) {
    $w = Get-Command winget -ErrorAction SilentlyContinue
    if (-not $w) { return $false }
    $a = Read-Host ($name + ' is missing. Install it now with winget (id ' + $wingetId + ')? [y/n]')
    if ($a -notmatch '^[yY]') { return $false }
    & winget install -e --id $wingetId --accept-package-agreements --accept-source-agreements
    Refresh-Path
    return $true
}

# ---- the files you gave (made absolute before we change folder)
$diskP = Full $Disk 'disk image'
$arcP = $null; if ($Arcade) { $arcP = Full $Arcade 'arcade file' }
$segP = $null; if ($Sega) { $segP = Full $Sega 'Sega ROM' }
if (-not (Test-Path -LiteralPath (Join-Path $here 'byo\build_ikari.py'))) { Fail 'byo\build_ikari.py is not next to this script: run it from the unzipped release folder.' }
if (-not (Test-Path -LiteralPath (Join-Path $here 'engine\ikari_engine.bin'))) { Fail 'engine\ikari_engine.bin is missing: the release folder is incomplete.' }
if ([System.IO.Path]::IsPathRooted($Out)) { $outP = $Out } else { $outP = Join-Path (Get-Location).Path $Out }
Set-Location -LiteralPath $here

# ---- Python
$py = Find-Python
if (-not $py) {
    if (Offer-Install 'Python 3' 'Python.Python.3.12') { $py = Find-Python }
}
if (-not $py) { Fail 'Python 3 was not found. Install it from https://www.python.org/downloads/ (tick "Add python.exe to PATH"), open a new PowerShell window and run this again.' }
Write-Host ('Python: ' + $py)

# ---- Java (a JDK: javac is needed to compile the tune tool wrapper)
$javac = Find-Javac
if (-not $javac) {
    if (Offer-Install 'A Java JDK' 'EclipseAdoptium.Temurin.21.JDK') { $javac = Find-Javac }
}
if (-not $javac) { Fail 'A Java JDK (javac) was not found. Install one (for example Eclipse Temurin 21 from https://adoptium.net/), open a new PowerShell window and run this again.' }
$env:Path = (Split-Path -Parent $javac) + ';' + $env:Path
Write-Host ('Java:   ' + $javac)

# ---- Python environment
$venvPy = Join-Path $here '.venv\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $venvPy)) {
    Write-Host 'making the Python environment (.venv) ...'
    & $py -m venv (Join-Path $here '.venv')
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $venvPy)) { Fail 'could not make the Python environment (python -m venv failed).' }
}
& $venvPy -c "import numpy, scipy, PIL" 2>$null
if ($LASTEXITCODE -ne 0) {
    Write-Host 'installing numpy, scipy and pillow (a few minutes the first time) ...'
    & $venvPy -m pip install --disable-pip-version-check -q -r (Join-Path $here 'requirements.txt')
    if ($LASTEXITCODE -ne 0) { Fail 'pip could not install numpy, scipy and pillow (is the computer online?).' }
}

# ---- build
$buildArgs = @((Join-Path $here 'byo\build_ikari.py'), $diskP, '--out', $outP)
if ($arcP) { $buildArgs += @('--arcade', $arcP) }
if ($segP) { $buildArgs += @('--sega', $segP) }
if ($Unlimited) { $buildArgs += '--unlimited' }
if ($MdPlus) {
    if (-not $arcP -or $arcP -notmatch '\.zip$') { Fail '-MdPlus needs -Arcade ikari.zip (the arcade music comes from your own ROM set).' }
    $mameExe = $null
    if ($Mame) { $mameExe = Full $Mame 'MAME' }
    else {
        $c = Get-Command mame -ErrorAction SilentlyContinue
        if ($c) { $mameExe = $c.Source }
        else {
            foreach ($d in @('C:\MAME\mame.exe', (Join-Path $env:ProgramFiles 'MAME\mame.exe'), (Join-Path $here 'mame\mame.exe'))) {
                if (Test-Path -LiteralPath $d) { $mameExe = $d; break }
            }
        }
    }
    if (-not $mameExe) { Fail '-MdPlus needs MAME. Download it from https://www.mamedev.org/ (the Windows package unpacks itself to a folder), then run this again with -Mame "C:\path\to\mame.exe".' }
    $buildArgs += @('--mdplus', '--mame', $mameExe)
}
Write-Host ''
$env:IKARI_WRAPPED = '1'
& $venvPy @buildArgs
if ($LASTEXITCODE -ne 0) { Fail 'the build failed (see the messages above).' }

# ---- result
Write-Host '---'
$dir = Split-Path -Parent $outP
$files = @(Get-Item -LiteralPath $outP)
$files += @(Get-ChildItem -Path (Join-Path $dir 'ikari_mdplus_0*.wav') -ErrorAction SilentlyContinue)
$files += @(Get-ChildItem -Path (Join-Path $dir (([System.IO.Path]::GetFileNameWithoutExtension($outP)) + '.cue')) -ErrorAction SilentlyContinue)
$files | Sort-Object Name | Select-Object Name, Length | Format-Table -AutoSize
$md5 = [System.Security.Cryptography.MD5]::Create()
$fs = [System.IO.File]::OpenRead($outP)
try { $hash = ([BitConverter]::ToString($md5.ComputeHash($fs))).Replace('-', '').ToLower() } finally { $fs.Close() }
Write-Host ('ROM MD5: ' + $hash)
Write-Host ('The folder ' + (Join-Path (Get-Location).Path 'ikari_work') + ' holds data extracted from your disk: do not publish it.')
if ($MdPlus) { Write-Host 'Keep the ROM, the .cue file and the five .wav files together in the same folder.' }
