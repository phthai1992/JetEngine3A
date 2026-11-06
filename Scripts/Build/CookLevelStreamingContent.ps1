[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Project,[Parameter(Mandatory=$true)][string]$OutputDirectory,[Parameter(Mandatory=$true)][string]$RepositoryRoot,[ValidateSet('Windows','Android')][string]$Platform='Windows',[string]$ProjectRoot)
$ErrorActionPreference='Stop'
if(!$ProjectRoot){$ProjectRoot=Join-Path $RepositoryRoot "Projects/$Project"}
$projectRoot=[IO.Path]::GetFullPath($ProjectRoot)
$descriptor=Import-PowerShellDataFile (Join-Path $projectRoot 'Project.psd1')
if($descriptor.SchemaVersion -notin @(2,3) -or -not @($descriptor.LevelStreamingCookSources).Count){throw '[Cooker.LevelStreaming] schema 2/3 and explicit technical inputs required.'}
$assetTool=& (Join-Path $PSScriptRoot 'BuildAssetCooker.ps1') -RepositoryRoot $RepositoryRoot
$worldTool=& (Join-Path $PSScriptRoot 'BuildWorldLevelTool.ps1') -RepositoryRoot $RepositoryRoot
$requestedOutput=[IO.Path]::GetFullPath($OutputDirectory).TrimEnd('\','/')
$repo=[IO.Path]::GetFullPath($RepositoryRoot).TrimEnd('\','/')
function Assert-CookOutput([string]$Path){
    $full=[IO.Path]::GetFullPath($Path)
    if(!$full.StartsWith($repo+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw '[Cooker.Output] output escapes repository.'}
    $relative=$full.Substring($repo.Length+1).Replace('\','/')
    if($relative -notmatch '^(Saved|Intermediate|DerivedData|Binaries|Build)/'){throw '[Cooker.Output] ignored generated root required.'}
    return $full
}
[void](Assert-CookOutput $requestedOutput)
$nonce=[guid]::NewGuid().ToString('N').Substring(0,8)
$stage=Assert-CookOutput ($requestedOutput+'.staging-'+$nonce)
$technical=Assert-CookOutput ($requestedOutput+'.technical-'+$nonce)
$backup=Assert-CookOutput ($requestedOutput+'.previous-'+$nonce)
$OutputDirectory=$stage
try{
New-Item -ItemType Directory -Force $technical|Out-Null
$assets=@();$shaders=@();$keys=@{}
foreach($inputSet in $descriptor.LevelStreamingCookSources){
    if($inputSet.Key -cnotmatch '^[a-z][a-z0-9_]{0,63}$' -or $keys.ContainsKey($inputSet.Key) -or $inputSet.Source -cnotmatch '^Content/Source/[^:]*\.jetsrc$' -or $inputSet.Source -match '(?:^|/)\.\.?(/|$)|\\|//'){throw '[Cooker.LevelStreaming] invalid/duplicate technical input.'}
    $keys[$inputSet.Key]=$true
    $source=[IO.Path]::GetFullPath((Join-Path $projectRoot $inputSet.Source))
    if(!$source.StartsWith([IO.Path]::GetFullPath($projectRoot)+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw '[Cooker.LevelStreaming] technical source escapes project.'}
    $shaderRoot=Join-Path $RepositoryRoot $descriptor.ShaderRoot
    $old=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$message=(& $assetTool --source $source --project $Project --asset-set $inputSet.Key --platform $Platform --out $technical --shader-root $shaderRoot 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
    if($code){throw "[Cooker.LevelStreaming] $message"}
    $manifest=Get-Content -Raw (Join-Path $technical ($Project+'.'+$inputSet.Key+'.manifest.json'))|ConvertFrom-Json
    if($manifest.SchemaVersion -ne 1 -or @($manifest.Assets).Count -ne 3){throw '[Cooker.LevelStreaming] incomplete technical manifest.'}
    $assets+=@($manifest.Assets)
    foreach($shader in $manifest.Shaders){
        $prior=@($shaders|Where-Object Key -ceq $shader.Key)
        if($prior.Count){if($prior[0].LayoutKey -ne $shader.LayoutKey -or $prior[0].Variant -ne $shader.Variant -or $prior[0].Vertex -cne $shader.Vertex -or $prior[0].Fragment -cne $shader.Fragment){throw '[Cooker.LevelStreaming] conflicting shader recipe.'}}
        else{$shader|Add-Member -NotePropertyName Project -NotePropertyValue $Project;$shaders+=$shader}
    }
}
if($assets.Count -gt 64 -or @($assets.Id|Sort-Object -Unique).Count -ne $assets.Count -or $shaders.Count -gt 2){throw '[Cooker.LevelStreaming] duplicate IDs or merged catalog/shader cap exceeded.'}
$manifestPath=Join-Path $technical 'manifest.json'
$json=[ordered]@{SchemaVersion=1;Profile="cooker-v1-$Platform";Assets=@($assets|Sort-Object Id);Shaders=@($shaders|Sort-Object Key)}|ConvertTo-Json -Depth 10
if(!(Test-Path $manifestPath) -or [IO.File]::ReadAllText($manifestPath) -cne $json){[IO.File]::WriteAllText($manifestPath,$json)}
$old=$ErrorActionPreference;$ErrorActionPreference='Continue'
try{$message=(& $worldTool cook --project-root $projectRoot --platform $Platform --asset-manifest $manifestPath --out $OutputDirectory 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
if($code){throw "[Cooker.LevelStreaming] $message"}
. (Join-Path $PSScriptRoot 'VerifyCookedClosure.ps1')
[void](Assert-JetCookedClosure $stage)
$same=Test-Path -LiteralPath $requestedOutput -PathType Container
if($same){
    $old=@(Get-ChildItem -LiteralPath $requestedOutput -Recurse -File)
    $new=@(Get-ChildItem -LiteralPath $stage -Recurse -File)
    $same=$old.Count -eq $new.Count
    if($same){foreach($file in $new){$relative=$file.FullName.Substring($stage.Length+1);$prior=Join-Path $requestedOutput $relative;if(!(Test-Path -LiteralPath $prior -PathType Leaf) -or (Get-FileHash -LiteralPath $file.FullName).Hash -cne (Get-FileHash -LiteralPath $prior).Hash){$same=$false;break}}}
}
if(!$same){
    New-Item -ItemType Directory -Force (Split-Path -Parent $requestedOutput)|Out-Null
    if(Test-Path -LiteralPath $requestedOutput){Move-Item -LiteralPath (Assert-CookOutput $requestedOutput) -Destination (Assert-CookOutput $backup)}
    try{Move-Item -LiteralPath (Assert-CookOutput $stage) -Destination (Assert-CookOutput $requestedOutput)}
    catch{if(Test-Path -LiteralPath $backup){Move-Item -LiteralPath (Assert-CookOutput $backup) -Destination (Assert-CookOutput $requestedOutput)};throw}
}
return $requestedOutput
}finally{
    foreach($temporary in @($stage,$technical,$backup)){
        if(Test-Path -LiteralPath $temporary){Remove-Item -LiteralPath (Assert-CookOutput $temporary) -Recurse -Force}
    }
}
