[CmdletBinding()]
param(
    [ValidateSet('Windows', 'Android')][string]$Platform = 'Windows',
    [ValidateSet('Desktop', 'Mobile')][string]$Profile,
    [string]$OutputDirectory,
    [string]$RepositoryRoot,
    [Alias('Project')][ValidateSet('Sandbox')][string]$SelectedProject = 'Sandbox',
    [switch]$IncludeOptInModels,
    [switch]$VerifyCodec,
    [string]$CodecReceiptPath,
    [string]$MaterialRoot,
    [switch]$MaterialOnly
)
$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) { $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..')) }
$RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot)
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $RepositoryRoot "Intermediate/Cooked/$Platform" }
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
if (-not $OutputDirectory.StartsWith($RepositoryRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase) -or
    $OutputDirectory -notmatch '[\\/](Intermediate|DerivedData|Saved)[\\/]') {
    throw '[Cooker.Output] generated content must remain in ignored repository output.'
}
$lsParams = @{
    Project            = $SelectedProject
    RepositoryRoot     = $RepositoryRoot
    OutputDirectory    = $OutputDirectory
    Platform           = $Platform
    IncludeOptInModels = $IncludeOptInModels
    VerifyCodec        = $VerifyCodec
    CodecReceiptPath   = $CodecReceiptPath
    MaterialOnly       = $MaterialOnly
}
if ($PSBoundParameters.ContainsKey('Profile') -and $Profile) { $lsParams.Profile = $Profile }
if ($MaterialRoot) { $lsParams.MaterialRoot = $MaterialRoot }
return & (Join-Path $PSScriptRoot 'CookLevelStreamingContent.ps1') @lsParams
