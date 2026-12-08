#Requires -Version 5.1
<#
.SYNOPSIS
  Builds Chromium from the checkout made by fetch-chromium.ps1.

.PARAMETER WorkDir
  Same folder given to fetch-chromium.ps1. Default: "elvind-build" next to this repository.

.PARAMETER Config
  Release (default, faster browser, smaller output) or Debug (for investigating problems).
#>
[CmdletBinding()]
param(
    [string]$WorkDir,
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release'
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $WorkDir) {
    $WorkDir = Join-Path (Split-Path -Parent $repoRoot) 'elvind-build'
}

$depotTools = Join-Path $WorkDir 'depot_tools'
$src = Join-Path $WorkDir 'chromium\src'
if (-not (Test-Path $src)) {
    throw "Chromium source not found in $src. Run .\scripts\fetch-chromium.ps1 first."
}

$env:PATH = "$depotTools;$env:PATH"
# Local Visual Studio and Windows SDK, also when installed outside C:.
. (Join-Path $PSScriptRoot 'toolchain.ps1')

if ($Config -eq 'Release') {
    # Faster builds: no debug symbols, one big chrome.dll.
    $gnArgs = 'is_debug=false is_component_build=false symbol_level=0 blink_symbol_level=0'
}
else {
    $gnArgs = 'is_debug=true is_component_build=true symbol_level=1'
}

$outDir = "out\$Config"

Push-Location $src
try {
    Write-Host "Configuring $outDir with: $gnArgs"
    gn gen $outDir "--args=$gnArgs"
    if ($LASTEXITCODE -ne 0) { throw "gn gen failed ($LASTEXITCODE)" }

    Write-Host 'Building chrome (the first build takes hours)...'
    autoninja -C $outDir chrome
    if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
}
finally {
    Pop-Location
}

Write-Host ''
Write-Host "Done. Start the browser with: $src\$outDir\chrome.exe"
