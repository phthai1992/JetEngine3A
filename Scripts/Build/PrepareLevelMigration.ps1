[CmdletBinding()]
param([Parameter(Mandatory=$true)][ValidateSet('Sandbox','ContentValidation')][string]$Project,[Parameter(Mandatory=$true)][string]$Plan,[Parameter(Mandatory=$true)][string]$OutputDirectory,[string]$ProjectRoot)
$ErrorActionPreference='Stop'
$repo=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if(!$ProjectRoot){$ProjectRoot=Join-Path $repo "Projects/$Project"}
$ProjectRoot=[IO.Path]::GetFullPath($ProjectRoot);$Plan=[IO.Path]::GetFullPath($Plan);$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(!$OutputDirectory.StartsWith($repo+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $OutputDirectory.Substring($repo.Length+1) -notmatch '^(Saved|Intermediate|DerivedData)[\\/]'){throw '[Migration.Output] ignored repository output required.'}
$receiptPath=Join-Path $OutputDirectory 'validation.json';if(Test-Path -LiteralPath $receiptPath){throw '[Migration.Output] validation receipt is immutable.'}
$proposal=Get-Content -LiteralPath $Plan -Raw|ConvertFrom-Json
if($proposal.SchemaVersion -ne 1 -or $proposal.ProjectRoot.Replace('/','\').TrimEnd('\') -ine $ProjectRoot.TrimEnd('\') -or $proposal.TargetMode -cne 'LevelDocument' -or $proposal.Mode -notin @('Project','World')){throw '[Migration.Plan] project/schema/mode mismatch.'}
foreach($input in $proposal.Inputs){$source=Join-Path $ProjectRoot $input.Path;if(!(Test-Path -LiteralPath $source -PathType Leaf) -or (Get-FileHash -LiteralPath $source).Hash.ToLowerInvariant() -cne $input.Hash){throw "[Migration.Input] changed $($input.Path)"}}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$stage=Join-Path $OutputDirectory 'project';if(Test-Path -LiteralPath $stage){throw '[Migration.Stage] use a fresh staging directory.'};New-Item -ItemType Directory -Force $stage|Out-Null
foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $ProjectRoot $part) -Destination $stage -Recurse -Force}
foreach($edit in $proposal.Outputs){
    $target=[IO.Path]::GetFullPath((Join-Path $stage $edit.Path));if(!$target.StartsWith($stage+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $edit.Path -match '\\|(?:^|/)\.\.?(/|$)'){throw '[Migration.Output] prospective path escapes staging.'}
    $before=if(Test-Path -LiteralPath $target){(Get-FileHash -LiteralPath $target).Hash.ToLowerInvariant()}else{''};if($before -cne $edit.BeforeHash){throw "[Migration.Preimage] $($edit.Path)"}
    New-Item -ItemType Directory -Force (Split-Path -Parent $target)|Out-Null;[IO.File]::WriteAllText($target,$edit.After);if((Get-FileHash -LiteralPath $target).Hash.ToLowerInvariant() -cne $edit.AfterHash){throw '[Migration.Output] projected bytes do not match plan.'}
}
$checker=& (Join-Path $PSScriptRoot 'BuildAssetCooker.ps1') -RepositoryRoot $repo -Target ($Project+'LevelStreamingContentCheck')
$artifacts=@();function Artifact([string]$Path){@{Path=[IO.Path]::GetFullPath($Path);Hash=(Get-FileHash -LiteralPath $Path).Hash.ToLowerInvariant()}}
function Check-Package([string]$Tree,[string]$Name){
    $package=Join-Path $OutputDirectory $Name
    & (Join-Path $PSScriptRoot 'CookLevelStreamingContent.ps1') -Project $Project -RepositoryRoot $repo -ProjectRoot $Tree -Platform Windows -OutputDirectory $package|Out-Null
    $manifest=Get-Content -LiteralPath (Join-Path $package 'manifest.json') -Raw|ConvertFrom-Json;$arguments=@($package);if($manifest.SchemaVersion -eq 2){$arguments+='--level-roots-only'}
    $log=Join-Path $OutputDirectory ($Name+'-checker.log');$old=$ErrorActionPreference;$ErrorActionPreference='Continue';try{$text=(& $checker @arguments 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old};[IO.File]::WriteAllText($log,$text);if($code -ne 0){throw "[Migration.Codec] $Project real checker rejected prospective content: $text"}
    $script:artifacts+=@(Get-ChildItem -LiteralPath $package -Recurse -File|Sort-Object FullName|ForEach-Object {Artifact $_.FullName});$script:artifacts+=Artifact $log
    return (Get-Content -LiteralPath (Join-Path $package 'manifest.json') -Raw|ConvertFrom-Json)
}
$manifest=Check-Package $stage 'cooked'
foreach($mapping in $proposal.Mappings){
    if($mapping.LevelId -in $manifest.Assets.Id){continue}
    # Validate nonshipping/editor-only/new standalone entries as additional
    # isolated roots, without changing the prospective source publication.
    $extra=Join-Path $OutputDirectory ('entry-'+$mapping.LevelId);New-Item -ItemType Directory -Force $extra|Out-Null
    foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $stage $part) -Destination $extra -Recurse -Force}
    $metadata=Join-Path $extra 'Project.psd1';$body=[IO.File]::ReadAllText($metadata);$body=[regex]::Replace($body,'SchemaVersion\s*=\s*2','SchemaVersion=3');$body=[regex]::Replace($body,'AdditionalWorldRoots\s*=\s*@\([^)]*\)',"AdditionalLevelRoots=@()");[IO.File]::WriteAllText($metadata,$body);[IO.File]::WriteAllText((Join-Path $extra 'Config/DefaultEngine.ini'),"[Levels]`nGameDefaultLevel=$($mapping.Destination)`n");$null=Check-Package $extra ('extra-'+$mapping.LevelId)
}
$codecSources=@();foreach($folder in @('Framework/Source/SceneFramework','Framework/Source/GameFramework',"Projects/$Project/Source/$Project")){ $codecSources+=@(Get-ChildItem -LiteralPath (Join-Path $repo $folder) -Recurse -File|Where-Object {$_.Extension -in @('.h','.cpp')}|Sort-Object FullName|ForEach-Object {Artifact $_.FullName}) }
$codecSources+=Artifact (Join-Path $repo 'Scripts/Build/JetEngineModules.psd1')
@{SchemaVersion=1;Status='Passed';CheckerExitCode=0;ProjectRoot=$ProjectRoot.Replace('\','/');PlanHash=(Get-FileHash -LiteralPath $Plan).Hash.ToLowerInvariant();Checker=(Artifact $checker);Artifacts=$artifacts;CodecSources=$codecSources}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $receiptPath -Encoding UTF8
return $receiptPath
