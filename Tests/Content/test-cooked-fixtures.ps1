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

# Verify MeshSections JETCOOK3 / JETMESH2 fixtures alongside preserved legacy checks
foreach($file in Get-ChildItem -LiteralPath (Join-Path $first 'MeshSections') -File -Recurse){
    $rel=$file.FullName.Substring($first.Length+1)
    if((Get-FileHash -LiteralPath $file.FullName).Hash -cne (Get-FileHash -LiteralPath (Join-Path $second $rel)).Hash){throw "Nondeterministic MeshSections fixture: $rel"}
}
$vBytes=[IO.File]::ReadAllBytes((Join-Path $first 'MeshSections/mesh_valid.jec'))
$rBytes=[IO.File]::ReadAllBytes((Join-Path $first 'MeshSections/mesh_reordered.jec'))
if($vBytes.Length -ne $rBytes.Length -or [BitConverter]::ToString($vBytes) -cne [BitConverter]::ToString($rBytes)){throw 'Reordered JETMESH2 did not canonicalize byte-identically.'}
$msManifest=Get-Content -Raw (Join-Path $first 'MeshSections/manifest.json')|ConvertFrom-Json
$kValid=($msManifest.Assets|Where-Object Path -eq 'MeshSections/mesh_valid.jec').Key
$kReord=($msManifest.Assets|Where-Object Path -eq 'MeshSections/mesh_reordered.jec').Key
$kDep=($msManifest.Assets|Where-Object Path -eq 'MeshSections/mesh_dep_changed.jec').Key
if($kValid -cne $kReord){throw 'Canonical reorder altered JetMeshSectionsCook/1 ContentKey.'}
if($kValid -ceq $kDep){throw 'Dependency material key change did not alter JETCOOK3 ContentKey.'}
$slotOff=[BitConverter]::ToInt32($vBytes,96+2*32+8)
$found64=$false;$foundZero=$false;$foundNonZeroUnused=$false
for($s=0;$s -lt 5;++$s){
    $o=$slotOff+$s*80
    $kBytes=$vBytes[$o..($o+63)]
    if($kBytes[63] -ne 0){$found64=$true}
    $mBytes=$vBytes[($o+64)..($o+79)]
    $allZero=@($mBytes|Where-Object {$_ -ne 0}).Count -eq 0
    if($allZero){$foundZero=$true}elseif(([Text.Encoding]::ASCII.GetString($kBytes).TrimEnd([char]0)) -eq 'unused_nonzero'){$foundNonZeroUnused=$true}
}
if(-not ($found64 -and $foundZero -and $foundNonZeroUnused)){throw 'MeshSections fixture missing 64-byte non-NUL key, unused zero default, or unused nonzero default.'}
Write-Host '[PASS] cooked fixtures: deterministic bytes, independent keys, dependency invalidation, duplicate identities, and MeshSections JETCOOK3/JETMESH2 vectors'
