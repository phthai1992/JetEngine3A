[CmdletBinding()]
param(
    [ValidateSet('Debug','Release','Automation')][string]$Configuration = 'Debug',
    [string]$Destination,
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile = 'Legacy'
)

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
$profileSuffix = if ($CompositionProfile -ne 'Legacy') { '/' + $CompositionProfile } else { '' }
if (-not $Destination) { $Destination = Join-Path $repoRoot "Binaries/Win64$profileSuffix/$Configuration" }
$Destination = [System.IO.Path]::GetFullPath($Destination)
New-Item -ItemType Directory -Force -Path $Destination | Out-Null

& (Join-Path $PSScriptRoot '../StageCookedFixtures.ps1') -Destination $Destination -RepositoryRoot $repoRoot -CompositionProfile $CompositionProfile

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
