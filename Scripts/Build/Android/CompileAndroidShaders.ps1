[CmdletBinding()]
param(
    [ValidateSet('Debug')][string]$Configuration = 'Debug',
    [string]$RepositoryRoot,
    [string]$OutputRoot,
    [ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy'
)

$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
} else { $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot) }
$manifest = & (Join-Path $PSScriptRoot '../ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform Android -Project $Project -CompositionProfile $CompositionProfile
if($CompositionProfile -eq 'LevelStreaming'){$definition=Import-PowerShellDataFile (Join-Path $RepositoryRoot "Projects/$Project/Project.psd1");$manifest.Shaders.Sources=@($definition.ShaderRoot+'/shaders.list')}
$androidIntermediate = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Paths.AndroidIntermediateRoot))
if (-not $OutputRoot) { $OutputRoot = Join-Path $androidIntermediate 'CompiledShaders' }
$OutputRoot = [IO.Path]::GetFullPath($OutputRoot)
$parentPrefix = $androidIntermediate.TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
if (-not $OutputRoot.StartsWith($parentPrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw "[Build.Shaders] output must be below $androidIntermediate; resolved=$OutputRoot"
}

if (Test-Path -LiteralPath $OutputRoot) {
    Remove-Item -LiteralPath $OutputRoot -Recurse -Force
}
$sourceOutput = Join-Path $OutputRoot 'Sources'
$intermediateOutput = Join-Path $OutputRoot '.fsl-intermediate'
New-Item -ItemType Directory -Force -Path $sourceOutput,$intermediateOutput | Out-Null

function Resolve-RepoPath([string]$Path) {
    return [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $Path))
}

$python = Resolve-RepoPath $manifest.Foundation.EmbeddedPython
$fsl = Resolve-RepoPath $manifest.Foundation.FslScript
$shaderLists=@($manifest.Shaders.Sources|Where-Object {$_ -like '*.list'}|ForEach-Object {Resolve-RepoPath $_})
foreach($required in @($python,$fsl)+$shaderLists){
    if(-not(Test-Path -LiteralPath $required -PathType Leaf)){throw "[Build.Shaders] required FSL input is missing: $required"}
}
if(-not $shaderLists.Count){throw '[Build.Shaders] shader-list inventory is empty.'}
foreach($shaderList in $shaderLists){
    $arguments=@($fsl,$shaderList,'-d',$sourceOutput,'-b',$OutputRoot,'-i',$intermediateOutput,'-l','ANDROID_VULKAN','--compile','--debug','--verbose')
    & $python @arguments
    if($LASTEXITCODE -ne 0){throw "[Build.Shaders] FSL ANDROID_VULKAN compilation failed with exit code $LASTEXITCODE."}
}

$compiled = @(Get-ChildItem -LiteralPath $OutputRoot -File -Recurse | Where-Object {
    $_.FullName -notlike "$sourceOutput*" -and
    $_.FullName -notlike "$intermediateOutput*" -and
    $_.Name -match '^(?i:(?:UnlitColor|UnlitTextured)\.(?:vert|frag)(?:[._].*)?)$'
})
foreach($variant in @('UnlitColor','UnlitTextured')){
foreach ($stage in @('vert','frag')) {
    if (-not @($compiled | Where-Object { $_.Name -match "(?i)$variant\.$stage" -and $_.Length -gt 0 }).Count) {
        throw "[Build.Shaders] compiled $variant $stage output is missing or empty."
    }
}
}
if (Test-Path -LiteralPath (Join-Path $OutputRoot 'reload-server.txt')) {
    throw '[Build.Shaders] ReloadServer metadata is forbidden for the Android MVP.'
}

[pscustomobject]@{
    Language = 'ANDROID_VULKAN'
    OutputRoot = $OutputRoot
    CompiledFiles = $compiled.Count
    ReloadServer = $false
} | Format-List
Write-Host 'Android Vulkan shader compilation passed.' -ForegroundColor Green
