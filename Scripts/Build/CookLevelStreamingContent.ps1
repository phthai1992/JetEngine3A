[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Project,[Parameter(Mandatory=$true)][string]$OutputDirectory,[Parameter(Mandatory=$true)][string]$RepositoryRoot,[ValidateSet('Windows','Android')][string]$Platform='Windows',[ValidateSet('Desktop','Mobile')][string]$Profile,[string]$ProjectRoot,[switch]$IncludeOptInModels,[switch]$VerifyCodec,[string]$CodecReceiptPath,[string]$MaterialRoot,[switch]$MaterialOnly)
$ErrorActionPreference='Stop'
$effectiveProfile=if($PSBoundParameters.ContainsKey('Profile') -and $Profile){$Profile}elseif($Platform -eq 'Android'){'Mobile'}else{'Desktop'}
if(!$ProjectRoot){$ProjectRoot=Join-Path $RepositoryRoot "Projects/$Project"}
$projectRoot=[IO.Path]::GetFullPath($ProjectRoot)
$descriptor=Import-PowerShellDataFile (Join-Path $projectRoot 'Project.psd1')
if($descriptor.SchemaVersion -notin @(2,3)){throw '[Cooker.LevelStreaming] schema 2/3 required.'}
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
$shaderRoot=if($descriptor.ShaderRoot){Join-Path $RepositoryRoot $descriptor.ShaderRoot}else{$null}
$cookArgs=@('cook-content','--project-root',$projectRoot,'--platform',$Platform,'--profile',$effectiveProfile,'--material-root',$MaterialRoot,'--out',$technical)
if(!$MaterialOnly -and $shaderRoot){$cookArgs+=@('--shader-root',$shaderRoot)}
$old=$ErrorActionPreference;$ErrorActionPreference='Continue'
try{$message=(& $assetTool @cookArgs 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old}
if($code){throw "[Cooker.LevelStreaming] $message"}
$manifestPath=Join-Path $technical 'manifest.json'
if(!(Test-Path -LiteralPath $manifestPath -PathType Leaf)){throw '[Cooker.LevelStreaming] AssetCooker cook-content did not emit manifest.json.'}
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
        Profile=$effectiveProfile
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
    foreach($path in @($stage,$technical,$backup)){if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath (Assert-CookOutput $path) -Recurse -Force}}
}
