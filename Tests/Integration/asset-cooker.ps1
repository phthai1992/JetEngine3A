[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory=Join-Path $root ('Saved/Validation/asset-cooker-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $directory|Out-Null
$tool=& (Join-Path $root 'Scripts/Build/BuildAssetCooker.ps1')
$shaderRoot=Join-Path $directory 'shaders';Copy-Item -LiteralPath (Join-Path $root 'Engine/Content/Shaders/Unlit') -Destination $shaderRoot -Recurse
$source=Join-Path $directory 'Scene.jetsrc';Copy-Item -LiteralPath (Join-Path $root 'Projects/ContentValidation/Content/Source/Scene.jetsrc') -Destination $source
function Cook([string]$Platform='Windows',[bool]$Reject=$false){
    $old=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$log=(& $tool --source $source --project Probe --platform $Platform --out $directory --shader-root $shaderRoot 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
    if($Reject){if(!$code){throw '[Cooker.Negative] Invalid source was accepted.'};return}
    if($code){throw "[Cooker.Build] $log"}
    return (Get-Content -Raw (Join-Path $directory 'Probe.manifest.json')|ConvertFrom-Json)
}
$first=Cook;$hashes=@{};$times=@{}
foreach($entry in $first.Assets){$path=Join-Path $directory $entry.Path;$hashes[$entry.Kind]=(Get-FileHash $path).Hash;$times[$entry.Kind]=(Get-Item $path).LastWriteTimeUtc.Ticks}
$second=Cook
foreach($entry in $second.Assets){$path=Join-Path $directory $entry.Path;if((Get-FileHash $path).Hash -cne $hashes[$entry.Kind] -or (Get-Item $path).LastWriteTimeUtc.Ticks -ne $times[$entry.Kind]){throw '[Cooker.Determinism] Unchanged input recooked or changed bytes.'}}
$original=[IO.File]::ReadAllText($source);[IO.File]::WriteAllText($source,$original.Replace('70 255 110 255','71 255 110 255'))
$changed=Cook
if($changed.Assets[0].Key -cne $first.Assets[0].Key -or $changed.Assets[1].Key -ceq $first.Assets[1].Key -or $changed.Assets[2].Key -ceq $first.Assets[2].Key){throw '[Cooker.Dependencies] Texture change did not update exactly texture/dependent material.'}
[IO.File]::WriteAllText($source,$original)
$android=Cook Android
if($android.Assets[0].Key -cne $first.Assets[0].Key -or $android.Assets[1].Key -cne $first.Assets[1].Key -or $android.Assets[2].Key -ceq $first.Assets[2].Key){throw '[Cooker.Platform] Shader variant key failed platform separation.'}
$fragment=Join-Path $shaderRoot 'UnlitTextured.frag.fsl';[IO.File]::AppendAllText($fragment,"`n// cooker dependency test`n")
$shaderChanged=Cook
if($shaderChanged.Assets[0].Key -cne $first.Assets[0].Key -or $shaderChanged.Assets[1].Key -cne $first.Assets[1].Key -or $shaderChanged.Assets[2].Key -ceq $first.Assets[2].Key){throw '[Cooker.Shader] Shader change did not affect exactly material dependency key.'}
[IO.File]::WriteAllText($source,$original.Replace('indices 6','indices 4294967295'));Cook Windows $true
[IO.File]::WriteAllText($source,$original.Replace('0 1 2 0 2 3','0 1 99 0 2 3'));Cook Windows $true
[IO.File]::WriteAllText($source,$original.Replace('4f649258-f969-451e-96b9-e7b7f3100002','4f649258-f969-451e-96b9-e7b7f3100001'));Cook Windows $true
[IO.File]::WriteAllText($source,$original)

# JETMESH2 canonical cooking, technical manifest closure/staging, dependency propagation, and negative rejections
$depDir=Join-Path $directory 'dep-cat';New-Item -ItemType Directory -Force $depDir|Out-Null
$matASrc=Join-Path $directory 'MatA.jetsrc'
@"
JETSCENE1
mesh 4f649258-f969-451e-96b9-e7b7f3101001
texture 4f649258-f969-451e-96b9-e7b7f3101002
material 4f649258-f969-451e-96b9-e7b7f3101003
vertices 3
-0.5 -0.5 0 0 0 1 0 0
0 0.5 0 0 0 1 0.5 1
0.5 -0.5 0 0 0 1 1 0
indices 3
0 1 2
image 2 2 srgb
255 0 0 255 255 0 0 255 255 0 0 255 255 0 0 255
material_variant 2
"@|Set-Content -Encoding Ascii $matASrc
$matBSrc=Join-Path $directory 'MatB.jetsrc'
@"
JETSCENE1
mesh 4f649258-f969-451e-96b9-e7b7f3102001
texture 4f649258-f969-451e-96b9-e7b7f3102002
material 4f649258-f969-451e-96b9-e7b7f3102003
vertices 3
-0.5 -0.5 0 0 0 1 0 0
0 0.5 0 0 0 1 0.5 1
0.5 -0.5 0 0 0 1 1 0
indices 3
0 1 2
image 1 1 linear
40 80 120 255
material_variant 1
"@|Set-Content -Encoding Ascii $matBSrc
$matUnusedSrc=Join-Path $directory 'MatUnused.jetsrc'
@"
JETSCENE1
mesh 4f649258-f969-451e-96b9-e7b7f3103001
texture 4f649258-f969-451e-96b9-e7b7f3103002
material 4f649258-f969-451e-96b9-e7b7f3103003
vertices 3
-0.5 -0.5 0 0 0 1 0 0
0 0.5 0 0 0 1 0.5 1
0.5 -0.5 0 0 0 1 1 0
indices 3
0 1 2
image 1 1 linear
90 90 90 255
material_variant 1
"@|Set-Content -Encoding Ascii $matUnusedSrc
foreach($set in @(@('mata',$matASrc),@('matb',$matBSrc),@('matunused',$matUnusedSrc))){
    $old=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$mOut=(& $tool --source $set[1] --project MeshDep --asset-set $set[0] --platform Windows --out $depDir --shader-root $shaderRoot 2>&1|Out-String);$c=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
    if($c){throw "[Cooker.Mesh2Deps] $mOut"}
}
$catAssets=@();$catShaders=@{}
foreach($k in @('mata','matb','matunused')){
    $jm=Get-Content -Raw (Join-Path $depDir "MeshDep.$k.manifest.json")|ConvertFrom-Json
    $catAssets+=@($jm.Assets)
    foreach($s in $jm.Shaders){$catShaders[$s.Key]=$s}
}
$catManifestPath=Join-Path $depDir 'manifest.json'
([ordered]@{SchemaVersion=1;Profile='cooker-v1-Windows';Assets=@($catAssets|Sort-Object Id);Shaders=@($catShaders.Values|Sort-Object Key)}|ConvertTo-Json -Depth 8)|Set-Content -Encoding Ascii $catManifestPath

$mesh2Src=Join-Path $directory 'ShellA.jetsrc'
@"
JETMESH2
mesh 4f649258-f969-451e-96b9-e7b7f3109001
vertices 6
-0.5 -0.5 0 0 0 1 0 0
0 0.5 0 0 0 1 0.5 1
0.5 -0.5 0 0 0 1 1 0
1 -0.5 0 0 0 1 0 0
1.5 0.5 0 0 0 1 0.5 1
2 -0.5 0 0 0 1 1 0
indices 6
0 1 2 3 4 5
slots 4
wall 4f649258-f969-451e-96b9-e7b7f3101003
trim 4f649258-f969-451e-96b9-e7b7f3102003
unused_zero none
unused_mat 4f649258-f969-451e-96b9-e7b7f3103003
sections 2
0 3 wall
3 3 trim
"@|Set-Content -Encoding Ascii $mesh2Src
$mesh2Reordered=Join-Path $directory 'ShellAReordered.jetsrc'
@"
JETMESH2
mesh 4f649258-f969-451e-96b9-e7b7f3109001
vertices 6
-0.5 -0.5 0 0 0 1 0 0
0 0.5 0 0 0 1 0.5 1
0.5 -0.5 0 0 0 1 1 0
1 -0.5 0 0 0 1 0 0
1.5 0.5 0 0 0 1 0.5 1
2 -0.5 0 0 0 1 1 0
indices 6
0 1 2 3 4 5
slots 4
unused_zero none
trim 4f649258-f969-451e-96b9-e7b7f3102003
unused_mat 4f649258-f969-451e-96b9-e7b7f3103003
wall 4f649258-f969-451e-96b9-e7b7f3101003
sections 2
3 3 trim
0 3 wall
"@|Set-Content -Encoding Ascii $mesh2Reordered
$m2Out1=Join-Path $directory 'm2-out1';$m2Out2=Join-Path $directory 'm2-out2'
function CookMesh2([string]$SrcPath,[string]$OutPath,[bool]$UseManifest=$true,[bool]$Reject=$false){
    $old=$ErrorActionPreference;$ErrorActionPreference='Continue'
    $args=@('--source',$SrcPath,'--project','MeshDep','--asset-set','shell','--platform','Windows','--out',$OutPath)
    if($UseManifest){$args+=@('--asset-manifest',$catManifestPath)}
    try{$mOut=(& $tool @args 2>&1|Out-String);$c=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
    if($Reject){if(!$c){throw "[Cooker.Mesh2Negative] Invalid JETMESH2 accepted: $SrcPath"};return $null}
    if($c){throw "[Cooker.Mesh2] $mOut"}
    return (Get-Content -Raw (Join-Path $OutPath 'MeshDep.shell.manifest.json')|ConvertFrom-Json)
}
$mRes1=CookMesh2 $mesh2Src $m2Out1
$mRes2=CookMesh2 $mesh2Reordered $m2Out2
$meshAsset1=@($mRes1.Assets|Where-Object Kind -eq 1)[0];$meshAsset2=@($mRes2.Assets|Where-Object Kind -eq 1)[0]
if($meshAsset1.Key -cne $meshAsset2.Key -or $meshAsset1.Digest -cne $meshAsset2.Digest){throw '[Cooker.Mesh2Canonical] Reordered slots/sections changed cooked JETCOOK3 bytes or key.'}
if(@($mRes1.Assets).Count -ne 5 -or @($mRes1.Shaders).Count -ne 2){throw '[Cooker.Mesh2Closure] Expected mesh + 3 materials + 1 texture + 2 shaders in closed technical manifest.'}
foreach($a in $mRes1.Assets){
    $staged=Join-Path $m2Out1 $a.Path
    if(!(Test-Path $staged -PathType Leaf) -or (Get-FileHash $staged).Hash.ToLowerInvariant() -cne $a.Digest){throw '[Cooker.Mesh2Stage] Staged dependency missing or hash mismatch.'}
}
# Mutating dependency material texture invalidates JETCOOK3 key
[IO.File]::WriteAllText($matASrc,[IO.File]::ReadAllText($matASrc).Replace('255 0 0 255','254 0 0 255'))
$old=$ErrorActionPreference;$ErrorActionPreference='Continue'
try{& $tool --source $matASrc --project MeshDep --asset-set mata --platform Windows --out $depDir --shader-root $shaderRoot|Out-Null}finally{$ErrorActionPreference=$old}
$jmMod=Get-Content -Raw (Join-Path $depDir 'MeshDep.mata.manifest.json')|ConvertFrom-Json
$catAssets=@($jmMod.Assets)
foreach($k in @('matb','matunused')){$catAssets+=@((Get-Content -Raw (Join-Path $depDir "MeshDep.$k.manifest.json")|ConvertFrom-Json).Assets)}
([ordered]@{SchemaVersion=1;Profile='cooker-v1-Windows';Assets=@($catAssets|Sort-Object Id);Shaders=@($catShaders.Values|Sort-Object Key)}|ConvertTo-Json -Depth 8)|Set-Content -Encoding Ascii $catManifestPath
$mResDepChanged=CookMesh2 $mesh2Src (Join-Path $directory 'm2-out3')
$meshAsset3=@($mResDepChanged.Assets|Where-Object Kind -eq 1)[0]
if($meshAsset3.Key -ceq $meshAsset1.Key -or $meshAsset3.Digest -ceq $meshAsset1.Digest){throw '[Cooker.Mesh2DepChange] Material texture change did not update JETCOOK3 key/digest.'}

# Negative JETMESH2 rejections
[void](CookMesh2 $mesh2Src $m2Out1 $false $true)
$badUpper=Join-Path $directory 'bad-upper.jetsrc';[IO.File]::WriteAllText($badUpper,[IO.File]::ReadAllText($mesh2Src).Replace('wall','Wall'))
[void](CookMesh2 $badUpper $m2Out1 $true $true)
$badZero=Join-Path $directory 'bad-zero.jetsrc';[IO.File]::WriteAllText($badZero,[IO.File]::ReadAllText($mesh2Src).Replace('wall 4f649258-f969-451e-96b9-e7b7f3101003','wall none'))
[void](CookMesh2 $badZero $m2Out1 $true $true)
$badPart=Join-Path $directory 'bad-part.jetsrc';[IO.File]::WriteAllText($badPart,[IO.File]::ReadAllText($mesh2Src).Replace('3 3 trim','0 3 trim'))
[void](CookMesh2 $badPart $m2Out1 $true $true)

@{Status='Passed';ToolHash=(Get-FileHash $tool).Hash;Checks=@('stable bytes/timestamps','texture dependency','platform variant','shader dependency','count rejection','index rejection','duplicate identity','jetmesh2 canonical normalization','jetmesh2 closure staging','jetmesh2 dependency key invalidation','jetmesh2 negative grammar/rules')}|ConvertTo-Json -Depth 4|Set-Content -Encoding UTF8 (Join-Path $directory 'report.json')
Write-Host "Native deterministic cooker/dependency/negative tests passed: $directory"
