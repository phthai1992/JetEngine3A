[CmdletBinding()]
param([string]$OutputDirectory)
$ErrorActionPreference='Stop'
$repoRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'LegacyWorldFixture.ps1')
if(!$OutputDirectory){$OutputDirectory=Join-Path $repoRoot ('Saved/Validation/world-level-startup-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(!$OutputDirectory.StartsWith((Join-Path $repoRoot 'Saved')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw '[Startup.Output] Saved descendant required.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$worldTool=& (Join-Path $repoRoot 'Scripts/Build/BuildWorldLevelTool.ps1')
$python=(Get-Command python -ErrorAction Stop).Source
function Invoke-World([string[]]$Arguments,[bool]$Fail=$false){
    $old=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$text=(& $worldTool @Arguments 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
    if(($code -ne 0) -ne $Fail){throw "[Startup.CLI] unexpected exit $code : $text"}
}
function Snapshot([string]$Path){(@(Get-ChildItem -LiteralPath $Path -Recurse -File|Sort-Object FullName|ForEach-Object {$_.FullName.Substring($Path.Length)+'|'+(Get-FileHash -LiteralPath $_.FullName).Hash+'|'+$_.LastWriteTimeUtc.Ticks}) -join "`n")}
$observations=@()
foreach($project in @('Sandbox','ContentValidation')){
    $root=Join-Path $OutputDirectory ($project+'-source');New-Item -ItemType Directory -Force $root|Out-Null
    foreach($name in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repoRoot "Projects/$project/$name") -Destination $root -Recurse}
    Set-LegacyWorldFixture $root
    $cooked=Join-Path $OutputDirectory ($project+'-cooked')
    & (Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -ProjectRoot $root -RepositoryRoot $repoRoot -OutputDirectory $cooked|Out-Null
    # CLI fixtures own their technical inputs; production cook scratch is private
    # and is deleted after its atomic publication transaction.
    $technicalRoot=Join-Path $OutputDirectory ($project+'-technical')
    New-Item -ItemType Directory -Force $technicalRoot|Out-Null
    $accepted=Get-Content -LiteralPath (Join-Path $cooked 'manifest.json') -Raw|ConvertFrom-Json
    $technicalAssets=@($accepted.Assets|Where-Object Kind -le 3)
    foreach($asset in $technicalAssets){$target=Join-Path $technicalRoot $asset.Path;New-Item -ItemType Directory -Force (Split-Path -Parent $target)|Out-Null;Copy-Item -LiteralPath (Join-Path $cooked $asset.Path) -Destination $target}
    foreach($pkg in @($accepted.materialPackages|Where-Object {$_})){$target=Join-Path $technicalRoot $pkg.path;New-Item -ItemType Directory -Force (Split-Path -Parent $target)|Out-Null;Copy-Item -LiteralPath (Join-Path $cooked $pkg.path) -Destination $target}
    $technical=Join-Path $technicalRoot 'manifest.json'
    $techManifest=[ordered]@{SchemaVersion=1;Profile='cooker-v1-Windows';Assets=$technicalAssets;Shaders=$accepted.Shaders}
    if($accepted.PSObject.Properties.Name -contains 'materialPackages'){$techManifest['materialPackages']=@($accepted.materialPackages)}
    [IO.File]::WriteAllText($technical,($techManifest|ConvertTo-Json -Depth 10))
    $argsList=@('cook','--project-root',$root,'--platform','Windows','--asset-manifest',$technical,'--out',$cooked)
    $before=Snapshot $cooked;Invoke-World $argsList
    if((Snapshot $cooked) -cne $before){throw '[Startup.Determinism] unchanged output hash/timestamps changed.'}
    & $python (Join-Path $PSScriptRoot 'WorldLevelWireOracle.py') $cooked
    if($LASTEXITCODE){throw '[Startup.Wire] independent oracle failed.'}
    $ini=Join-Path $root 'Config/DefaultEngine.ini';$original=[IO.File]::ReadAllText($ini)
    [IO.File]::WriteAllText($ini,$original.Replace('GameDefaultWorld=Content/Worlds/Default.jetworld','GameDefaultWorld=Content/Worlds/Alternate.jetworld'))
    Invoke-World $argsList
    $alternate=(Get-Content -Raw (Join-Path $cooked 'manifest.json')|ConvertFrom-Json).StartupWorld
    $meta=[IO.File]::ReadAllText((Join-Path $root 'Content/Worlds/Alternate.jetworld.meta'))
    if($meta -notmatch [regex]::Escape($alternate)){throw '[Startup.Selection] alternate INI did not select its AssetId.'}
    $lastGood=Snapshot $cooked
    [IO.File]::WriteAllText($ini,'[Worlds]'+"`n"+'GameDefaultWorld=Content/Worlds/Missing.jetworld'+"`n")
    Invoke-World $argsList $true
    if((Snapshot $cooked) -cne $lastGood){throw '[Startup.Failure] failed cook changed successful package.'}
    [IO.File]::WriteAllText($ini,$original)
    $identity=[IO.File]::ReadAllText((Join-Path $root 'Content/Levels/Common.jetlevel.meta'))
    Invoke-World @('move','--project-root',$root,'--source','Content/Levels/Common.jetlevel','--destination','Content/Levels/Persistent.jetlevel')
    if([IO.File]::ReadAllText((Join-Path $root 'Content/Levels/Persistent.jetlevel.meta')) -cne $identity){throw '[Startup.Identity] move changed sidecar.'}
    Invoke-World @('validate','--project-root',$root)
    Invoke-World @('canonicalize','--project-root',$root,'--path','Content/Worlds/Default.jetworld')
    Invoke-World $argsList
    & $python (Join-Path $PSScriptRoot 'WorldLevelWireOracle.py') $cooked
    if($LASTEXITCODE){throw '[Startup.Wire] moved source oracle failed.'}
    $observations+=@{Project=$project;Status='Passed';Oracles=@('DeterministicBytesAndTimes','IndependentHeaderValueKeyDepsClosure','AlternateIni','InvalidDefaultNoFallback','FailurePreservesPackage','SourceMoveIdentity')}
}
$multiRoot=Join-Path $OutputDirectory 'multiple-sources';New-Item -ItemType Directory -Force $multiRoot|Out-Null
foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repoRoot "Projects/Sandbox/$part") -Destination $multiRoot -Recurse}
Set-LegacyWorldFixture $multiRoot
$extra=[IO.File]::ReadAllText((Join-Path $repoRoot 'Projects/ContentValidation/Content/Source/Scene.jetsrc'))
foreach($index in @(1,2,3)){$extra=$extra.Replace(('4f649258-f969-451e-96b9-e7b7f310000'+$index),('b1a11e11-5ede-4f00-bb00-00000000000'+$index))}
$extraPath=Join-Path $multiRoot 'Content/Source/Extra.jetsrc';[IO.File]::WriteAllText($extraPath,$extra)
$metadata=Join-Path $multiRoot 'Project.psd1';$metadataText=[IO.File]::ReadAllText($metadata)
$metadataText=[regex]::Replace($metadataText,'(?m)(LevelStreamingCookSources=@\([^\r\n]+)(\)\r?$)',"`$1,@{Key='extra';Source='Content/Source/Extra.jetsrc'}`$2")
[IO.File]::WriteAllText($metadata,$metadataText)
$roomB=@'
format='jetlevel'
version=1
name='Manual extra content'
dependencies=[]
[[objects]]
id='b1a11e11-5ede-4f00-bb00-000000000010'
type='jet.scene.object'
dataVersion=1
name='Extra'
updateEnabled=false
visible=true
[objects.transform]
translation=[0,0,4]
rotation=[0,0,0,1]
scale=[1,1,1]
[objects.visual]
mesh='b1a11e11-5ede-4f00-bb00-000000000001'
material='b1a11e11-5ede-4f00-bb00-000000000003'
[objects.data]
'@
[IO.File]::WriteAllText((Join-Path $multiRoot 'Content/Levels/RoomB.jetlevel'),$roomB)
$multiCooked=Join-Path $OutputDirectory 'multiple-cooked'
& (Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1') -Project Sandbox -ProjectRoot $multiRoot -RepositoryRoot $repoRoot -OutputDirectory $multiCooked|Out-Null
$merged=Get-Content -Raw (Join-Path $multiCooked 'manifest.json')|ConvertFrom-Json
if(@($merged.Shaders).Count -ne 2 -or @($merged.Assets|Where-Object Id -ceq 'b1a11e11-5ede-4f00-bb00-000000000002').Count -ne 1){throw '[Startup.Multiple] missing manual Level texture closure or second shader recipe.'}
& $python (Join-Path $PSScriptRoot 'WorldLevelWireOracle.py') $multiCooked
if($LASTEXITCODE){throw '[Startup.Wire] multiple-source oracle failed.'}
$assetTool=& (Join-Path $repoRoot 'Scripts/Build/BuildAssetCooker.ps1')
$materialRoot=Join-Path $repoRoot 'Intermediate/Windows/CompiledMaterials'
if(!(Test-Path -LiteralPath (Join-Path $materialRoot 'UnlitColor.filamat') -PathType Leaf)){& (Join-Path $repoRoot 'Scripts/Build/CompileFilamentMaterials.ps1') -Platform Windows -RepositoryRoot $repoRoot|Out-Null}
$legacy=Join-Path $OutputDirectory 'legacy-namespace-comparison'
& $assetTool --source (Join-Path $multiRoot 'Content/Source/Scene.jetsrc') --project Sandbox --platform Windows --material-root $materialRoot --out $legacy|Out-Null
if($LASTEXITCODE){throw '[Startup.Legacy] legacy comparison cook failed.'}
$legacyManifest=Get-Content -Raw (Join-Path $legacy 'Sandbox.manifest.json')|ConvertFrom-Json
$technicalRoot=Join-Path $OutputDirectory 'namespace-comparison'
& $assetTool --source (Join-Path $multiRoot 'Content/Source/Scene.jetsrc') --project Sandbox --asset-set scene --platform Windows --material-root $materialRoot --out $technicalRoot|Out-Null
if($LASTEXITCODE){throw '[Startup.Namespace] independent namespaced cook failed.'}
$namespaced=Get-Content -Raw (Join-Path $technicalRoot 'Sandbox.scene.manifest.json')|ConvertFrom-Json
foreach($asset in $legacyManifest.Assets){$other=@($namespaced.Assets|Where-Object Id -ceq $asset.Id)[0];if($asset.Key -cne $other.Key -or $asset.Digest -cne $other.Digest -or (Get-FileHash (Join-Path $legacy $asset.Path)).Hash -cne (Get-FileHash (Join-Path $technicalRoot $other.Path)).Hash){throw '[Startup.Legacy] asset namespace changed technical bytes or keys.'}}
$lastGood=Snapshot $multiCooked;[IO.File]::WriteAllText($extraPath,([regex]::Replace($extra,'(?m)^vertices\s+\d+','vertices 4294967295')));$rejected=$false
try{& (Join-Path $repoRoot 'Scripts/Build/CookLevelStreamingContent.ps1') -Project Sandbox -ProjectRoot $multiRoot -RepositoryRoot $repoRoot -OutputDirectory $multiCooked|Out-Null}catch{$rejected=$true}
if(!$rejected -or (Snapshot $multiCooked) -cne $lastGood){throw '[Startup.Multiple] failed second input published a partial package.'}
$observations+=@{Project='Sandbox-MultipleSources';Status='Passed';Oracles=@('TwoTechnicalNamespaces','TwoShaderRecipes','ManualLevelClosure','ExactDirectDeps','LegacyBytesAndKeys','NoPartialManifest')}
@{Status='Passed';Observations=$observations}|ConvertTo-Json -Depth 6|Set-Content -Encoding UTF8 (Join-Path $OutputDirectory 'report.json')
Write-Host 'World/Level startup source/cook oracles passed for both projects.'

$global:LASTEXITCODE=0
