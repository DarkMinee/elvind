#Requires -Version 5.1
<#
.SYNOPSIS
  Downloads the profile-guided optimization (PGO) profiles that Google
  publishes for this Chromium version: the one for the browser
  (chrome/build/win64.pgo.txt names it) and the ones for V8's built-in
  functions. Each file is checked against the MD5 Google Cloud Storage
  publishes for it. Used by build.ps1 -Config Beta (ADR 13).
#>
[CmdletBinding()]
param([string]$WorkDir)

$ErrorActionPreference = 'Stop'
# Without this, Windows PowerShell 5 downloads a hundred times slower.
$ProgressPreference = 'SilentlyContinue'
$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $WorkDir) { $WorkDir = Join-Path (Split-Path -Parent $repoRoot) 'elvind-build' }
$src = Join-Path $WorkDir 'chromium\src'

function Get-Checked([string]$Bucket, [string]$Object, [string]$Target) {
    $meta = Invoke-RestMethod ("https://storage.googleapis.com/storage/v1/b/$Bucket/o/" +
        [Uri]::EscapeDataString($Object))
    # The MD5 is of the stored bytes, which may be compressed: it is kept
    # next to the file to know it is already there.
    $mark = "$Target.md5"
    if ((Test-Path $Target) -and (Test-Path $mark) -and
        (Get-Content $mark -Raw).Trim() -eq $meta.md5Hash) { return }
    $tmp = "$Target.download"
    # With "Accept-Encoding: gzip" Cloud Storage sends the stored bytes,
    # compressed if they are stored so, which is what the MD5 is of; curl.exe
    # (part of Windows) leaves them as they are.
    & curl.exe -s -f -H 'Accept-Encoding: gzip' -o $tmp `
        ("https://storage.googleapis.com/storage/v1/b/$Bucket/o/" +
        [Uri]::EscapeDataString($Object) + '?alt=media')
    if ($LASTEXITCODE -ne 0) { throw "Download of $Object failed ($LASTEXITCODE)" }
    $got = [Convert]::ToBase64String([Security.Cryptography.MD5]::Create().ComputeHash(
        [IO.File]::ReadAllBytes($tmp)))
    if ($got -ne $meta.md5Hash) { Remove-Item $tmp; throw "Checksum mismatch for $Object" }
    if ($meta.contentEncoding -eq 'gzip') {
        $in = [IO.File]::OpenRead($tmp)
        $gz = New-Object IO.Compression.GZipStream($in, [IO.Compression.CompressionMode]::Decompress)
        $out = [IO.File]::Create($Target)
        $gz.CopyTo($out); $out.Close(); $gz.Close(); $in.Close()
        Remove-Item $tmp
    }
    else { Move-Item -Force $tmp $Target }
    Set-Content -NoNewline -Path $mark -Value $meta.md5Hash
    Write-Host "Downloaded $Object"
}

# The browser profile.
$name = (Get-Content (Join-Path $src 'chrome\build\win64.pgo.txt') -Raw).Trim()
$dir = Join-Path $src 'chrome\build\pgo_profiles'
New-Item -ItemType Directory -Force $dir | Out-Null
Get-Checked 'chromium-optimization-profiles' "pgo_profiles/$name" (Join-Path $dir $name)

# V8's built-in functions, by V8 version.
$h = Get-Content (Join-Path $src 'v8\include\v8-version.h') -Raw
$v = foreach ($k in 'MAJOR_VERSION', 'MINOR_VERSION', 'BUILD_NUMBER', 'PATCH_LEVEL') {
    [regex]::Match($h, "#define V8_$k (\d+)").Groups[1].Value }
$v8 = $v -join '.'
$v8dir = Join-Path $src 'v8\tools\builtins-pgo\profiles'
foreach ($f in 'meta.json', 'x64-rl.profile', 'x64.profile', 'x86-rl.profile', 'x86.profile') {
    Get-Checked 'chromium-v8-builtins-pgo' "by-version/$v8/$f" (Join-Path $v8dir $f)
}
