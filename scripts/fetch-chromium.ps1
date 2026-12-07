#Requires -Version 5.1
<#
.SYNOPSIS
  Downloads depot_tools and the Chromium source at the version pinned in CHROMIUM_VERSION.

.DESCRIPTION
  Phase 1 of Elvind: get an unmodified Chromium checkout that builds on Windows.
  The download is tens of GB and can take hours. Keep the PC awake while it runs.

.PARAMETER WorkDir
  Folder that will hold depot_tools and the Chromium checkout.
  Default: an "elvind-build" folder next to this repository.
#>
[CmdletBinding()]
param(
    [string]$WorkDir
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $WorkDir) {
    $WorkDir = Join-Path (Split-Path -Parent $repoRoot) 'elvind-build'
}

$version = (Get-Content -Raw (Join-Path $repoRoot 'CHROMIUM_VERSION')).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+\.\d+$') {
    throw "CHROMIUM_VERSION is not a valid version: '$version'"
}

New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null
$WorkDir = (Resolve-Path $WorkDir).Path

# Chromium needs at least 100 GB free on an NTFS drive.
$drive = (Get-Item $WorkDir).PSDrive
$freeGB = [math]::Floor($drive.Free / 1GB)
if ($freeGB -lt 100) {
    throw "Only $freeGB GB free on drive $($drive.Name):. Chromium needs at least 100 GB."
}

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw 'git was not found. Install Git for Windows, then run this script again.'
}

# Git settings recommended by the Chromium Windows build instructions.
Write-Host 'Applying the git settings recommended by Chromium (global git config)...'
git config --global core.autocrlf false
git config --global core.filemode false
git config --global core.preloadindex true
git config --global core.fscache true
git config --global branch.autosetuprebase always

# depot_tools: Google's tools to fetch and build Chromium.
$depotTools = Join-Path $WorkDir 'depot_tools'
if (-not (Test-Path $depotTools)) {
    Write-Host 'Downloading depot_tools...'
    git clone https://chromium.googlesource.com/chromium/tools/depot_tools.git $depotTools
    if ($LASTEXITCODE -ne 0) { throw "git clone of depot_tools failed ($LASTEXITCODE)" }
}
$env:PATH = "$depotTools;$env:PATH"
# Use the locally installed Visual Studio instead of Google's internal toolchain.
$env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'

# A .gclient file pinned to the Chromium release tag.
$chromiumDir = Join-Path $WorkDir 'chromium'
New-Item -ItemType Directory -Force -Path $chromiumDir | Out-Null
$gclientConfig = @"
solutions = [
  {
    "name": "src",
    "url": "https://chromium.googlesource.com/chromium/src.git@refs/tags/$version",
    "managed": False,
    "custom_deps": {},
    "custom_vars": {},
  },
]
"@
Set-Content -Path (Join-Path $chromiumDir '.gclient') -Value $gclientConfig -Encoding ASCII

Push-Location $chromiumDir
try {
    Write-Host "Downloading Chromium $version (this takes hours)..."
    gclient sync --no-history --nohooks
    if ($LASTEXITCODE -ne 0) { throw "gclient sync failed ($LASTEXITCODE)" }

    Write-Host 'Running Chromium hooks...'
    gclient runhooks
    if ($LASTEXITCODE -ne 0) { throw "gclient runhooks failed ($LASTEXITCODE)" }
}
finally {
    Pop-Location
}

Write-Host ''
Write-Host "Chromium $version is ready in $chromiumDir\src"
Write-Host 'Next step: .\scripts\build.ps1'
