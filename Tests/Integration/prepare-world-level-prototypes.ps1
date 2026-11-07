param([Parameter(Mandatory=$true)][string]$OutputDirectory,
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='LevelStreaming',
    [switch]$SkipGeneration)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$output=[IO.Path]::GetFullPath($OutputDirectory)
if(!$output.StartsWith($root+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $output -notmatch '[\\/](Saved|DerivedData|Intermediate)[\\/]'){throw 'Prototype output must be in an ignored repository root.'}
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows -CompositionProfile $CompositionProfile
if(-not $SkipGeneration){
    & (Join-Path $root 'Scripts/Build/Windows/GenerateJetEngineSolution.ps1') -CompositionProfile $CompositionProfile
    if(!$?){throw 'Prototype host generation failed.'}
}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$msbuild=& $vswhere -products * -latest -find 'MSBuild/**/Bin/MSBuild.exe'|Select-Object -First 1
foreach($projectName in @('Sandbox','ContentValidation')){
    & $msbuild (Join-Path $root "$($graph.Paths.WindowsBuildRoot)/${projectName}WorldLevelPrototypeHost.vcxproj") '/p:Configuration=Debug;Platform=x64' /m /nologo
    if($LASTEXITCODE){throw "$projectName prototype host build failed."}
    $prefix=if($projectName -eq 'Sandbox'){'JetEngineSandbox'}else{'JetEngineSandboxContentValidation'}
    $tool=Join-Path $root "$($graph.Paths.WindowsBinaryRoot)/Debug/${prefix}WorldLevelPrototypeHost.exe"
    $source=Join-Path $root "Projects/$projectName/Content/Fixtures/WorldLevelPrototype.toml"
    $destination=Join-Path $output "$projectName/level-prototype.bin"
    & $tool --cook $source $destination
    if($LASTEXITCODE -or !(Test-Path -LiteralPath $destination)){throw "$projectName prototype cook failed."}
}
