[CmdletBinding()]
param(
    [ValidateSet('Debug','Release','Automation')][string]$Configuration = 'Debug',
    [string]$Destination,
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy'
)

$ErrorActionPreference = 'Stop'
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
$foundation = Join-Path $repoRoot 'Engine\Foundation\TheForge'
$profileSuffix=if($CompositionProfile -ne 'Legacy'){'/'+$CompositionProfile}else{''}
if (-not $Destination) { $Destination = Join-Path $repoRoot "Binaries/Win64$profileSuffix/$Configuration" }
$buildRoot=Join-Path $repoRoot "Build/Windows$profileSuffix"
$Destination = [System.IO.Path]::GetFullPath($Destination)
New-Item -ItemType Directory -Force -Path $Destination | Out-Null
& (Join-Path $PSScriptRoot '../StageCookedFixtures.ps1') -Destination $Destination -RepositoryRoot $repoRoot -CompositionProfile $CompositionProfile

$files = @(
    @{ Source='Common_3\Graphics\ThirdParty\OpenSource\DirectXShaderCompiler\bin\x64\dxcompiler.dll'; Name='dxcompiler.dll'; Required=$true },
    @{ Source='Common_3\Graphics\ThirdParty\OpenSource\DirectXShaderCompiler\bin\x64\dxil.dll'; Name='dxil.dll'; Required=$true },
    @{ Source='Common_3\Graphics\ThirdParty\OpenSource\Direct3d12Agility\bin\x64\D3D12Core.dll'; Name='D3D12Core.dll'; Required=$true },
    @{ Source='Common_3\Graphics\ThirdParty\OpenSource\Direct3d12Agility\bin\x64\d3d12SDKLayers.dll'; Name='d3d12SDKLayers.dll'; Required=$false },
    @{ Source='Common_3\Graphics\ThirdParty\OpenSource\winpixeventruntime\bin\WinPixEventRuntime.dll'; Name='WinPixEventRuntime.dll'; Required=$true },
    @{ Source='Common_3\Graphics\ThirdParty\OpenSource\ags\ags_lib\lib\amd_ags_x64.dll'; Name='amd_ags_x64.dll'; Required=$true },
    @{ Source='Common_3\OS\Windows\pc_gpu.data'; Name='gpu.data'; Required=$true }
)

$missing = @()
foreach ($file in $files) {
    $source = Join-Path $foundation $file.Source
    if (Test-Path -LiteralPath $source) {
        Copy-Item -LiteralPath $source -Destination (Join-Path $Destination $file.Name) -Force
    } elseif ($file.Required) {
        $missing += $file.Source
    }
}

$pathStatement = @'
RD_SHADER_BINARIES = CompiledShaders/
RD_PIPELINE_CACHE = PipelineCaches/
RD_TEXTURES = Content/Textures/
RD_COMPILED_MATERIALS = Content/Materials/
RD_MESHES = Content/Meshes/
RD_FONTS = Content/Fonts/
RD_ANIMATIONS = Content/Animations/
RD_AUDIO = Content/Audio/
RD_SCRIPTS = Content/Scripts/

RD_SCREENSHOTS = Captures/
RD_DEBUG = Debug/
'@
[System.IO.File]::WriteAllText((Join-Path $Destination 'PathStatement.txt'), $pathStatement)

foreach ($compiled in @(
    (Join-Path $repoRoot "Intermediate/Win64$profileSuffix/$Configuration/JetEngineSandbox/CompiledShaders"),
    (Join-Path $repoRoot "Intermediate/Win64$profileSuffix/$Configuration/JetEngineContentValidation/CompiledShaders"),
    (Join-Path $buildRoot "x64/$Configuration/JetEngineSandbox/CompiledShaders"),
    (Join-Path $buildRoot "x64/$Configuration/OS/CompiledShaders")
)) {
    if (Test-Path -LiteralPath $compiled) {
        $compiledDestination = Join-Path $Destination 'CompiledShaders'
        New-Item -ItemType Directory -Force -Path $compiledDestination | Out-Null
        Copy-Item -Path (Join-Path $compiled '*') -Destination $compiledDestination -Recurse -Force
    }
}
foreach ($directory in @(
    'Captures',
    'Lifecycle',
    'PipelineCaches',
    'Content\Textures',
    'Content\Materials',
    'Content\Meshes',
    'Content\Fonts',
    'Content\Animations',
    'Content\Audio',
    'Content\Scripts'
)) {
    New-Item -ItemType Directory -Force -Path (Join-Path $Destination $directory) | Out-Null
}
# Retire only the obsolete generated demo stages left by older builds.
$shaderDestination=Join-Path $Destination 'CompiledShaders'
if(Test-Path -LiteralPath $shaderDestination){Get-ChildItem -LiteralPath $shaderDestination -Recurse -File | Where-Object {$_.Name -cmatch '^Triangle\.(vert|frag)(?:[._].*)?$'} | ForEach-Object {Remove-Item -LiteralPath $_.FullName -Force}}
if ($missing.Count) {
    throw "Foundation runtime staging is incomplete. Missing foundation files: $($missing -join ', '). Verify the pinned The Forge submodule."
}
Write-Host "Staged foundation runtime files in $Destination"
