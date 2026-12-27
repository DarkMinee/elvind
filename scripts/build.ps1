#Requires -Version 5.1
<#
.SYNOPSIS
  Builds Chromium from the checkout made by fetch-chromium.ps1.

.PARAMETER WorkDir
  Same folder given to fetch-chromium.ps1. Default: "elvind-build" next to this repository.

.PARAMETER Config
  Release (default): for development. Optimized, but with Chromium's internal
  checks (DCHECKs) on, which non-official builds enable by default: they catch
  mistakes early and make pages several times slower (Speedometer about 7x).
  Official: built like the public versions of Chrome and Brave (no DCHECKs,
  link-time optimization). Slower to build; use it for benchmarks.
  Beta: the build that is published, an official build with profile-guided
  optimization (PGO) from Google's published profiles, plus the installer
  (ADR 13). Downloads the profiles with fetch-pgo-profiles.ps1 and takes a
  few hours.
  Debug: for investigating problems.
#>
[CmdletBinding()]
param(
    [string]$WorkDir,
    [ValidateSet('Release', 'Official', 'Debug', 'Beta')]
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

if ($Config -eq 'Beta') {
    & (Join-Path $PSScriptRoot 'fetch-pgo-profiles.ps1') -WorkDir $WorkDir
    $gnArgs = @('is_official_build = true', 'is_debug = false',
        'is_component_build = false', 'chrome_pgo_phase = 2',
        'symbol_level = 0', 'blink_symbol_level = 0')
}
elseif ($Config -eq 'Release') {
    # Faster builds: no debug symbols, one big chrome.dll.
    $gnArgs = @('is_debug = false', 'is_component_build = false',
        'symbol_level = 0', 'blink_symbol_level = 0')
}
elseif ($Config -eq 'Official') {
    # As the public builds of Chrome, without profile-guided optimization
    # (only Beta uses the profiles, which are downloaded from Google).
    $gnArgs = @('is_official_build = true', 'is_debug = false',
        'is_component_build = false', 'chrome_pgo_phase = 0',
        'symbol_level = 0', 'blink_symbol_level = 0')
}
else {
    $gnArgs = @('is_debug = true', 'is_component_build = true', 'symbol_level = 1')
}
# De-Google (ADR 8), as in ungoogled-chromium's flags.gn. Safe Browsing stays
# on for now, and Widevine (DRM video and music) is kept.
$gnArgs += @(
    'disable_fieldtrial_testing_config = true',
    'enable_hangout_services_extension = false',
    'enable_remoting = false',
    'enable_reporting = false',
    'enable_widevine = true',
    'google_api_key = ""',
    'google_default_client_id = ""',
    'google_default_client_secret = ""',
    'use_official_google_api_keys = false',
    # H.264, AAC and (with a GPU that supports it) H.265, as in Chrome, Brave
    # and ungoogled-chromium for Windows.
    'proprietary_codecs = true',
    'ffmpeg_branding = "Chrome"'
)

$outDir = "out\$Config"

Push-Location $src
try {
    Write-Host "Configuring $outDir with: $($gnArgs -join '; ')"
    # Written to args.gn rather than passed with --args: no quoting problems.
    New-Item -ItemType Directory -Force $outDir | Out-Null
    $argsFile = Join-Path $outDir 'args.gn'
    $newArgs = ($gnArgs -join "`n") + "`n"
    if (-not (Test-Path $argsFile) -or (Get-Content -Raw $argsFile) -ne $newArgs) {
        [IO.File]::WriteAllText((Join-Path $src $argsFile), $newArgs)
    }
    gn gen $outDir
    if ($LASTEXITCODE -ne 0) { throw "gn gen failed ($LASTEXITCODE)" }

    Write-Host 'Building chrome (the first build takes hours)...'
    $targets = @('chrome')
    if ($Config -eq 'Beta') { $targets += 'mini_installer' }
    autoninja -C $outDir @targets
    if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
}
finally {
    Pop-Location
}

Write-Host ''
Write-Host "Done. Start the browser with: $src\$outDir\elvind.exe"
