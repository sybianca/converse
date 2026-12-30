# SPDX-License-Identifier: AGPL-3.0-only
param (
    [Parameter (Mandatory = $true, Position = 0)]
    [ValidateSet ('prepare', 'check')]
    [string] $Mode
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
    [Console]::Error.WriteLine ("vswhere.exe not found: $vswhere")
    exit 1
}

$installationPath = & $vswhere -latest -products '*' -version '[18.0,19.0)' `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vswhereExitCode = $LASTEXITCODE
if ($vswhereExitCode -ne 0) {
    exit $vswhereExitCode
}
if ([string]::IsNullOrWhiteSpace ($installationPath)) {
    [Console]::Error.WriteLine ('Visual Studio 18 with the x64 C++ tools was not found.')
    exit 1
}

$developerShell = Join-Path $installationPath 'Common7\Tools\Launch-VsDevShell.ps1'
if (-not (Test-Path -LiteralPath $developerShell -PathType Leaf)) {
    [Console]::Error.WriteLine ("Visual Studio Developer Shell not found: $developerShell")
    exit 1
}

try {
    & $developerShell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
catch {
    [Console]::Error.WriteLine ("Failed to activate the Visual Studio x64 developer shell: $_")
    exit 1
}

$referenceScript = Join-Path $PSScriptRoot 'reference.py'
& python $referenceScript $Mode
exit $LASTEXITCODE
