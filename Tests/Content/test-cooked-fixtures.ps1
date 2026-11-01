$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$temp=Join-Path $root ('Saved/Validation/cooked-fixtures-'+[guid]::NewGuid().ToString('N'))
$inputRoot=Join-Path $temp 'input'
foreach($project in @('Sandbox','ContentValidation')){
    $directory=Join-Path $inputRoot "Projects/$project/Content/Fixtures"
    New-Item -ItemType Directory -Force $directory|Out-Null
    Copy-Item -LiteralPath (Join-Path $root "Projects/$project/Content/Fixtures/Scene.psd1") -Destination $directory
}
function Generate([string]$Name,[bool]$ExpectFailure=$false){
    $outputRoot=Join-Path $temp $Name
    $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$output=(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'GenerateCookedFixtures.ps1') -OutputDirectory $outputRoot -InputRoot $inputRoot 2>&1|Out-String);$code=$LASTEXITCODE}
    finally{$ErrorActionPreference=$previous}
    if($ExpectFailure){if($code -eq 0 -or $output -notmatch 'Duplicate authored AssetId'){throw 'Duplicate AssetId control failed.'};return}
    if($code -ne 0){throw $output}
    return $outputRoot
}
$first=Generate 'first';$second=Generate 'second'
foreach($file in Get-ChildItem -LiteralPath $first -File -Recurse){
    $relative=$file.FullName.Substring($first.Length+1)
    if((Get-FileHash -LiteralPath $file.FullName).Hash -cne (Get-FileHash -LiteralPath (Join-Path $second $relative)).Hash){throw "Nondeterministic fixture: $relative"}
}
function Key([string]$Directory,[string]$Path){
    $manifest=Get-Content -Raw (Join-Path $Directory 'manifest.json')|ConvertFrom-Json
    ($manifest.Assets|Where-Object Path -eq $Path).Key
}
$sourcePath=Join-Path $inputRoot 'Projects/Sandbox/Content/Fixtures/Scene.psd1'
[IO.File]::WriteAllText($sourcePath,[IO.File]::ReadAllText($sourcePath).Replace('-0.5,-0.5','-0.4,-0.5'))
$meshChanged=Generate 'mesh-change'
if((Key $first 'Sandbox/mesh.jec') -ceq (Key $meshChanged 'Sandbox/mesh.jec')){throw 'Changed mesh retained ContentKey.'}
foreach($unchanged in @('Sandbox/texture.jec','Sandbox/material.jec','ContentValidation/mesh.jec','ContentValidation/material.jec')){
    if((Key $first $unchanged) -cne (Key $meshChanged $unchanged)){throw "Unrelated input invalidated $unchanged"}
}
[IO.File]::WriteAllText($sourcePath,[IO.File]::ReadAllText($sourcePath).Replace('255,80,40','254,80,40'))
$textureChanged=Generate 'texture-change'
foreach($dependent in @('Sandbox/texture.jec','Sandbox/material.jec')){
    if((Key $meshChanged $dependent) -ceq (Key $textureChanged $dependent)){throw "Dependency did not invalidate $dependent"}
}
$otherPath=Join-Path $inputRoot 'Projects/ContentValidation/Content/Fixtures/Scene.psd1'
$source=Import-PowerShellDataFile $sourcePath;$other=Import-PowerShellDataFile $otherPath
[IO.File]::WriteAllText($otherPath,[IO.File]::ReadAllText($otherPath).Replace($other.MeshId,$source.MeshId))
Generate 'duplicate-control' $true
Write-Host '[PASS] cooked fixtures: deterministic bytes, independent keys, dependency invalidation and duplicate identities'
