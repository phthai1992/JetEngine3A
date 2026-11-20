[CmdletBinding()]
param(
    [ValidateSet('Debug','Release')][string]$Configuration = 'Debug',
    [ValidateSet('arm64-v8a')][string]$Abi = 'arm64-v8a',
    [string]$RepositoryRoot,
    [string]$Destination,
    [string]$NativeLibraryPath,
    [string[]]$RuntimeLibraryPaths = @(),
    [switch]$AssetsOnly,
    [string]$ShaderOutputRoot,
    [string]$GpuDataPath,
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy',
    [ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',
    [switch]$IncludeOptInModels,
    [switch]$VerifyCodec
)

$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
} else { $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot) }
$profileSuffix=if($CompositionProfile -eq 'LevelStreaming'){'/LS/'+$(if($Project -eq 'Sandbox'){'S'}else{'C'})}elseif($CompositionProfile -eq 'PlayObjects'){'/PlayObjects'}else{''}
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

if (-not $ShaderOutputRoot) {
    $ShaderOutputRoot = Join-Path $androidIntermediate 'CompiledShaders'
}
if (-not $GpuDataPath) {
    $GpuDataPath = Join-Path $RepositoryRoot `
        'Engine\Foundation\TheForge\Common_3\OS\Android\android_gpu.data'
}
if ($NativeLibraryPath) { $NativeLibraryPath = [IO.Path]::GetFullPath($NativeLibraryPath) }
$ShaderOutputRoot = [IO.Path]::GetFullPath($ShaderOutputRoot)
$GpuDataPath = [IO.Path]::GetFullPath($GpuDataPath)

if (-not $NativeLibraryPath -and -not $AssetsOnly) {
    throw '[Stage.Runtime] pass the CMake/Gradle libForgeGame.so with -NativeLibraryPath, or use -AssetsOnly before externalNativeBuild packages it directly.'
}
if ($NativeLibraryPath) {
    if (-not (Test-Path -LiteralPath $NativeLibraryPath -PathType Leaf)) {
        throw "[Stage.Runtime] required native library is missing: $NativeLibraryPath"
    }
    if ((Get-Item -LiteralPath $NativeLibraryPath).Length -eq 0) {
        throw "[Stage.Runtime] required native library is empty: $NativeLibraryPath"
    }
    if ([IO.Path]::GetFileName($NativeLibraryPath) -ne 'libForgeGame.so') {
        throw "[Stage.Runtime] CMake application library must be named libForgeGame.so: $NativeLibraryPath"
    }
}
if (-not (Test-Path -LiteralPath $GpuDataPath -PathType Leaf)) {
    throw "[Stage.Runtime] Android GPU data is missing: $GpuDataPath"
}
if ((Get-Item -LiteralPath $GpuDataPath).Length -eq 0) {
    throw "[Stage.Runtime] Android GPU data is empty: $GpuDataPath"
}
if (-not (Test-Path -LiteralPath $ShaderOutputRoot -PathType Container)) {
    throw "[Stage.Runtime] compiled shader root is missing: $ShaderOutputRoot"
}
$allShaderFiles = @(Get-ChildItem -LiteralPath $ShaderOutputRoot -File -Recurse)
$shaderFiles = @()
$unexpectedShaders = @()
foreach ($shader in $allShaderFiles) {
    $relative = $shader.FullName.Substring($ShaderOutputRoot.Length).TrimStart('\','/')
    if ($relative -match '^(?i:Sources)[\\/]') { continue }
    if ($shader.Name -match '^(?i:(?:UnlitColor|UnlitTextured)\.(?:vert|frag)(?:[._].*)?)$') {
        if ($shader.Length -eq 0) {
            throw "[Stage.Runtime] compiled material shader output is empty: $relative"
        }
        $shaderFiles += $shader
    } else { $unexpectedShaders += $relative }
}
if ($unexpectedShaders.Count) {
    throw "[Stage.Runtime] unrelated/reload shader output is forbidden: $($unexpectedShaders -join ', ')"
}
if ($shaderFiles.Count -eq 0) { throw '[Stage.Runtime] compiled material shader output is empty.' }
if (-not ($shaderFiles.Name -match 'UnlitColor\.vert')) {
    throw '[Stage.Runtime] compiled UnlitColor vertex shader output is missing.'
}
if (-not ($shaderFiles.Name -match 'UnlitColor\.frag')) {
    throw '[Stage.Runtime] compiled UnlitColor fragment shader output is missing.'
}
if($CompositionProfile -eq 'LevelStreaming'){foreach($stage in @('vert','frag')){if(-not ($shaderFiles.Name -match ('UnlitTextured\.'+$stage))){throw '[Stage.Runtime] counted recipe shader output missing.'}}}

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
$compiledDestination = Join-Path $assetRoot 'CompiledShaders'
New-Item -ItemType Directory -Force -Path $jniRoot,$compiledDestination | Out-Null
& (Join-Path $PSScriptRoot '../StageCookedFixtures.ps1') -Platform Android -Destination $assetRoot -RepositoryRoot $RepositoryRoot -CompositionProfile $CompositionProfile -Project $Project -IncludeOptInModels:$IncludeOptInModels -VerifyCodec:$VerifyCodec

foreach ($library in $allLibraries) {
    Copy-Item -LiteralPath ([IO.Path]::GetFullPath($library)) -Destination $jniRoot -Force
}
Copy-Item -LiteralPath $GpuDataPath -Destination (Join-Path $assetRoot 'gpu.data') -Force
foreach ($shader in $shaderFiles) {
    $relative = $shader.FullName.Substring($ShaderOutputRoot.Length).TrimStart('\','/')
    $target = Join-Path $compiledDestination $relative
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) | Out-Null
    Copy-Item -LiteralPath $shader.FullName -Destination $target -Force
}

$pathStatement = @(
    'bundled RD_SHADER_BINARIES = CompiledShaders/'
    'RD_PIPELINE_CACHE = PipelineCaches/'
    'bundled RD_TEXTURES = Content/Textures/'
    'bundled RD_COMPILED_MATERIALS = Content/Materials/'
    'bundled RD_MESHES = Content/Meshes/'
    'bundled RD_FONTS = Content/Fonts/'
    'bundled RD_ANIMATIONS = Content/Animations/'
    'bundled RD_AUDIO = Content/Audio/'
    'bundled RD_SCRIPTS = Content/Scripts/'
    # GraphicsConfig opens gpu.data from RD_OTHER_FILES. The trailing space is
    # part of The Forge's required "RD_DIR = PATH" grammar for an empty asset root.
    'bundled RD_OTHER_FILES = '
) -join "`n"
$pathStatement += "`n"
[IO.File]::WriteAllText((Join-Path $assetRoot 'PathStatement.txt'), $pathStatement,
                        [Text.UTF8Encoding]::new($false))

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
    CompiledShaders = $shaderFiles.Count
    Assets = $assetRoot
} | Format-List
Write-Host 'Android runtime staging passed.' -ForegroundColor Green
