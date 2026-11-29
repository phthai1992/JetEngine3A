[CmdletBinding()]
param(
    [ValidateSet('Debug','Release')][string]$Configuration = 'Debug',
    [ValidateSet('arm64-v8a')][string]$Abi = 'arm64-v8a',
    [string]$RepositoryRoot,
    [string]$Destination,
    [string]$NativeLibraryPath,
    [string[]]$RuntimeLibraryPaths = @(),
    [switch]$AssetsOnly,
    [string]$MaterialOutputRoot,
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile = 'Legacy',
    [ValidateSet('Sandbox','ContentValidation')][string]$Project = 'Sandbox',
    [switch]$IncludeOptInModels,
    [switch]$VerifyCodec
)

$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
} else { $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot) }
$profileSuffix = if ($CompositionProfile -eq 'LevelStreaming') { '/LS/' + $(if ($Project -eq 'Sandbox') { 'S' } else { 'C' }) } elseif ($CompositionProfile -eq 'PlayObjects') { '/PlayObjects' } else { '' }
$androidIntermediate = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot "Intermediate/Android$profileSuffix"))
if (-not $Destination) { $Destination = Join-Path $androidIntermediate 'Staging' }
$Destination = [IO.Path]::GetFullPath($Destination)

function Assert-Descendant([string]$Candidate, [string]$Parent, [string]$Label) {
    $parentWithSeparator = $Parent.TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
    if (-not $Candidate.StartsWith($parentWithSeparator, [StringComparison]::OrdinalIgnoreCase)) {
        throw "[Stage.Runtime] $Label must be below $Parent; resolved=$Candidate"
    }
}

Assert-Descendant $Destination $androidIntermediate 'staging destination'
if ($Destination -eq $androidIntermediate) {
    throw '[Stage.Runtime] Refusing to replace the Android intermediate root itself.'
}

if (-not $MaterialOutputRoot) {
    $MaterialOutputRoot = Join-Path $RepositoryRoot 'Intermediate/Android/CompiledMaterials'
}
$MaterialOutputRoot = [IO.Path]::GetFullPath($MaterialOutputRoot)
if ($NativeLibraryPath) { $NativeLibraryPath = [IO.Path]::GetFullPath($NativeLibraryPath) }

if (-not $NativeLibraryPath -and -not $AssetsOnly) {
    throw '[Stage.Runtime] pass the CMake/Gradle libJetEngine.so with -NativeLibraryPath, or use -AssetsOnly before externalNativeBuild packages it directly.'
}
if ($NativeLibraryPath) {
    if (-not (Test-Path -LiteralPath $NativeLibraryPath -PathType Leaf)) {
        throw "[Stage.Runtime] required native library is missing: $NativeLibraryPath"
    }
    if ((Get-Item -LiteralPath $NativeLibraryPath).Length -eq 0) {
        throw "[Stage.Runtime] required native library is empty: $NativeLibraryPath"
    }
    if ([IO.Path]::GetFileName($NativeLibraryPath) -ne 'libJetEngine.so') {
        throw "[Stage.Runtime] CMake application library must be named libJetEngine.so: $NativeLibraryPath"
    }
}
if (-not (Test-Path -LiteralPath $MaterialOutputRoot -PathType Container)) {
    throw "[Stage.Runtime] compiled Filament material root is missing: $MaterialOutputRoot"
}
$materialFiles = @(Get-ChildItem -LiteralPath $MaterialOutputRoot -Filter '*.filamat' -File)
if ($materialFiles.Count -eq 0) {
    throw "[Stage.Runtime] no compiled .filamat materials found under $MaterialOutputRoot."
}
foreach ($requiredMat in @('UnlitColor.filamat', 'UnlitTextured.filamat')) {
    $found = $materialFiles | Where-Object { $_.Name -eq $requiredMat -and $_.Length -gt 0 }
    if (-not $found) {
        throw "[Stage.Runtime] required compiled Filament material missing or empty: $requiredMat"
    }
}

$allLibraries = @(@($NativeLibraryPath) + @($RuntimeLibraryPaths) | Where-Object { $_ })
foreach ($library in $allLibraries) {
    $resolved = [IO.Path]::GetFullPath($library)
    if (-not (Test-Path -LiteralPath $resolved -PathType Leaf)) {
        throw "[Stage.Runtime] runtime library is missing: $resolved"
    }
    if ((Get-Item -LiteralPath $resolved).Length -eq 0) {
        throw "[Stage.Runtime] runtime library is empty: $resolved"
    }
    if ([IO.Path]::GetExtension($resolved) -ne '.so') {
        throw "[Stage.Runtime] only Android shared libraries may be staged: $resolved"
    }
}

if (Test-Path -LiteralPath $Destination) {
    Remove-Item -LiteralPath $Destination -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $Destination | Out-Null
$jniRoot = Join-Path $Destination "jniLibs\$Abi"
$assetRoot = Join-Path $Destination 'assets'
New-Item -ItemType Directory -Force -Path $jniRoot, $assetRoot | Out-Null

& (Join-Path $PSScriptRoot '../StageCookedFixtures.ps1') -Platform Android -Destination $assetRoot -RepositoryRoot $RepositoryRoot -CompositionProfile $CompositionProfile -Project $Project -IncludeOptInModels:$IncludeOptInModels -VerifyCodec:$VerifyCodec

foreach ($library in $allLibraries) {
    Copy-Item -LiteralPath ([IO.Path]::GetFullPath($library)) -Destination $jniRoot -Force
}

$forbidden = @(Get-ChildItem -LiteralPath $Destination -File -Recurse | Where-Object {
    $_.FullName -match '(?i)(?:\\|/)(?:Art|ReloadServer|Automation|Captures?|Screenshots?)(?:\\|/)' -or
    $_.Name -match '(?i)(?:Art|ReloadServer|Automation|Captures?|Screenshots?|Quest|OpenXR|VrApi|\.jks$|\.keystore$|\.pem$|credentials?|secrets?)'
})
if ($forbidden.Count) {
    throw "[Stage.Runtime] forbidden staged content: $($forbidden.FullName -join ', ')"
}

[pscustomobject]@{
    Destination = $Destination
    Abi = $Abi
    NativeLibraries = $allLibraries.Count
    CompiledMaterials = $materialFiles.Count
    Assets = $assetRoot
} | Format-List
Write-Host 'Android runtime staging passed.' -ForegroundColor Green
