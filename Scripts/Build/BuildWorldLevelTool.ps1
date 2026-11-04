[CmdletBinding()]
param([string]$RepositoryRoot)
$ErrorActionPreference='Stop'
& (Join-Path $PSScriptRoot 'BuildAssetCooker.ps1') -RepositoryRoot $RepositoryRoot -Target WorldLevelTool
