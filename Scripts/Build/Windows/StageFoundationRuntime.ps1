[CmdletBinding()]
param(
    [ValidateSet('Debug','Release')][string]$Configuration = 'Debug',
    [string]$Destination
)

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
if (-not $Destination) { $Destination = Join-Path $repoRoot "Binaries/Win64/$Configuration" }
$Destination = [System.IO.Path]::GetFullPath($Destination)
New-Item -ItemType Directory -Force -Path $Destination | Out-Null

& (Join-Path $PSScriptRoot '../StageCookedFixtures.ps1') -Destination $Destination -RepositoryRoot $repoRoot

foreach ($directory in @(
    'Captures',
    'Lifecycle',
    'Content\Textures',
    'Content\Materials',
    'Content\Meshes'
)) {
    New-Item -ItemType Directory -Force -Path (Join-Path $Destination $directory) | Out-Null
}

Write-Host "Staged Windows runtime files in $Destination"
