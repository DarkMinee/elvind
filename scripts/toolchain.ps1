<#
.SYNOPSIS
  Points the Chromium build at the local Visual Studio and Windows SDK.

.DESCRIPTION
  Dot-sourced by fetch-chromium.ps1 and build.ps1.
  Chromium looks for Visual Studio and the Windows 10/11 SDK in their default
  folders on C:. When they are installed somewhere else (for example on D:),
  this sets vs20XX_install and WINDOWSSDKDIR so the build still finds them.
  Variables already set by the user are left alone.
#>

# Use the locally installed Visual Studio instead of Google's internal toolchain.
$env:DEPOT_TOOLS_WIN_TOOLCHAIN = '0'

# Visual Studio: ask vswhere for the newest install with the C++ tools.
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -prerelease -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -format json | ConvertFrom-Json | Select-Object -First 1
    if ($vs) {
        # Visual Studio 2026 is major version 18, 2022 is 17.
        $vsYear = @{ 17 = '2022'; 18 = '2026' }[[int]($vs.installationVersion.Split('.')[0])]
        if ($vsYear) {
            $vsVar = "vs${vsYear}_install"
            if (-not [Environment]::GetEnvironmentVariable($vsVar)) {
                [Environment]::SetEnvironmentVariable($vsVar, $vs.installationPath, 'Process')
            }
            Write-Host "Visual Studio $vsYear : $($vs.installationPath)"
        }
    }
}
else {
    Write-Warning 'vswhere.exe not found: is Visual Studio installed?'
}

# Windows SDK: the installer records its folder in the registry.
if (-not $env:WINDOWSSDKDIR) {
    $kitsRoot = Get-ItemProperty 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows Kits\Installed Roots' `
        -Name KitsRoot10 -ErrorAction SilentlyContinue | Select-Object -ExpandProperty KitsRoot10
    if ($kitsRoot -and (Test-Path (Join-Path $kitsRoot 'Include'))) {
        $env:WINDOWSSDKDIR = $kitsRoot
    }
}
if ($env:WINDOWSSDKDIR) {
    Write-Host "Windows SDK: $env:WINDOWSSDKDIR"
    if (-not (Test-Path (Join-Path $env:WINDOWSSDKDIR 'Debuggers\x64\dbghelp.dll'))) {
        Write-Warning 'Debugging Tools for Windows not found in the SDK folder. The build needs them.'
    }
}
