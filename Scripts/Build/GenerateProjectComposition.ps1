[CmdletBinding()]
param(
    [ValidateSet('Sandbox')][string]$Project = 'Sandbox',
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [string]$RepositoryRoot,
    [ValidateSet('Windows', 'Android')][string]$Platform = 'Windows',
    [switch]$IncludeOptInModels,
    [switch]$VerifyCodec
)
$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) { $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..')) }
$RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot)
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
if (-not $OutputDirectory.StartsWith((Join-Path $RepositoryRoot 'Intermediate') + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Composition output must be under Intermediate.'
}
return & (Join-Path $PSScriptRoot 'GenerateLevelStreamingComposition.ps1') `
    -Project $Project `
    -OutputDirectory $OutputDirectory `
    -RepositoryRoot $RepositoryRoot `
    -Platform $Platform `
    -IncludeOptInModels:$IncludeOptInModels `
    -VerifyCodec:$VerifyCodec
