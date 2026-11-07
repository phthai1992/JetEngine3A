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
foreach($project in @('Sandbox','ContentValidation')){
    $source=Import-PowerShellDataFile (Join-Path $InputRoot "Projects/$project/Content/Fixtures/Scene.psd1")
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

if($IncludeWorldLevelPrototypes){
    if(-not $PrototypeDirectory){$PrototypeDirectory=Join-Path $repoRoot 'DerivedData/WorldLevelPrototypes'}
    foreach($projectName in @('Sandbox','ContentValidation')){
        $source=Join-Path $PrototypeDirectory "$projectName/level-prototype.bin"
        if(!(Test-Path -LiteralPath $source)){throw 'Project-owned prototype cook is required before native fixture preparation.'}
        Copy-Item -LiteralPath $source -Destination (Join-Path $OutputDirectory "$projectName/level-prototype.bin") -Force
    }
}

if($IncludeLevelStartup){& (Join-Path $repoRoot 'Tests/Integration/prepare-level-startup.ps1') -OutputDirectory $OutputDirectory -Platform $StartupPlatform}
