#Requires -Version 5.1
<#
.SYNOPSIS
  Turns the Chromium checkout into Elvind: applies patches/, copies the icons,
  renames the product in the string files.

.DESCRIPTION
  Run it after fetch-chromium.ps1 and before build.ps1, and again whenever
  patches/ or branding/ change. It first restores every Chromium file it
  changed last time, so running it twice gives the same result.

  Steps:
    1. the patches listed in patches/series, in order (git apply);
    2. the icon files listed in branding/chromium-files.txt;
    3. branding/rebrand.py: "Chromium" -> "Elvind" in the string files,
       keeping the translations.

.PARAMETER WorkDir
  Same folder given to fetch-chromium.ps1. Default: "elvind-build" next to this repository.

.PARAMETER Revert
  Only restore the Chromium files changed last time, and stop.
#>
[CmdletBinding()]
param(
    [string]$WorkDir,
    [switch]$Revert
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

# List of the Chromium files changed by the last run, relative to src.
$stateFile = Join-Path $src '.elvind-applied'

function Invoke-Git {
    git -C $src @args
    if ($LASTEXITCODE -ne 0) { throw "git $($args -join ' ') failed ($LASTEXITCODE)" }
}

# 1. Restore what the last run changed.
if (Test-Path $stateFile) {
    $previous = @(Get-Content $stateFile | Where-Object { $_ })
    if ($previous.Count -gt 0) {
        Write-Host "Restoring $($previous.Count) Chromium files changed last time..."
        # In batches, to stay under the Windows command line limit.
        for ($i = 0; $i -lt $previous.Count; $i += 100) {
            $batch = $previous[$i..([math]::Min($i + 99, $previous.Count - 1))]
            Invoke-Git checkout -- @batch
        }
    }
    Remove-Item $stateFile
}
if ($Revert) {
    Write-Host 'Chromium files restored.'
    return
}

$touched = New-Object System.Collections.Generic.List[string]

# Elvind's own code: browser/ is mirrored into the Chromium tree as src/elvind.
# A copy, not a link: Chromium's build tool (siso) does not follow junctions.
# Edit the files in browser/, never in src/elvind: this mirror overwrites them.
$mount = Join-Path $src 'elvind'
$browserDir = Join-Path $repoRoot 'browser'
$existing = Get-Item $mount -ErrorAction SilentlyContinue
if ($existing -and $existing.LinkType) {
    $existing.Delete()  # Left by an older version of this script.
}
robocopy $browserDir $mount /MIR /NJH /NJS /NFL /NDL /NP | Out-Null
# robocopy: exit codes below 8 mean success.
if ($LASTEXITCODE -ge 8) { throw "Copy of browser/ to $mount failed ($LASTEXITCODE)" }
Write-Host "Mirrored $browserDir -> $mount"

# 2. Patches, in the order given by patches/series.
$patchDir = Join-Path $repoRoot 'patches'
$series = Get-Content (Join-Path $patchDir 'series') |
    ForEach-Object { $_.Trim() } |
    Where-Object { $_ -and -not $_.StartsWith('#') }
foreach ($name in $series) {
    $patch = Join-Path $patchDir $name
    if (-not (Test-Path $patch)) { throw "Patch listed in series not found: $name" }
    Write-Host "Applying $name"
    foreach ($line in (git -C $src apply --numstat $patch)) {
        $touched.Add(($line -split "`t")[2])
    }
    # Record the files before applying, so a failed patch is restored next time.
    Set-Content -Path $stateFile -Value $touched -Encoding UTF8
    Invoke-Git apply --whitespace=nowarn $patch
}

# 3. Icons.
$brandingDir = Join-Path $repoRoot 'branding'
$copies = Get-Content (Join-Path $brandingDir 'chromium-files.txt') |
    ForEach-Object { $_.Trim() } |
    Where-Object { $_ -and -not $_.StartsWith('#') }
foreach ($line in $copies) {
    $from, $to = $line -split '\s+'
    $dest = Join-Path $src $to
    if (-not (Test-Path $dest)) { throw "Chromium file not found, check branding/chromium-files.txt: $to" }
    $touched.Add($to)
    Set-Content -Path $stateFile -Value $touched -Encoding UTF8
    Copy-Item -Force (Join-Path $brandingDir $from) $dest
    # Copy-Item keeps the source's date, which can be older than the build
    # outputs: the build would then not notice the change.
    (Get-Item $dest).LastWriteTime = Get-Date
}
Write-Host "Copied $($copies.Count) icon files"

# 4. Product name in the string files.
$listFile = Join-Path ([IO.Path]::GetTempPath()) 'elvind-rebrand.txt'
$env:PYTHONDONTWRITEBYTECODE = '1'
& (Join-Path $depotTools 'python3.bat') (Join-Path $brandingDir 'rebrand.py') $src $listFile
$rebrandExit = $LASTEXITCODE
if ($rebrandExit -eq 0) {
    $touched.AddRange([string[]]@(Get-Content $listFile | Where-Object { $_ }))
}
else {
    # Record whatever it changed, so the next run restores it.
    $touched.AddRange([string[]]@(git -C $src diff --name-only -- chrome/app components))
}
Remove-Item $listFile -ErrorAction SilentlyContinue
Set-Content -Path $stateFile -Value ($touched | Select-Object -Unique) -Encoding UTF8
if ($rebrandExit -ne 0) { throw "rebrand.py failed ($rebrandExit)" }

Write-Host ''
Write-Host "Elvind changes applied to $($touched.Count) Chromium files."
Write-Host 'Next step: .\scripts\build.ps1'
