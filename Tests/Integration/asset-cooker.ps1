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
@{Status='Passed';ToolHash=(Get-FileHash $tool).Hash;Checks=@('stable bytes/timestamps','texture dependency','platform variant','shader dependency','count rejection','index rejection','duplicate identity')}|ConvertTo-Json -Depth 4|Set-Content -Encoding UTF8 (Join-Path $directory 'report.json')
Write-Host "Native deterministic cooker/dependency/negative tests passed: $directory"
