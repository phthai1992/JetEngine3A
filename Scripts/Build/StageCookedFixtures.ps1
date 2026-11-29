[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Destination,[string]$RepositoryRoot,[ValidateSet('Windows','Android')][string]$Platform='Windows',[ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy',[string]$Project,[switch]$IncludeOptInModels,[switch]$VerifyCodec)
$ErrorActionPreference='Stop'
if(-not $RepositoryRoot){$RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))}
$RepositoryRoot=[IO.Path]::GetFullPath($RepositoryRoot);$Destination=[IO.Path]::GetFullPath($Destination)
if(-not $Destination.StartsWith($RepositoryRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'Cooked staging must stay in the repository.'}
$relative=$Destination.Substring($RepositoryRoot.Length).TrimStart('\','/')
if($relative -notmatch '^(?:Binaries|Intermediate|Saved)[\\/]'){throw 'Cooked fixture staging must remain under generated outputs.'}
$sha=[Security.Cryptography.SHA256]::Create()
$suffix = ''
if($IncludeOptInModels){$suffix='|optin-models'}
$keySeed=$Destination.ToLowerInvariant()+$suffix
try{$key=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($keySeed)))).Replace('-','').Substring(0,24)}finally{$sha.Dispose()}
$source=Join-Path $RepositoryRoot "Intermediate/ContentCooked/$Platform/$key"
$mutex=[Threading.Mutex]::new($false,"Local\JetEngineCookedStage$key");$locked=$false
$finalDestination=$Destination
$nonce=[guid]::NewGuid().ToString('N').Substring(0,8)
$Destination=Join-Path $finalDestination ('.cook-stage-'+$nonce)
$backup=Join-Path $finalDestination ('Cooked.previous-'+$nonce)
function Assert-OwnedStage([string]$Path){$full=[IO.Path]::GetFullPath($Path);if(!$full.StartsWith($finalDestination.TrimEnd('\','/')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw '[Stage.Cooked] staging path escapes the named destination.'};return $full}
function Publish-Cooked {
    $staged=Assert-OwnedStage (Join-Path $Destination 'Cooked')
    $target=Assert-OwnedStage (Join-Path $finalDestination 'Cooked')
    if(Test-Path -LiteralPath $target){Move-Item -LiteralPath $target -Destination (Assert-OwnedStage $backup)}
    try{Move-Item -LiteralPath $staged -Destination $target}catch{if(Test-Path -LiteralPath $backup){Move-Item -LiteralPath (Assert-OwnedStage $backup) -Destination $target};throw}
}
try{
    $locked=$mutex.WaitOne([TimeSpan]::FromSeconds(30));if(-not $locked){throw 'Cooked fixture staging is busy.'}
if($CompositionProfile -eq 'LevelStreaming'){
    $selections=if($Project){@($Project)}else{@('Sandbox','ContentValidation')};$allAssets=@();$allShaders=@();$allMaterialPackages=@{};$roots=@();$rootSchema=0;$firstStartup=$null
    foreach($name in $selections){
        $projectOutput=Join-Path $source $name
        $receiptOut=if($VerifyCodec){Join-Path $source ($name+'.codec-receipt.json')}else{''}
        & (Join-Path $RepositoryRoot 'Scripts/Build/CookProjectContent.ps1') -Platform $Platform -RepositoryRoot $RepositoryRoot -OutputDirectory $projectOutput -CompositionProfile LevelStreaming -Project $name -IncludeOptInModels:$IncludeOptInModels -VerifyCodec:$VerifyCodec -CodecReceiptPath $receiptOut|Out-Null
        . (Join-Path $PSScriptRoot 'VerifyCookedClosure.ps1')
        $manifest=Assert-JetCookedClosure $projectOutput
        if($rootSchema -and $rootSchema -ne $manifest.SchemaVersion){throw '[Stage.Cooked] combined selections require the same explicit root mode.'}
        $rootSchema=$manifest.SchemaVersion
        if($rootSchema -eq 2){$roots+=@($manifest.LevelRoots);if(!$firstStartup){$firstStartup=$manifest.StartupLevel}}else{$roots+=@($manifest.WorldRoots)}
        foreach($asset in $manifest.Assets){$from=Join-Path $projectOutput $asset.Path;$to=Join-Path $Destination ('Cooked/'+$asset.Path);New-Item -ItemType Directory -Force (Split-Path -Parent $to)|Out-Null;Copy-Item -LiteralPath $from -Destination $to -Force}
        foreach($pkg in @($manifest.materialPackages|Where-Object {$_})){
            $from=Join-Path $projectOutput $pkg.path
            if(Test-Path -LiteralPath $from -PathType Leaf){
                $to=Join-Path $Destination ('Cooked/'+$pkg.path)
                New-Item -ItemType Directory -Force (Split-Path -Parent $to)|Out-Null
                Copy-Item -LiteralPath $from -Destination $to -Force
            }
            if(!$allMaterialPackages.ContainsKey($pkg.key)){$allMaterialPackages[$pkg.key]=$pkg}
        }
        $catalogPath=Join-Path $Destination ('Cooked/Catalogs/'+$name+'.json')
        New-Item -ItemType Directory -Force (Split-Path -Parent $catalogPath)|Out-Null
        Copy-Item -LiteralPath (Join-Path $projectOutput 'manifest.json') -Destination $catalogPath -Force
        $allAssets+=@($manifest.Assets);$allShaders+=@($manifest.Shaders)
    }
    if($selections.Count -eq 1){$published=$manifest}else{$published=@{SchemaVersion=$rootSchema;Profile="LevelStreaming-$Platform";Assets=$allAssets;Shaders=$allShaders;materialPackages=@($allMaterialPackages.Values|Sort-Object key)};if($rootSchema -eq 2){$published.LevelRoots=$roots;$published.StartupLevel=$firstStartup}else{$published.WorldRoots=$roots}}
    [IO.File]::WriteAllText((Join-Path $Destination 'Cooked/manifest.json'),($published|ConvertTo-Json -Depth 10))
    Publish-Cooked
    return
}
& (Join-Path $RepositoryRoot 'Scripts/Build/CookProjectContent.ps1') -Platform $Platform -RepositoryRoot $RepositoryRoot -OutputDirectory $source|Out-Null
foreach($project in @('Sandbox','ContentValidation')){
    $target=Join-Path $Destination "Cooked/$project"
    New-Item -ItemType Directory -Force $target|Out-Null
    Get-ChildItem -LiteralPath (Join-Path $source $project) -Filter '*.jec' -File|ForEach-Object {Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $target $_.Name) -Force}
}
$materialsSrc=Join-Path $source 'Materials'
if(Test-Path -LiteralPath $materialsSrc -PathType Container){
    $materialsDst=Join-Path $Destination 'Cooked/Materials'
    New-Item -ItemType Directory -Force $materialsDst|Out-Null
    Get-ChildItem -LiteralPath $materialsSrc -Filter '*.filamat' -File|ForEach-Object {Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $materialsDst $_.Name) -Force}
}
Copy-Item -LiteralPath (Join-Path $source 'manifest.json') -Destination (Join-Path $Destination 'Cooked/manifest.json') -Force
Publish-Cooked
}finally{foreach($temporary in @($Destination,$backup)){if(Test-Path -LiteralPath $temporary){Remove-Item -LiteralPath (Assert-OwnedStage $temporary) -Recurse -Force}};if($locked){$mutex.ReleaseMutex()};$mutex.Dispose()}
