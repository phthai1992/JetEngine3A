[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Project,[Parameter(Mandatory=$true)][string]$OutputDirectory,[Parameter(Mandatory=$true)][string]$RepositoryRoot,[ValidateSet('Windows','Android')][string]$Platform='Windows',[string]$ProjectRoot,[switch]$IncludeOptInModels,[switch]$VerifyCodec,[string]$CodecReceiptPath,[string]$MaterialRoot,[switch]$MaterialOnly)
$ErrorActionPreference='Stop'
if(!$ProjectRoot){$ProjectRoot=Join-Path $RepositoryRoot "Projects/$Project"}
$projectRoot=[IO.Path]::GetFullPath($ProjectRoot)
$descriptor=Import-PowerShellDataFile (Join-Path $projectRoot 'Project.psd1')
if($descriptor.SchemaVersion -notin @(2,3) -or -not @($descriptor.LevelStreamingCookSources).Count){throw '[Cooker.LevelStreaming] schema 2/3 and explicit technical inputs required.'}
if(!$MaterialRoot){$MaterialRoot=Join-Path $RepositoryRoot "Intermediate/$Platform/CompiledMaterials"}
$MaterialRoot=[IO.Path]::GetFullPath($MaterialRoot)
if(!(Test-Path -LiteralPath (Join-Path $MaterialRoot 'UnlitColor.filamat') -PathType Leaf) -or !(Test-Path -LiteralPath (Join-Path $MaterialRoot 'UnlitTextured.filamat') -PathType Leaf)){
    & (Join-Path $PSScriptRoot 'CompileFilamentMaterials.ps1') -Platform $Platform -RepositoryRoot $RepositoryRoot | Out-Null
}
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
$assets=@();$assetsById=@{};$shaders=@();$materialPackages=@();$keys=@{};$pass1=@();$pass2=@()
$shaderRoot=if($descriptor.ShaderRoot){Join-Path $RepositoryRoot $descriptor.ShaderRoot}else{$null}
function Merge-TechnicalManifest($Manifest){
    if($Manifest.SchemaVersion -ne 1 -or @($Manifest.Assets).Count -lt 1){throw '[Cooker.LevelStreaming] incomplete technical manifest.'}
    foreach($asset in $Manifest.Assets){
        $id=[string]$asset.Id
        if($assetsById.ContainsKey($id)){
            $prior=$assetsById[$id]
            $priorDeps=@($prior.Dependencies) -join ','
            $newDeps=@($asset.Dependencies) -join ','
            if($prior.Key -cne $asset.Key -or $prior.Digest -cne $asset.Digest -or [int]$prior.Kind -ne [int]$asset.Kind -or $prior.Path -cne $asset.Path -or [uint64]$prior.ByteSize -ne [uint64]$asset.ByteSize -or @($prior.Dependencies).Count -ne @($asset.Dependencies).Count -or $priorDeps -cne $newDeps){
                throw '[Cooker.LevelStreaming] conflicting shared dependency asset in technical catalog.'
            }
        }else{$assetsById[$id]=$asset;$script:assets+=$asset}
    }
    foreach($shader in $Manifest.Shaders){
        $prior=@($script:shaders|Where-Object Key -ceq $shader.Key)
        if($prior.Count){if($prior[0].LayoutKey -ne $shader.LayoutKey -or $prior[0].LayoutVersion -ne $shader.LayoutVersion -or $prior[0].Variant -ne $shader.Variant -or $prior[0].Vertex -cne $shader.Vertex -or $prior[0].Fragment -cne $shader.Fragment){throw '[Cooker.LevelStreaming] conflicting shader recipe.'}}
        else{$shader|Add-Member -NotePropertyName Project -NotePropertyValue $Project;$script:shaders+=$shader}
    }
    foreach($pkg in @($Manifest.materialPackages|Where-Object {$_})){
        $prior=@($script:materialPackages|Where-Object key -ceq $pkg.key)
        if($prior.Count){
            if($prior[0].path -cne $pkg.path -or [uint64]$prior[0].byteSize -ne [uint64]$pkg.byteSize -or $prior[0].digest -cne $pkg.digest -or [uint32]$prior[0].materialVariant -ne [uint32]$pkg.materialVariant -or [uint32]$prior[0].layoutVersion -ne [uint32]$pkg.layoutVersion){
                throw '[Cooker.LevelStreaming] conflicting material package.'
            }
        }else{$script:materialPackages+=$pkg}
    }
}
$selectedCookSources=@($descriptor.LevelStreamingCookSources)
if($IncludeOptInModels){
    $selectedCookSources+=@($descriptor.OptInSectionedCookSources|Where-Object {$_})
    $selectedCookSources+=@($descriptor.OptInModelCookSources|Where-Object {$_})
}
foreach($inputSet in $selectedCookSources){
    if($inputSet.Key -cnotmatch '^[a-z][a-z0-9_]{0,63}$' -or $keys.ContainsKey($inputSet.Key) -or $inputSet.Source -cnotmatch '^Content/Source/[^:]*\.jetsrc$' -or $inputSet.Source -match '(?:^|/)\.\.?(/|$)|\\|//'){throw '[Cooker.LevelStreaming] invalid/duplicate technical input.'}
    $keys[$inputSet.Key]=$true
    $source=[IO.Path]::GetFullPath((Join-Path $projectRoot $inputSet.Source))
    if(!$source.StartsWith([IO.Path]::GetFullPath($projectRoot)+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw '[Cooker.LevelStreaming] technical source escapes project.'}
    $firstLine=(Get-Content -LiteralPath $source -TotalCount 1).Trim()
    if($firstLine -ceq 'JETMESH2'){$pass2+=@(@{Key=$inputSet.Key;Source=$source})}
    else{$pass1+=@(@{Key=$inputSet.Key;Source=$source})}
}
foreach($inputSet in $pass1){
    $pass1Args=@('--source',$inputSet.Source,'--project',$Project,'--asset-set',$inputSet.Key,'--platform',$Platform,'--out',$technical,'--material-root',$MaterialRoot)
    if(!$MaterialOnly -and $shaderRoot){$pass1Args+=@('--shader-root',$shaderRoot)}
    $old=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$message=(& $assetTool @pass1Args 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
    if($code){throw "[Cooker.LevelStreaming] $message"}
    $manifest=Get-Content -Raw (Join-Path $technical ($Project+'.'+$inputSet.Key+'.manifest.json'))|ConvertFrom-Json
    if(@($manifest.Assets).Count -ne 3){throw '[Cooker.LevelStreaming] incomplete technical manifest.'}
    Merge-TechnicalManifest $manifest
}
if($assets.Count -gt 64 -or @($assets.Id|Sort-Object -Unique).Count -ne $assets.Count -or $shaders.Count -gt 2 -or $materialPackages.Count -gt 16){throw '[Cooker.LevelStreaming] duplicate IDs or merged catalog/shader/material cap exceeded.'}
$manifestPath=Join-Path $technical 'manifest.json'
$json=[ordered]@{SchemaVersion=1;Profile="cooker-v1-$Platform";Assets=@($assets|Sort-Object Id);Shaders=@($shaders|Sort-Object Key);materialPackages=@($materialPackages|Sort-Object key)}|ConvertTo-Json -Depth 10
if(!(Test-Path $manifestPath) -or [IO.File]::ReadAllText($manifestPath) -cne $json){[IO.File]::WriteAllText($manifestPath,$json)}
foreach($inputSet in $pass2){
    $pass2Args=@('--source',$inputSet.Source,'--project',$Project,'--asset-set',$inputSet.Key,'--platform',$Platform,'--out',$technical,'--asset-manifest',$manifestPath)
    $old=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$message=(& $assetTool @pass2Args 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
    if($code){throw "[Cooker.LevelStreaming] $message"}
    $manifest=Get-Content -Raw (Join-Path $technical ($Project+'.'+$inputSet.Key+'.manifest.json'))|ConvertFrom-Json
    Merge-TechnicalManifest $manifest
}
if($pass2.Count){
    if($assets.Count -gt 64 -or @($assets.Id|Sort-Object -Unique).Count -ne $assets.Count -or $shaders.Count -gt 2 -or $materialPackages.Count -gt 16){throw '[Cooker.LevelStreaming] duplicate IDs or merged catalog/shader/material cap exceeded.'}
    $json=[ordered]@{SchemaVersion=1;Profile="cooker-v1-$Platform";Assets=@($assets|Sort-Object Id);Shaders=@($shaders|Sort-Object Key);materialPackages=@($materialPackages|Sort-Object key)}|ConvertTo-Json -Depth 10
    if([IO.File]::ReadAllText($manifestPath) -cne $json){[IO.File]::WriteAllText($manifestPath,$json)}
}
$worldArgs=@('cook','--project-root',$projectRoot,'--platform',$Platform,'--asset-manifest',$manifestPath,'--out',$OutputDirectory)
if($IncludeOptInModels){$worldArgs+='--include-optin-models'}
$old=$ErrorActionPreference;$ErrorActionPreference='Continue'
try{$message=(& $worldTool @worldArgs 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
if($code){throw "[Cooker.LevelStreaming] $message"}
. (Join-Path $PSScriptRoot 'VerifyCookedClosure.ps1')
$stagedManifest=Assert-JetCookedClosure $stage
if($VerifyCodec -or $CodecReceiptPath){
    $checkTarget=$Project+'LevelStreamingContentCheck'
    $checkerTool=& (Join-Path $PSScriptRoot 'BuildWorldLevelTool.ps1') -RepositoryRoot $RepositoryRoot -Target $checkTarget
    $checkArgs=@($stage)
    if($stagedManifest.SchemaVersion -eq 2){$checkArgs+='--level-roots-only'}
    $oldCheck=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$checkText=(& $checkerTool @checkArgs 2>&1|Out-String);$checkCode=$LASTEXITCODE}finally{$ErrorActionPreference=$oldCheck}
    if($checkCode -ne 0 -or $checkText -notmatch 'gameplayConstructors=0'){
        throw "[Cooker.LevelStreaming.Codec] $checkTarget failed before publish (exit=$checkCode): $checkText"
    }
}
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
if($CodecReceiptPath){
    $receiptFull=Assert-CookOutput $CodecReceiptPath
    New-Item -ItemType Directory -Force (Split-Path -Parent $receiptFull)|Out-Null
    $receipt=[ordered]@{
        SchemaVersion=1
        Project=$Project
        Platform=$Platform
        IncludeOptInModels=[bool]$IncludeOptInModels
        PackageSchemaVersion=$stagedManifest.SchemaVersion
        ManifestHash=(Get-FileHash -LiteralPath (Join-Path $requestedOutput 'manifest.json') -Algorithm SHA256).Hash
        CheckerTarget=$checkTarget
        CheckerHash=(Get-FileHash -LiteralPath $checkerTool -Algorithm SHA256).Hash
        AssetCount=@($stagedManifest.Assets).Count
        GameplayConstructors=0
        OutputDirectory=$requestedOutput
        CheckerOutput=$checkText.Trim()
    }|ConvertTo-Json -Depth 6
    [IO.File]::WriteAllText($receiptFull,$receipt)
}
return $requestedOutput
}finally{
    foreach($temporary in @($stage,$technical,$backup)){
        if(Test-Path -LiteralPath $temporary){Remove-Item -LiteralPath (Assert-CookOutput $temporary) -Recurse -Force}
    }
}
