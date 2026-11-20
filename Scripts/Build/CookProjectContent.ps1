[CmdletBinding()]
param([ValidateSet('Windows','Android')][string]$Platform='Windows',[string]$OutputDirectory,[string]$RepositoryRoot,[ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy',[Alias('Project')][string]$SelectedProject,[switch]$IncludeOptInModels,[switch]$VerifyCodec,[string]$CodecReceiptPath,[string]$MaterialRoot,[switch]$MaterialOnly)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSHOME 'Modules/Microsoft.PowerShell.Utility/Microsoft.PowerShell.Utility.psd1')
if(!$RepositoryRoot){$RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))}
if(!$OutputDirectory){$OutputDirectory=Join-Path $RepositoryRoot "Intermediate/Cooked/$Platform"}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(!$OutputDirectory.StartsWith($RepositoryRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $OutputDirectory -notmatch '[\\/](Intermediate|DerivedData|Saved)[\\/]'){throw '[Cooker.Output] generated content must remain in ignored repository output.'}
if($CompositionProfile -eq 'LevelStreaming'){if($SelectedProject -notin @('Sandbox','ContentValidation')){throw '[Cooker.LevelStreaming] an explicit project is required.'};$lsParams=@{Project=$SelectedProject;RepositoryRoot=$RepositoryRoot;OutputDirectory=$OutputDirectory;Platform=$Platform;IncludeOptInModels=$IncludeOptInModels;VerifyCodec=$VerifyCodec;CodecReceiptPath=$CodecReceiptPath;MaterialOnly=$MaterialOnly};if($MaterialRoot){$lsParams.MaterialRoot=$MaterialRoot};return & (Join-Path $PSScriptRoot 'CookLevelStreamingContent.ps1') @lsParams}
if(!$MaterialRoot){$MaterialRoot=Join-Path $RepositoryRoot "Intermediate/$Platform/CompiledMaterials"}
$MaterialRoot=[IO.Path]::GetFullPath($MaterialRoot)
if(!(Test-Path -LiteralPath (Join-Path $MaterialRoot 'UnlitColor.filamat') -PathType Leaf) -or !(Test-Path -LiteralPath (Join-Path $MaterialRoot 'UnlitTextured.filamat') -PathType Leaf)){
    & (Join-Path $PSScriptRoot 'CompileFilamentMaterials.ps1') -Platform $Platform -RepositoryRoot $RepositoryRoot | Out-Null
}
$tool=& (Join-Path $PSScriptRoot 'BuildAssetCooker.ps1') -RepositoryRoot $RepositoryRoot
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$assets=@();$lines=@();$shaders=@();$materialPackages=@{}
foreach($directory in Get-ChildItem (Join-Path $RepositoryRoot 'Projects') -Directory|Sort-Object Name){
    $file=Join-Path $directory.FullName 'Project.psd1';if(!(Test-Path $file)){continue}
    $project=Import-PowerShellDataFile $file;if(!$project.CookSource){continue}
    $source=Join-Path $RepositoryRoot $project.CookSource
    $cookArgs=@('--source',$source,'--project',$project.Name,'--platform',$Platform,'--out',$OutputDirectory,'--material-root',$MaterialRoot)
    if(!$MaterialOnly -and $project.ShaderRoot){$shaderRoot=Join-Path $RepositoryRoot $project.ShaderRoot;$cookArgs+=@('--shader-root',$shaderRoot)}
    $oldError=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$text=(& $tool @cookArgs 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$oldError}
    if($code){throw "[Cooker.Process] $text"}
    $manifest=Get-Content -Raw (Join-Path $OutputDirectory ($project.Name+'.manifest.json'))|ConvertFrom-Json
    if($manifest.SchemaVersion -ne 1 -or @($manifest.Assets).Count -ne 3){throw '[Cooker.Manifest] incomplete native cooker output.'}
    $assets+=@($manifest.Assets);$lines+=@(Get-Content (Join-Path $OutputDirectory ($project.Name+'.index.txt')))
    foreach($shader in $manifest.Shaders){$shader|Add-Member -NotePropertyName Project -NotePropertyValue $project.Name;$shaders+=$shader}
    foreach($pkg in @($manifest.materialPackages|Where-Object {$_})){
        if($materialPackages.ContainsKey($pkg.key)){
            $prior=$materialPackages[$pkg.key]
            if($prior.path -cne $pkg.path -or [uint64]$prior.byteSize -ne [uint64]$pkg.byteSize -or $prior.digest -cne $pkg.digest -or [uint32]$prior.materialVariant -ne [uint32]$pkg.materialVariant -or [uint32]$prior.layoutVersion -ne [uint32]$pkg.layoutVersion){
                throw '[Cooker.MaterialPackages] conflicting material package entry.'
            }
        }else{$materialPackages[$pkg.key]=$pkg}
    }
}
if(!$assets.Count -or @($assets.Id|Select-Object -Unique).Count -ne $assets.Count){throw '[Cooker.Identity] empty registry or duplicate authored AssetId.'}
function Write-Changed([string]$Path,[string]$Value){if(!(Test-Path $Path) -or [IO.File]::ReadAllText($Path) -cne $Value){[IO.File]::WriteAllText($Path,$Value)}}
Write-Changed (Join-Path $OutputDirectory 'index.txt') (($lines|Sort-Object) -join "`n")
$manifest=[ordered]@{SchemaVersion=1;Profile="cooker-v1-$Platform";ToolHash=(Get-FileHash $tool).Hash;Assets=@($assets|Sort-Object Id);Shaders=@($shaders|Sort-Object Project,Key);materialPackages=@($materialPackages.Values|Sort-Object key)}|ConvertTo-Json -Depth 8
Write-Changed (Join-Path $OutputDirectory 'manifest.json') $manifest
return $OutputDirectory
