[CmdletBinding()]
param([string]$OutputDirectory,[string]$Profile='fixture-portable-v1',[string]$InputRoot,[switch]$IncludeWorldLevelPrototypes,[switch]$IncludeLevelStartup,[ValidateSet('Windows','Android')][string]$StartupPlatform='Windows',[string]$PrototypeDirectory)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSHOME 'Modules/Microsoft.PowerShell.Utility/Microsoft.PowerShell.Utility.psd1') -ErrorAction Stop
$repoRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if(-not $InputRoot){$InputRoot=$repoRoot}
if(-not $OutputDirectory){$OutputDirectory=Join-Path $repoRoot 'DerivedData/CookedFixtures'}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(-not $OutputDirectory.StartsWith($repoRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){
    throw 'Fixture output must stay within the repository ignored outputs.'
}
if($OutputDirectory -notmatch '[\\/](?:DerivedData|Intermediate|Saved)[\\/]'){
    throw 'Cooked fixtures must use an ignored DerivedData/Intermediate/Saved directory.'
}
function Hash-Bytes([byte[]]$Bytes){
    $sha=[Security.Cryptography.SHA256]::Create()
    try{return ,$sha.ComputeHash($Bytes)}finally{$sha.Dispose()}
}
function Hex([byte[]]$Bytes){([BitConverter]::ToString($Bytes)).Replace('-','').ToLowerInvariant()}
function Uuid-Bytes([string]$Text){
    if($Text -notmatch '^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$'){throw 'Invalid fixture UUID.'}
    $hex=$Text.Replace('-','');$bytes=New-Object byte[] 16
    for($index=0;$index -lt 16;++$index){$bytes[$index]=[Convert]::ToByte($hex.Substring($index*2,2),16)}
    if(@($bytes|Where-Object {$_ -ne 0}).Count -eq 0){throw 'Zero fixture UUID.'}
    return ,$bytes
}
function New-Chunk([uint32]$Tag,[uint32]$Count,[uint32]$Stride,[uint32]$Auxiliary,[byte[]]$Bytes){
    @{Tag=$Tag;Count=$Count;Stride=$Stride;Auxiliary=$Auxiliary;Bytes=$Bytes}
}
function Build-Payload([string]$Id,[uint32]$Kind,[object[]]$Chunks,[byte[]]$DependencyKey=@()){
    $canonical=[IO.MemoryStream]::new();$canonicalWriter=[IO.BinaryWriter]::new($canonical)
    try{
        $canonicalWriter.Write([Text.Encoding]::UTF8.GetBytes("JetEngineFixtureCooker/1/$Profile/"))
        $canonicalWriter.Write($Kind)
        foreach($chunk in $Chunks){
            $canonicalWriter.Write([uint32]$chunk.Tag);$canonicalWriter.Write([uint32]$chunk.Count)
            $canonicalWriter.Write([uint32]$chunk.Stride);$canonicalWriter.Write([uint32]$chunk.Auxiliary)
            $canonicalWriter.Write([uint64]$chunk.Bytes.Length);$canonicalWriter.Write([byte[]]$chunk.Bytes)
        }
        $canonicalWriter.Write($DependencyKey);$key=Hash-Bytes $canonical.ToArray()
    }finally{$canonicalWriter.Dispose();$canonical.Dispose()}
    [uint64]$offset=96+32*$Chunks.Count
    [uint64]$length=$offset
    foreach($chunk in $Chunks){$length+=$chunk.Bytes.Length}
    $stream=[IO.MemoryStream]::new();$writer=[IO.BinaryWriter]::new($stream)
    try{
        $writer.Write([Text.Encoding]::ASCII.GetBytes('JETCOOK1'))
        $writer.Write([uint32]1);$writer.Write([uint32]96);$writer.Write((Uuid-Bytes $Id));$writer.Write($key)
        $writer.Write($length);$writer.Write([uint64]96);$writer.Write([uint32]$Chunks.Count);$writer.Write($Kind);$writer.Write([uint64]0)
        foreach($chunk in $Chunks){
            $writer.Write([uint32]$chunk.Tag);$writer.Write([uint32]$chunk.Count);$writer.Write($offset)
            $writer.Write([uint64]$chunk.Bytes.Length);$writer.Write([uint32]$chunk.Stride);$writer.Write([uint32]$chunk.Auxiliary)
            $offset+=$chunk.Bytes.Length
        }
        foreach($chunk in $Chunks){$writer.Write([byte[]]$chunk.Bytes)}
        $bytes=$stream.ToArray()
    }finally{$writer.Dispose();$stream.Dispose()}
    @{Id=$Id;Kind=$Kind;Key=(Hex $key);KeyBytes=$key;Digest=(Hex (Hash-Bytes $bytes));Bytes=$bytes;ByteSize=$bytes.Length}
}
$assets=@()
$fixtureSources=[ordered]@{
    Sandbox=(Import-PowerShellDataFile (Join-Path $InputRoot 'Projects/Sandbox/Content/Fixtures/Scene.psd1'))
    FixtureAlt=@{
        MeshId='a17f0000-0000-4000-8000-000000000001'
        TextureId='a17f0000-0000-4000-8000-000000000002'
        MaterialId='a17f0000-0000-4000-8000-000000000003'
        Vertices=@(@(-0.6,-0.6,0,0,0,1,0,1),@(0.6,-0.6,0,0,0,1,1,1),@(0.6,0.6,0,0,0,1,1,0),@(-0.6,0.6,0,0,0,1,0,0))
        Indices=@(0,1,2,0,2,3)
        Width=2;Height=2
        Pixels=@(70,255,110,255,220,60,255,255,220,60,255,255,70,255,110,255)
    }
}
foreach($project in $fixtureSources.Keys){
    $source=$fixtureSources[$project]
    $vertices=[IO.MemoryStream]::new();$vertexWriter=[IO.BinaryWriter]::new($vertices)
    $indices=[IO.MemoryStream]::new();$indexWriter=[IO.BinaryWriter]::new($indices)
    try{
        foreach($vertex in $source.Vertices){
            if($vertex.Count -ne 8){throw 'Each fixture vertex has eight float32 scalars.'}
            foreach($scalar in $vertex){
                if([single]::IsNaN([single]$scalar) -or [single]::IsInfinity([single]$scalar)){throw 'Non-finite fixture vertex.'}
                $vertexWriter.Write([single]$scalar)
            }
        }
        foreach($index in $source.Indices){if($index -lt 0 -or $index -ge $source.Vertices.Count){throw 'Fixture index out of range.'};$indexWriter.Write([uint16]$index)}
        $mesh=Build-Payload $source.MeshId 1 @((New-Chunk 1 $source.Vertices.Count 32 0 $vertices.ToArray()),(New-Chunk 2 $source.Indices.Count 2 0 $indices.ToArray()))
    }finally{$vertexWriter.Dispose();$vertices.Dispose();$indexWriter.Dispose();$indices.Dispose()}
    $metadata=[IO.MemoryStream]::new();$metaWriter=[IO.BinaryWriter]::new($metadata)
    try{
        foreach($value in @($source.Width,$source.Height,1,1,1,0,0,0)){$metaWriter.Write([uint32]$value)}
        $texture=Build-Payload $source.TextureId 2 @((New-Chunk 4 1 32 0 $metadata.ToArray()),(New-Chunk 3 $source.Height ($source.Width*4) 0 ([byte[]]$source.Pixels)))
    }finally{$metaWriter.Dispose();$metadata.Dispose()}
    $materialBytes=[IO.MemoryStream]::new();$materialWriter=[IO.BinaryWriter]::new($materialBytes)
    try{
        $materialWriter.Write([uint64]2);$materialWriter.Write([uint32]2);$materialWriter.Write([uint32]1)
        $materialWriter.Write((Hash-Bytes ([Text.Encoding]::UTF8.GetBytes("fixture-unlit-textured/$Profile/1"))))
        $materialWriter.Write((Uuid-Bytes $source.TextureId))
        $material=Build-Payload $source.MaterialId 3 @((New-Chunk 5 1 0 0 $materialBytes.ToArray())) $texture.KeyBytes
    }finally{$materialWriter.Dispose();$materialBytes.Dispose()}
    foreach($entry in @(@{Name='mesh';Value=$mesh},@{Name='texture';Value=$texture},@{Name='material';Value=$material})){
        $entry.Value.Path="$project/$($entry.Name).jec"
        $entry.Value.Dependencies=if($entry.Name -eq 'material'){@($source.TextureId)}else{@()}
        $assets+=$entry.Value
    }
}
if(@($assets.Id|Select-Object -Unique).Count -ne $assets.Count){throw 'Duplicate authored AssetId across fixture projects.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$indexLines=@()
foreach($asset in $assets|Sort-Object {$_.Path}){
    $path=Join-Path $OutputDirectory $asset.Path
    New-Item -ItemType Directory -Force (Split-Path -Parent $path)|Out-Null
    [IO.File]::WriteAllBytes($path,$asset.Bytes)
    $indexLines+="$($asset.Path) $($asset.Kind) $($asset.Id) $($asset.Key) $($asset.Digest) $($asset.ByteSize)"
}
[IO.File]::WriteAllText((Join-Path $OutputDirectory 'index.txt'),($indexLines -join "`n")+"`n")
[ordered]@{SchemaVersion=1;Profile=$Profile;Assets=@($assets|Sort-Object {$_.Id}|ForEach-Object {
    [pscustomobject][ordered]@{Id=$_.Id;Kind=$_.Kind;Key=$_.Key;Digest=$_.Digest;Path=$_.Path;ByteSize=$_.ByteSize;Dependencies=@($_.Dependencies|Where-Object {$_})}
})}|
    ConvertTo-Json -Depth 8|Set-Content -Encoding UTF8 (Join-Path $OutputDirectory 'manifest.json')
Write-Host "Generated $($assets.Count) deterministic v1 fixture payloads: $OutputDirectory"

$meshSectionsDir=Join-Path $OutputDirectory 'MeshSections'
New-Item -ItemType Directory -Force (Join-Path $meshSectionsDir 'sources')|Out-Null
function Write-JetMesh2LengthBytes([IO.BinaryWriter]$w,[byte[]]$b){
    $w.Write([uint64]$b.Length)
    if($b.Length -gt 0){$w.Write($b)}
}
function Encode-JetSlotKey([string]$text){
    $raw=[Text.Encoding]::ASCII.GetBytes($text)
    if($raw.Length -eq 0 -or $raw.Length -gt 64){throw "Invalid slot key length: $text"}
    $buf=New-Object byte[] 64
    [Array]::Copy($raw,0,$buf,0,$raw.Length)
    return ,$buf
}
function Build-JetCook3([string]$Id,[string]$PlatformName,[float[][]]$Verts,[uint32[]]$Indices,[object[]]$Slots,[object[]]$Sections,[hashtable]$MaterialKeys){
    # Canonicalize slots by lexicographical ASCII key and remap section slot indices
    $sortedSlots=@($Slots|Sort-Object -Property @{Expression={ $_.Key };Ascending=$true} -CaseSensitive)
    $keyToIndex=@{}
    for($i=0;$i -lt $sortedSlots.Count;++$i){
        $k=$sortedSlots[$i].Key
        if($keyToIndex.ContainsKey($k)){throw "Duplicate slot key: $k"}
        $keyToIndex[$k]=$i
    }
    $mappedSections=@()
    foreach($s in $Sections){
        if(-not $keyToIndex.ContainsKey($s.SlotKey)){throw "Unknown section slot key: $($s.SlotKey)"}
        $mappedSections+=[pscustomobject]@{FirstIndex=[uint32]$s.FirstIndex;IndexCount=[uint32]$s.IndexCount;SlotIndex=[uint32]$keyToIndex[$s.SlotKey]}
    }
    $sortedSections=@($mappedSections|Sort-Object FirstIndex)
    $vertexStream=[IO.MemoryStream]::new();$vw=[IO.BinaryWriter]::new($vertexStream)
    foreach($v in $Verts){foreach($f in $v){$vw.Write([single]$f)}}
    $vw.Dispose();$vertexBytes=$vertexStream.ToArray();$vertexStream.Dispose()

    $maxIdx=($Indices|Measure-Object -Maximum).Maximum
    [uint32]$idxStride=if($maxIdx -le 65535){2}else{4}
    $indexStream=[IO.MemoryStream]::new();$iw=[IO.BinaryWriter]::new($indexStream)
    foreach($idx in $Indices){if($idxStride -eq 2){$iw.Write([uint16]$idx)}else{$iw.Write([uint32]$idx)}}
    $iw.Dispose();$indexBytes=$indexStream.ToArray();$indexStream.Dispose()

    $slotStream=[IO.MemoryStream]::new();$sw=[IO.BinaryWriter]::new($slotStream)
    foreach($sl in $sortedSlots){
        $sw.Write((Encode-JetSlotKey $sl.Key))
        if($sl.DefaultId -eq 'none'){
            $sw.Write((New-Object byte[] 16))
        }else{
            $sw.Write((Uuid-Bytes $sl.DefaultId))
        }
    }
    $sw.Dispose();$slotBytes=$slotStream.ToArray();$slotStream.Dispose()

    $secStream=[IO.MemoryStream]::new();$sew=[IO.BinaryWriter]::new($secStream)
    foreach($sc in $sortedSections){
        $sew.Write([uint32]$sc.FirstIndex);$sew.Write([uint32]$sc.IndexCount);$sew.Write([uint32]$sc.SlotIndex);$sew.Write([uint32]0)
    }
    $sew.Dispose();$sectionBytes=$secStream.ToArray();$secStream.Dispose()

    # Build sorted unique DEPS from all nonzero default materials
    $depMap=@{}
    foreach($sl in $sortedSlots){
        if($sl.DefaultId -ne 'none'){
            $uuid=(Uuid-Bytes $sl.DefaultId)
            $uuidHex=Hex $uuid
            if(-not $MaterialKeys.ContainsKey($sl.DefaultId)){throw "Missing dependency key for $($sl.DefaultId)"}
            $depMap[$uuidHex]=@{Uuid=$uuid;Key=[byte[]]$MaterialKeys[$sl.DefaultId]}
        }
    }
    $sortedDeps=@($depMap.Keys|Sort-Object -CaseSensitive|ForEach-Object {$depMap[$_]})
    $depStream=[IO.MemoryStream]::new();$dw=[IO.BinaryWriter]::new($depStream)
    foreach($d in $sortedDeps){$dw.Write($d.Uuid);$dw.Write($d.Key)}
    $dw.Dispose();$depBytes=$depStream.ToArray();$depStream.Dispose()

    $canon=[IO.MemoryStream]::new();$cw=[IO.BinaryWriter]::new($canon)
    Write-JetMesh2LengthBytes $cw ([Text.Encoding]::ASCII.GetBytes('JetMeshSectionsCook/1'))
    Write-JetMesh2LengthBytes $cw (Uuid-Bytes $Id)
    $cw.Write([uint32]1);$cw.Write([uint32]3)
    Write-JetMesh2LengthBytes $cw ([Text.Encoding]::UTF8.GetBytes($PlatformName))
    Write-JetMesh2LengthBytes $cw $vertexBytes
    Write-JetMesh2LengthBytes $cw $indexBytes
    $cw.Write([uint32]$idxStride)
    Write-JetMesh2LengthBytes $cw $slotBytes
    Write-JetMesh2LengthBytes $cw $sectionBytes
    $cw.Write([uint32]$sortedDeps.Count)
    Write-JetMesh2LengthBytes $cw $depBytes
    $cw.Dispose();$key=Hash-Bytes $canon.ToArray();$canon.Dispose()

    $chunks=@(
        (New-Chunk 1 $Verts.Count 32 0 $vertexBytes),
        (New-Chunk 2 $Indices.Count $idxStride 0 $indexBytes),
        (New-Chunk 6 $sortedSlots.Count 80 0 $slotBytes),
        (New-Chunk 7 $sortedSections.Count 16 0 $sectionBytes),
        (New-Chunk 0x53504544 $sortedDeps.Count 48 0 $depBytes)
    )
    [uint64]$offset=96+32*5
    [uint64]$totalLen=$offset
    foreach($c in $chunks){$totalLen+=$c.Bytes.Length}
    $outStream=[IO.MemoryStream]::new();$ow=[IO.BinaryWriter]::new($outStream)
    $ow.Write([Text.Encoding]::ASCII.GetBytes('JETCOOK3'))
    $ow.Write([uint32]3);$ow.Write([uint32]96);$ow.Write((Uuid-Bytes $Id));$ow.Write($key)
    $ow.Write($totalLen);$ow.Write([uint64]96);$ow.Write([uint32]5);$ow.Write([uint32]1);$ow.Write([uint64]0)
    foreach($c in $chunks){
        $ow.Write([uint32]$c.Tag);$ow.Write([uint32]$c.Count);$ow.Write($offset)
        $ow.Write([uint64]$c.Bytes.Length);$ow.Write([uint32]$c.Stride);$ow.Write([uint32]$c.Auxiliary)
        $offset+=$c.Bytes.Length
    }
    foreach($c in $chunks){if($c.Bytes.Length -gt 0){$ow.Write([byte[]]$c.Bytes)}}
    $ow.Dispose();$bytes=$outStream.ToArray();$outStream.Dispose()
    @{Id=$Id;Kind=1;Key=(Hex $key);KeyBytes=$key;Digest=(Hex (Hash-Bytes $bytes));Bytes=$bytes;ByteSize=$bytes.Length}
}

$msTexAId='e15a0000-0000-4000-8000-000000000001'
$msTexBId='e15a0000-0000-4000-8000-000000000002'
$msMatAId='e15a0000-0000-4000-8000-000000000003'
$msMatBId='e15a0000-0000-4000-8000-000000000004'
$msMatCId='e15a0000-0000-4000-8000-000000000005'
$msMatUnusedId='e15a0000-0000-4000-8000-000000000006'
$msMeshValidId='e15a0000-0000-4000-8000-000000000007'
$msMesh32Id='e15a0000-0000-4000-8000-000000000008'

$metaA=[IO.MemoryStream]::new();$mwA=[IO.BinaryWriter]::new($metaA);foreach($v in @(1,1,1,1,1,0,0,0)){$mwA.Write([uint32]$v)};$mwA.Dispose()
$msTexA=Build-Payload $msTexAId 2 @((New-Chunk 4 1 32 0 $metaA.ToArray()),(New-Chunk 3 1 4 0 ([byte[]]@(240,60,40,255))))
$metaA.Dispose()
$metaB=[IO.MemoryStream]::new();$mwB=[IO.BinaryWriter]::new($metaB);foreach($v in @(1,1,1,1,1,0,0,0)){$mwB.Write([uint32]$v)};$mwB.Dispose()
$msTexB=Build-Payload $msTexBId 2 @((New-Chunk 4 1 32 0 $metaB.ToArray()),(New-Chunk 3 1 4 0 ([byte[]]@(40,180,240,255))))
$metaB.Dispose()

$texShaderKey=Hash-Bytes ([Text.Encoding]::UTF8.GetBytes("fixture-unlit-textured/$Profile/1"))
$colShaderKey=Hash-Bytes ([Text.Encoding]::UTF8.GetBytes("fixture-unlit-color/$Profile/1"))
function Build-FixMat([string]$Id,[bool]$Textured,[string]$TexId,[byte[]]$TexKey){
    $ms=[IO.MemoryStream]::new();$w=[IO.BinaryWriter]::new($ms)
    if($Textured){
        $w.Write([uint64]2);$w.Write([uint32]2);$w.Write([uint32]1);$w.Write($texShaderKey);$w.Write((Uuid-Bytes $TexId));$w.Dispose()
        $r=Build-Payload $Id 3 @((New-Chunk 5 1 0 0 $ms.ToArray())) $TexKey
    }else{
        $w.Write([uint64]1);$w.Write([uint32]1);$w.Write([uint32]0);$w.Write($colShaderKey);$w.Dispose()
        $r=Build-Payload $Id 3 @((New-Chunk 5 1 0 0 $ms.ToArray()))
    }
    $ms.Dispose();return $r
}
$msMatA=Build-FixMat $msMatAId $true $msTexAId $msTexA.KeyBytes
$msMatB=Build-FixMat $msMatBId $true $msTexBId $msTexB.KeyBytes
$msMatC=Build-FixMat $msMatCId $false '' $null
$msMatUnused=Build-FixMat $msMatUnusedId $false '' $null

$matKeys=@{}
$matKeys[$msMatAId]=$msMatA.KeyBytes
$matKeys[$msMatBId]=$msMatB.KeyBytes
$matKeys[$msMatCId]=$msMatC.KeyBytes
$matKeys[$msMatUnusedId]=$msMatUnused.KeyBytes
$changedKey=[byte[]]$msMatUnused.KeyBytes.Clone();$changedKey[0]=$changedKey[0] -bxor 0xff
$matKeysChanged=@{}
$matKeysChanged[$msMatAId]=$msMatA.KeyBytes
$matKeysChanged[$msMatBId]=$msMatB.KeyBytes
$matKeysChanged[$msMatCId]=$msMatC.KeyBytes
$matKeysChanged[$msMatUnusedId]=$changedKey

$key64='slot_64_01234567890123456789012345678901234567890123456789012345'
if($key64.Length -ne 64){throw 'Expected 64-byte slot key'}
$msVerts=@(
    @([float]-0.5,[float]-0.5,[float]0,[float]0,[float]0,[float]1,[float]0,[float]0),
    @([float]0.0,[float]0.5,[float]0,[float]0,[float]0,[float]1,[float]0.5,[float]1),
    @([float]0.5,[float]-0.5,[float]0,[float]0,[float]0,[float]1,[float]1,[float]0),
    @([float]1.0,[float]-0.5,[float]0,[float]0,[float]0,[float]1,[float]0,[float]0),
    @([float]1.5,[float]0.5,[float]0,[float]0,[float]0,[float]1,[float]0.5,[float]1),
    @([float]2.0,[float]-0.5,[float]0,[float]0,[float]0,[float]1,[float]1,[float]0),
    @([float]2.5,[float]-0.5,[float]0,[float]0,[float]0,[float]1,[float]0,[float]0),
    @([float]3.0,[float]0.5,[float]0,[float]0,[float]0,[float]1,[float]0.5,[float]1),
    @([float]3.5,[float]-0.5,[float]0,[float]0,[float]0,[float]1,[float]1,[float]0)
)
$msIndices=@([uint32]0,1,2,3,4,5,6,7,8)
$msSlots=@(
    @{Key='base_brick';DefaultId=$msMatAId},
    @{Key='accent_trim';DefaultId=$msMatBId},
    @{Key=$key64;DefaultId=$msMatCId},
    @{Key='unused_zero';DefaultId='none'},
    @{Key='unused_nonzero';DefaultId=$msMatUnusedId}
)
$msSections=@(
    @{FirstIndex=0;IndexCount=3;SlotKey='base_brick'},
    @{FirstIndex=3;IndexCount=3;SlotKey='accent_trim'},
    @{FirstIndex=6;IndexCount=3;SlotKey=$key64}
)
$msValid=Build-JetCook3 $msMeshValidId $StartupPlatform $msVerts $msIndices $msSlots $msSections $matKeys
$msReorderedSlots=@($msSlots[3],$msSlots[1],$msSlots[4],$msSlots[0],$msSlots[2])
$msReorderedSections=@($msSections[2],$msSections[0],$msSections[1])
$msReordered=Build-JetCook3 $msMeshValidId $StartupPlatform $msVerts $msIndices $msReorderedSlots $msReorderedSections $matKeys
$msDepChanged=Build-JetCook3 $msMeshValidId $StartupPlatform $msVerts $msIndices $msSlots $msSections $matKeysChanged

function Write-JetMesh2Source([string]$Path,[string]$Id,[float[][]]$Verts,[uint32[]]$Indices,[object[]]$Slots,[object[]]$Sections){
    $sb=[Text.StringBuilder]::new()
    [void]$sb.AppendLine('JETMESH2')
    [void]$sb.AppendLine("mesh $Id")
    [void]$sb.AppendLine("vertices $($Verts.Count)")
    foreach($v in $Verts){[void]$sb.AppendLine(($v -join ' '))}
    [void]$sb.AppendLine("indices $($Indices.Count)")
    [void]$sb.AppendLine(($Indices -join ' '))
    [void]$sb.AppendLine("slots $($Slots.Count)")
    foreach($s in $Slots){[void]$sb.AppendLine("$($s.Key) $($s.DefaultId)")}
    [void]$sb.AppendLine("sections $($Sections.Count)")
    foreach($sc in $Sections){[void]$sb.AppendLine("$($sc.FirstIndex) $($sc.IndexCount) $($sc.SlotKey)")}
    [IO.File]::WriteAllText($Path,$sb.ToString())
}
Write-JetMesh2Source (Join-Path $meshSectionsDir 'sources/mesh_valid.jetsrc') $msMeshValidId $msVerts $msIndices $msSlots $msSections
Write-JetMesh2Source (Join-Path $meshSectionsDir 'sources/mesh_reordered.jetsrc') $msMeshValidId $msVerts $msIndices $msReorderedSlots $msReorderedSections

# Build exact 32-slot / 32-section valid mesh
$verts32=@();$indices32=@();$slots32=@();$secs32=@()
for($s=0;$s -lt 32;++$s){
    $base=[uint32]($s*3)
    $verts32+=,@([float]($s*1.0),[float]0,[float]0,[float]0,[float]0,[float]1,[float]0,[float]0)
    $verts32+=,@([float]($s*1.0+0.5),[float]1,[float]0,[float]0,[float]0,[float]1,[float]0.5,[float]1)
    $verts32+=,@([float]($s*1.0+1.0),[float]0,[float]0,[float]0,[float]0,[float]1,[float]1,[float]0)
    $indices32+=$base;$indices32+=([uint32]($base+1));$indices32+=([uint32]($base+2))
    $mId=if(($s%3) -eq 0){$msMatAId}elseif(($s%3) -eq 1){$msMatBId}else{$msMatCId}
    $sKey=('slot_{0:D2}' -f $s)
    $slots32+=@{Key=$sKey;DefaultId=$mId}
    $secs32+=@{FirstIndex=($s*3);IndexCount=3;SlotKey=$sKey}
}
$msMesh32=Build-JetCook3 $msMesh32Id $StartupPlatform $verts32 $indices32 $slots32 $secs32 $matKeys

# Deterministic corrupt JETCOOK3 vectors
function Finish-Mutated([byte[]]$b,[string]$Id,[string]$KeyHex){
    $dig=Hex (Hash-Bytes $b)
    @{Id=$Id;Kind=1;Key=$KeyHex;Digest=$dig;Bytes=$b;ByteSize=$b.Length}
}
$cHeader=[byte[]]$msValid.Bytes.Clone();$cHeader[88]=1
$cPostNul=[byte[]]$msValid.Bytes.Clone()
# Slot 0 starts at chunks[2].offset; chunk row 2 offset is u64 at 96 + 2*32 + 8 = 168
$slotTableOff=[BitConverter]::ToInt32($cPostNul,168)
# In slot 0 ('accent_trim' length 11), set byte 12 (after first zero byte at 11) to 'X'
$cPostNul[$slotTableOff+12]=[byte][char]'X'
$cUnsorted=[byte[]]$msValid.Bytes.Clone()
$s0=New-Object byte[] 80;$s1=New-Object byte[] 80
[Array]::Copy($cUnsorted,$slotTableOff,$s0,0,80);[Array]::Copy($cUnsorted,$slotTableOff+80,$s1,0,80)
[Array]::Copy($s1,0,$cUnsorted,$slotTableOff,80);[Array]::Copy($s0,0,$cUnsorted,$slotTableOff+80,80)
$cUsedZero=[byte[]]$msValid.Bytes.Clone()
for($b=64;$b -lt 80;++$b){$cUsedZero[$slotTableOff+$b]=0}
$cBadPart=[byte[]]$msValid.Bytes.Clone()
# chunk row 3 offset at 96 + 3*32 + 8 = 200
$secTableOff=[BitConverter]::ToInt32($cBadPart,200)
# shift section 1 firstIndex from 3 to 6 (gap + overlap!)
[Array]::Copy([BitConverter]::GetBytes([uint32]6),0,$cBadPart,$secTableOff+16,4)
# 33rd slot mutation: copy slot31 style into an extended 33-slot payload
$slots33=$slots32+@(@{Key='slot_99';DefaultId=$msMatCId})
$sortedSlots33=@($slots33|Sort-Object Key -CaseSensitive)
$s33Stream=[IO.MemoryStream]::new();$s33w=[IO.BinaryWriter]::new($s33Stream)
foreach($sl in $sortedSlots33){$s33w.Write((Encode-JetSlotKey $sl.Key));$s33w.Write((Uuid-Bytes $sl.DefaultId))}
$s33w.Dispose();$s33Bytes=$s33Stream.ToArray();$s33Stream.Dispose()
# Rebuild raw 33-slot container with valid offsets
$c33Stream=[IO.MemoryStream]::new();$c33w=[IO.BinaryWriter]::new($c33Stream)
$c33Chunks=@(
    (New-Chunk 1 $verts32.Count 32 0 ([byte[]]$msMesh32.Bytes[256..(256+$verts32.Count*32-1)])),
    (New-Chunk 2 $indices32.Count 2 0 ([byte[]]$msMesh32.Bytes[(256+$verts32.Count*32)..(256+$verts32.Count*32+$indices32.Count*2-1)])),
    (New-Chunk 6 33 80 0 $s33Bytes),
    (New-Chunk 7 32 16 0 ([byte[]]$msMesh32.Bytes[(256+$verts32.Count*32+$indices32.Count*2+$slots32.Count*80)..(256+$verts32.Count*32+$indices32.Count*2+$slots32.Count*80+32*16-1)])),
    (New-Chunk 0x53504544 3 48 0 ([byte[]]$msMesh32.Bytes[($msMesh32.Bytes.Length-3*48)..($msMesh32.Bytes.Length-1)]))
)
[uint64]$off33=256;[uint64]$tot33=256;foreach($c in $c33Chunks){$tot33+=$c.Bytes.Length}
$c33w.Write([Text.Encoding]::ASCII.GetBytes('JETCOOK3'));$c33w.Write([uint32]3);$c33w.Write([uint32]96)
$c33w.Write((Uuid-Bytes $msMesh32Id));$c33w.Write($msMesh32.KeyBytes);$c33w.Write($tot33);$c33w.Write([uint64]96);$c33w.Write([uint32]5);$c33w.Write([uint32]1);$c33w.Write([uint64]0)
foreach($c in $c33Chunks){$c33w.Write([uint32]$c.Tag);$c33w.Write([uint32]$c.Count);$c33w.Write($off33);$c33w.Write([uint64]$c.Bytes.Length);$c33w.Write([uint32]$c.Stride);$c33w.Write([uint32]$c.Auxiliary);$off33+=$c.Bytes.Length}
foreach($c in $c33Chunks){$c33w.Write([byte[]]$c.Bytes)}
$c33w.Dispose();$c33Bytes=$c33Stream.ToArray();$c33Stream.Dispose()

# Corrupt DEPS mismatch: drop last dep row and fix chunk[4] + totalLength
$origDepOff=[BitConverter]::ToInt32($msValid.Bytes,96+4*32+8)
$origDepCount=[BitConverter]::ToUInt32($msValid.Bytes,96+4*32+4)
$newDepBytes=$origDepCount - 1
[byte[]]$prefix=[byte[]]($msValid.Bytes[0..($msValid.Bytes.Length-49)])
[Array]::Copy([BitConverter]::GetBytes([uint64]($prefix.Length)),0,$prefix,64,8)
[Array]::Copy([BitConverter]::GetBytes([uint32]$newDepBytes),0,$prefix,96+4*32+4,4)
[Array]::Copy([BitConverter]::GetBytes([uint64]($newDepBytes*48)),0,$prefix,96+4*32+16,8)

$msFiles=[ordered]@{
    'MeshSections/tex_a.jec'=$msTexA
    'MeshSections/tex_b.jec'=$msTexB
    'MeshSections/mat_a.jec'=$msMatA
    'MeshSections/mat_b.jec'=$msMatB
    'MeshSections/mat_c.jec'=$msMatC
    'MeshSections/mat_unused.jec'=$msMatUnused
    'MeshSections/mesh_valid.jec'=$msValid
    'MeshSections/mesh_reordered.jec'=$msReordered
    'MeshSections/mesh_dep_changed.jec'=$msDepChanged
    'MeshSections/mesh_32slots.jec'=$msMesh32
    'MeshSections/corrupt_header.jec'=(Finish-Mutated $cHeader $msMeshValidId $msValid.Key)
    'MeshSections/corrupt_postnul_key.jec'=(Finish-Mutated $cPostNul $msMeshValidId $msValid.Key)
    'MeshSections/corrupt_unsorted_slots.jec'=(Finish-Mutated $cUnsorted $msMeshValidId $msValid.Key)
    'MeshSections/corrupt_used_zero_default.jec'=(Finish-Mutated $cUsedZero $msMeshValidId $msValid.Key)
    'MeshSections/corrupt_bad_partition.jec'=(Finish-Mutated $cBadPart $msMeshValidId $msValid.Key)
    'MeshSections/corrupt_33_slots.jec'=(Finish-Mutated $c33Bytes $msMesh32Id $msMesh32.Key)
    'MeshSections/corrupt_deps_mismatch.jec'=(Finish-Mutated $prefix $msMeshValidId $msValid.Key)
}
$msIndex=@()
foreach($rel in $msFiles.Keys){
    $item=$msFiles[$rel]
    [IO.File]::WriteAllBytes((Join-Path $OutputDirectory $rel),$item.Bytes)
    $msIndex+="$rel $($item.Kind) $($item.Id) $($item.Key) $($item.Digest) $($item.ByteSize)"
}
[IO.File]::WriteAllText((Join-Path $meshSectionsDir 'index.txt'),($msIndex -join "`n")+"`n")
[ordered]@{SchemaVersion=1;Profile=$Profile;Platform=$StartupPlatform;Assets=@($msFiles.Keys|ForEach-Object {
    $it=$msFiles[$_];[pscustomobject][ordered]@{Path=$_;Kind=$it.Kind;Id=$it.Id;Key=$it.Key;Digest=$it.Digest;ByteSize=$it.ByteSize}
})}|ConvertTo-Json -Depth 6|Set-Content -Encoding UTF8 (Join-Path $meshSectionsDir 'manifest.json')

if($IncludeWorldLevelPrototypes){
    if(-not $PrototypeDirectory){$PrototypeDirectory=Join-Path $repoRoot 'DerivedData/WorldLevelPrototypes'}
    foreach($projectName in @('Sandbox')){
        $source=Join-Path $PrototypeDirectory "$projectName/level-prototype.bin"
        if(!(Test-Path -LiteralPath $source)){throw 'Project-owned prototype cook is required before native fixture preparation.'}
        Copy-Item -LiteralPath $source -Destination (Join-Path $OutputDirectory "$projectName/level-prototype.bin") -Force
    }
}

if($IncludeLevelStartup){& (Join-Path $repoRoot 'Tests/Integration/prepare-level-startup.ps1') -OutputDirectory $OutputDirectory -Platform $StartupPlatform}
