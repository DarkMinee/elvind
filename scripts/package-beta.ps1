#Requires -Version 5.1
<#
.SYNOPSIS
  Prepares the files of a GitHub release from the Beta build (ADR 13):
  Elvind_<version>_installer.exe and Elvind_<version>_installer.exe.sha256,
  in the "dist" folder next to the Chromium checkout. The updater looks for
  these two names in each release.

.PARAMETER WorkDir
  Same folder given to fetch-chromium.ps1. Default: "elvind-build" next to this repository.
#>
[CmdletBinding()]
param([string]$WorkDir)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $WorkDir) { $WorkDir = Join-Path (Split-Path -Parent $repoRoot) 'elvind-build' }
$src = Join-Path $WorkDir 'chromium\src'

$installer = Join-Path $src 'out\Beta\mini_installer.exe'
if (-not (Test-Path $installer)) {
    throw "$installer not found. Run .\scripts\build.ps1 -Config Beta first."
}

$v = @{}
foreach ($line in Get-Content (Join-Path $src 'chrome\VERSION')) {
    $k, $val = $line -split '=', 2
    $v[$k] = $val
}
$version = "$($v.MAJOR).$($v.MINOR).$($v.BUILD).$($v.PATCH)"

$dist = Join-Path $WorkDir 'dist'
New-Item -ItemType Directory -Force $dist | Out-Null
$name = "Elvind_${version}_installer.exe"
$target = Join-Path $dist $name
Copy-Item -Force $installer $target
$hash = (Get-FileHash -Algorithm SHA256 $target).Hash.ToLowerInvariant()
# The format of sha256sum: "<hash>  <file name>".
[IO.File]::WriteAllText("$target.sha256", "$hash  $name`n")

Write-Host "Release v$version ready in ${dist}:"
Write-Host "  $name ($([math]::Round((Get-Item $target).Length / 1MB)) MB)"
Write-Host "  $name.sha256"
