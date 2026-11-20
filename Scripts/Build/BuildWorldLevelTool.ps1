[CmdletBinding()]
param([string]$RepositoryRoot,[ValidateSet('AssetCooker','WorldLevelTool','SandboxLevelStreamingContentCheck','ContentValidationLevelStreamingContentCheck')][string]$Target='WorldLevelTool')
$ErrorActionPreference='Stop'
& (Join-Path $PSScriptRoot 'BuildAssetCooker.ps1') -RepositoryRoot $RepositoryRoot -Target $Target
