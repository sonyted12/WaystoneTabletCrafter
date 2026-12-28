# Builds Release|x64 WaystoneTabletCrafter.dll and installs it into a POE2Fixer folder.
#   .\build_and_install.ps1 -TargetRoot 'D:\path\to\POE2Fixer'
param(
    [Parameter(Mandatory = $true)]
    [string]$TargetRoot
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $TargetRoot -PathType Container)) {
    throw "Folder not found: $TargetRoot"
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found.' }

Push-Location $PSScriptRoot
try {
    & $msbuild 'WaystoneTabletCrafter.sln' /p:Configuration=Release /p:Platform=x64 /m /v:minimal
    if ($LASTEXITCODE -ne 0) { throw 'MSBuild failed' }

    $dst = Join-Path $TargetRoot 'Plugins\WaystoneTabletCrafter'
    New-Item -ItemType Directory -Force -Path $dst | Out-Null
    Copy-Item 'x64\Release\Plugins\WaystoneTabletCrafter\WaystoneTabletCrafter.dll' $dst -Force
    Write-Host "Installed WaystoneTabletCrafter.dll -> $dst" -ForegroundColor Green
} finally {
    Pop-Location
}
