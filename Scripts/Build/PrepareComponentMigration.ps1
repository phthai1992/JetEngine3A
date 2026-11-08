[CmdletBinding()]
param([Parameter(Mandatory=$true)][ValidateSet('Sandbox','ContentValidation')][string]$Project,[Parameter(Mandatory=$true)][string]$Plan,[Parameter(Mandatory=$true)][string]$OutputDirectory,[string]$ProjectRoot)
$ErrorActionPreference='Stop'
$repo=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if(!$ProjectRoot){$ProjectRoot=Join-Path $repo "Projects/$Project"}
$ProjectRoot=[IO.Path]::GetFullPath($ProjectRoot);$Plan=[IO.Path]::GetFullPath($Plan);$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(!$OutputDirectory.StartsWith($repo+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $OutputDirectory.Substring($repo.Length+1) -notmatch '^(Saved|Intermediate|DerivedData)[\\/]'){throw '[Migration.Output] ignored repository output required.'}
$receiptPath=Join-Path $OutputDirectory 'validation.json';if(Test-Path -LiteralPath $OutputDirectory){throw '[Migration.Output] use a fresh immutable output directory.'}
$proposal=Get-Content -LiteralPath $Plan -Raw|ConvertFrom-Json
if($proposal.SchemaVersion -ne 2 -or $proposal.Operation -cne 'LevelUpgradeV3' -or $proposal.SourceSemanticVersion -notin @(1,2) -or $proposal.TargetSemanticVersion -ne 3 -or $proposal.ProjectRoot.Replace('/','\').TrimEnd('\') -ine $ProjectRoot.TrimEnd('\')){throw '[Migration.Plan] project/schema/mode mismatch.'}
foreach($inputRecord in $proposal.Inputs){$source=Join-Path $ProjectRoot $inputRecord.Path;if(!(Test-Path -LiteralPath $source -PathType Leaf) -or (Get-FileHash -LiteralPath $source).Hash.ToLowerInvariant() -cne $inputRecord.Hash){throw "[Migration.Input] changed $($inputRecord.Path)"}}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
# Regenerate the deterministic operation-specific plan before copying any bytes.
# This checks full inventory, exact conversion, sidecar identity and output ownership.
$tool=& (Join-Path $PSScriptRoot 'BuildWorldLevelTool.ps1') -RepositoryRoot $repo
$verified=Join-Path $OutputDirectory 'verified-plan.json'
& $tool migrate-level --project-root $ProjectRoot --source $proposal.Source --schema 3 --dry-run --out $verified | Out-Null
if($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath $verified).Hash -cne (Get-FileHash -LiteralPath $Plan).Hash){throw '[Migration.Plan] saved plan differs from current exact conversion/preimages.'}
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
$sidecar=Join-Path $ProjectRoot ($proposal.Source+'.meta');$stagedSidecar=Join-Path $stage ($proposal.Source+'.meta')
if((Get-FileHash -LiteralPath $sidecar).Hash -cne (Get-FileHash -LiteralPath $stagedSidecar).Hash){throw '[Migration.Identity] sidecar changed.'}
if($proposal.AssetId -notin $manifest.Assets.Id){
    # An unshipped Level still needs real-codec certification as a selected root.
    $extra=Join-Path $OutputDirectory 'selected-level';New-Item -ItemType Directory -Force $extra|Out-Null
    foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $stage $part) -Destination $extra -Recurse -Force}
    $metadata=Join-Path $extra 'Project.psd1';$body=[IO.File]::ReadAllText($metadata);$body=[regex]::Replace($body,'SchemaVersion\s*=\s*2','SchemaVersion=3');$body=[regex]::Replace($body,'AdditionalWorldRoots\s*=\s*@\([^)]*\)',"AdditionalLevelRoots=@()");[IO.File]::WriteAllText($metadata,$body);[IO.File]::WriteAllText((Join-Path $extra 'Config/DefaultEngine.ini'),"[Levels]`nGameDefaultLevel=$($proposal.Source)`n");$selected=Check-Package $extra 'selected-cooked'
    if($proposal.AssetId -notin $selected.Assets.Id){throw '[Migration.Codec] selected Level absent from checked package.'}
}
$codecSources=@();foreach($folder in @('Framework/Source/SceneFramework','Framework/Source/GameFramework',"Projects/$Project/Source/$Project")){ $codecSources+=@(Get-ChildItem -LiteralPath (Join-Path $repo $folder) -Recurse -File|Where-Object {$_.Extension -in @('.h','.cpp')}|Sort-Object FullName|ForEach-Object {Artifact $_.FullName}) }
$codecSources+=Artifact (Join-Path $repo 'Scripts/Build/JetEngineModules.psd1')
$codecSources+=Artifact $PSCommandPath;$codecSources+=Artifact $tool
@{SchemaVersion=2;Operation='LevelUpgradeV3';Source=$proposal.Source;Status='Passed';CheckerExitCode=0;ProjectRoot=$ProjectRoot.Replace('\','/');PlanHash=(Get-FileHash -LiteralPath $Plan).Hash.ToLowerInvariant();Checker=(Artifact $checker);Artifacts=$artifacts;CodecSources=$codecSources}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $receiptPath -Encoding UTF8
return $receiptPath
