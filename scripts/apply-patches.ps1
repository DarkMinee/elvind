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
    1. the patches listed in patches/series, in order (git apply):
       ungoogled-chromium's first, then Elvind's;
       then scripts/fetch-rust-crates.py: the Rust crates of rust-crates.txt
       (ad blocker, ADR 9), downloaded once and checked by their sha256;
       then scripts/fetch-ublock-resources.py: the scriptlets and redirect
       resources of the uBlock Origin release in ublock-origin.txt;
    2. the icon files listed in branding/chromium-files.txt;
    3. branding/rebrand.py: "Chromium" -> "Elvind" in the string files,
       keeping the translations;
    4. scripts/substitute-domains.py: the Google domains in the sources are
       rewritten (as in ungoogled-chromium), except in the files of
       patches/domain-substitution-keep.list. The ~17,000 files it changes
       are not restored on every run (that would rebuild all of Chromium):
       only those that patches or rebrand.py change again.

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
# Files rewritten by the domain substitution (step 4), kept between runs.
$domainsStateFile = Join-Path $src '.elvind-domains'
$python = Join-Path $depotTools 'python3.bat'
$env:PYTHONDONTWRITEBYTECODE = '1'
$patchDir = Join-Path $repoRoot 'patches'

function Invoke-Git {
    git -C $src @args
    if ($LASTEXITCODE -ne 0) { throw "git $($args -join ' ') failed ($LASTEXITCODE)" }
}

$series = Get-Content (Join-Path $patchDir 'series') |
    ForEach-Object { $_.Trim() } |
    Where-Object { $_ -and -not $_.StartsWith('#') }

if ($Revert) {
    & $python (Join-Path $PSScriptRoot 'substitute-domains.py') --revert $src $domainsStateFile
    if ($LASTEXITCODE -ne 0) { throw "substitute-domains.py --revert failed ($LASTEXITCODE)" }
}

# 1. Restore what the last run changed, and the files the patches change now
# (they may hold domains substituted by an earlier run).
# The state file lists changed files; files created by a patch start with
# "new:" and are deleted instead.
function Get-PatchFiles([string]$patch) {
    $created = @(git -C $src apply --summary $patch |
        Where-Object { $_ -match '^\s*create (?:mode \d+ )?(.+)$' } |
        ForEach-Object { $Matches[1].Trim() })
    foreach ($line in (git -C $src apply --numstat $patch)) {
        $f = ($line -split "`t")[2]
        if ($created -contains $f) { "new:$f" } else { $f }
    }
}

$restore = New-Object System.Collections.Generic.HashSet[string]
$delete = New-Object System.Collections.Generic.HashSet[string]
$entries = @()
if (Test-Path $stateFile) { $entries += @(Get-Content $stateFile | Where-Object { $_ }) }
if (-not $Revert) {
    foreach ($name in $series) {
        $patch = Join-Path $patchDir $name
        if (-not (Test-Path $patch)) { throw "Patch listed in series not found: $name" }
        $entries += @(Get-PatchFiles $patch)
    }
}
foreach ($e in $entries) {
    if ($e.StartsWith('new:')) { [void]$delete.Add($e.Substring(4)) }
    else { [void]$restore.Add($e) }
}
# A file a patch creates is deleted, never restored (git has no copy of it),
# even when the state file also lists it as changed.
foreach ($f in $delete) { [void]$restore.Remove($f) }

# What every file looks like now. At the end a file that comes out identical
# gets its old date back: restoring and patching again touches thousands of
# files, and with new dates the build would redo almost everything.
$before = @{}
if (-not $Revert) {
    foreach ($f in (@($restore) + @($delete))) {
        $full = Join-Path $src $f
        if (Test-Path -LiteralPath $full -PathType Leaf) {
            $before[$f] = @(
                (Get-FileHash -LiteralPath $full -Algorithm SHA256).Hash,
                (Get-Item -LiteralPath $full).LastWriteTimeUtc)
        }
    }
}

foreach ($f in $delete) { Remove-Item (Join-Path $src $f) -ErrorAction SilentlyContinue }

# Files of the main Chromium repository in batches (Windows command line
# limit); the others belong to repositories nested in src (third_party/...).
$all = @($restore)
$inMain = New-Object System.Collections.Generic.HashSet[string]
for ($i = 0; $i -lt $all.Count; $i += 100) {
    $batch = $all[$i..([math]::Min($i + 99, $all.Count - 1))]
    foreach ($f in (git -C $src ls-files -- @batch)) { [void]$inMain.Add($f) }
}
$restoreList = @($all)
if ($all.Count -gt 0) { Write-Host "Restoring $($all.Count) Chromium files..." }
$main = @($inMain)
for ($i = 0; $i -lt $main.Count; $i += 100) {
    Invoke-Git checkout -- @($main[$i..([math]::Min($i + 99, $main.Count - 1))])
}
foreach ($f in $all) {
    if ($inMain.Contains($f)) { continue }
    $full = Join-Path $src $f
    git -C (Split-Path -Parent $full) checkout -- (Split-Path -Leaf $full)
    if ($LASTEXITCODE -ne 0) { throw "git checkout of $f failed ($LASTEXITCODE)" }
}
if (Test-Path $stateFile) { Remove-Item $stateFile }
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
foreach ($name in $series) {
    $patch = Join-Path $patchDir $name
    Write-Host "Applying $name"
    foreach ($f in (Get-PatchFiles $patch)) { $touched.Add($f) }
    # Record the files before applying, so a failed patch is restored next time.
    Set-Content -Path $stateFile -Value $touched -Encoding UTF8
    Invoke-Git apply --whitespace=nowarn $patch
}

# The pages of the settings (ADR 17): Chromium builds its settings from one
# folder, so ours are copied in it. Edit them in browser/settings/page.
$pages = 'chrome/browser/resources/settings/elvind_page'
New-Item -ItemType Directory -Force (Join-Path $src $pages) | Out-Null
foreach ($file in (Get-ChildItem -File (Join-Path $browserDir 'settings\page'))) {
    $touched.Add("new:$pages/$($file.Name)")
    Set-Content -Path $stateFile -Value $touched -Encoding UTF8
    $dest = Join-Path $src "$pages/$($file.Name)"
    Copy-Item -Force $file.FullName $dest
    # A new date only when the content is new, see $before above.
    $old = $before["$pages/$($file.Name)"]
    $same = $old -and $old[0] -eq (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash
    (Get-Item -LiteralPath $dest).LastWriteTimeUtc = $(if ($same) { $old[1] } else { [DateTime]::UtcNow })
}

# Rust crates the patches add to chromium_crates_io (ADR 9). Kept between
# runs: a crate already in place at the listed version is not downloaded.
& $python (Join-Path $PSScriptRoot 'fetch-rust-crates.py') $src (Join-Path $repoRoot 'rust-crates.txt') (Join-Path $WorkDir 'downloads\crates')
if ($LASTEXITCODE -ne 0) { throw "fetch-rust-crates.py failed ($LASTEXITCODE)" }
& $python (Join-Path $PSScriptRoot 'fetch-ublock-resources.py') $src (Join-Path $repoRoot 'ublock-origin.txt') (Join-Path $WorkDir 'downloads\ublock')
if ($LASTEXITCODE -ne 0) { throw "fetch-ublock-resources.py failed ($LASTEXITCODE)" }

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

# 5. Google domains (ADR 8). The files restored in step 1 are substituted
# again; the others substituted by an earlier run are left as they are.
$restoredFile = Join-Path ([IO.Path]::GetTempPath()) 'elvind-restored.txt'
Set-Content -Path $restoredFile -Value $restoreList -Encoding UTF8
& $python (Join-Path $PSScriptRoot 'substitute-domains.py') $src $patchDir $domainsStateFile $restoredFile
$domainsExit = $LASTEXITCODE
Remove-Item $restoredFile -ErrorAction SilentlyContinue
if ($domainsExit -ne 0) { throw "substitute-domains.py failed ($domainsExit)" }

# 6. Files that came out as they were keep their old date (see step 1).
$kept = 0
foreach ($f in $before.Keys) {
    $full = Join-Path $src $f
    if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { continue }
    $hash, $time = $before[$f]
    if ((Get-FileHash -LiteralPath $full -Algorithm SHA256).Hash -eq $hash) {
        (Get-Item -LiteralPath $full).LastWriteTimeUtc = $time
        $kept++
    }
}
Write-Host "$kept unchanged files keep their date (no rebuild for them)."

Write-Host ''
Write-Host "Elvind changes applied to $($touched.Count) Chromium files."
Write-Host 'Next step: .\scripts\build.ps1'
