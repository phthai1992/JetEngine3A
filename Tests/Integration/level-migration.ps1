[CmdletBinding()]
param([string]$OutputDirectory)
$ErrorActionPreference='Stop'
$repo=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if(!$OutputDirectory){$OutputDirectory=Join-Path $repo ('Saved/Validation/level-migration-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(!$OutputDirectory.StartsWith($repo+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or $OutputDirectory.Substring($repo.Length+1) -notmatch '^(Saved|Intermediate|DerivedData)[\\/]'){throw 'Ignored repository output required.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$tool=& (Join-Path $repo 'Scripts/Build/BuildWorldLevelTool.ps1') -RepositoryRoot $repo
function Tool([string[]]$Arguments){$old=$ErrorActionPreference;$ErrorActionPreference='Continue';try{$text=(& $tool @Arguments 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$old};if($code){throw $text};$text}
function Snapshot([string]$Source){@{Files=@(Get-ChildItem -LiteralPath (Join-Path $Source 'Content') -Recurse -File|Sort-Object FullName|ForEach-Object {$_.FullName.Substring($Source.Length+1)+'='+(Get-FileHash -LiteralPath $_.FullName).Hash});Ini=(Get-FileHash -LiteralPath (Join-Path $Source 'Config/DefaultEngine.ini')).Hash;Metadata=(Get-FileHash -LiteralPath (Join-Path $Source 'Project.psd1')).Hash}|ConvertTo-Json -Compress -Depth 4}
$cases=@()
foreach($project in @('Sandbox','ContentValidation')){
    $source=Join-Path $OutputDirectory ($project+'-source');New-Item -ItemType Directory -Force $source|Out-Null
    foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $repo "Projects/$project/$part") -Destination $source -Recurse -Force}
    # Explicit legacy fixture remains usable after the real projects migrate.
    $metadata=Join-Path $source 'Project.psd1';$body=[IO.File]::ReadAllText($metadata);$body=[regex]::Replace($body,'SchemaVersion\s*=\s*3','SchemaVersion=2');$body=[regex]::Replace($body,'AdditionalLevelRoots\s*=\s*@\([^)]*\)',"AdditionalWorldRoots=@('Content/Worlds/Alternate.jetworld','Content/Worlds/Resources.jetworld')");[IO.File]::WriteAllText($metadata,$body)
    [IO.File]::WriteAllText((Join-Path $source 'Config/DefaultEngine.ini'),"[Worlds]`nGameDefaultWorld=Content/Worlds/Default.jetworld`n")
    $mappingPath=Join-Path $OutputDirectory ($project+'-mapping.json')
    @{SchemaVersion=1;Worlds=@(@{Source='Content/Worlds/Default.jetworld';Destination='Content/Levels/MigrationDefault.jetlevel'},@{Source='Content/Worlds/Alternate.jetworld';Destination='Content/Levels/MigrationAlternate.jetlevel'},@{Source='Content/Worlds/Resources.jetworld';Destination='Content/Levels/MigrationResources.jetlevel'})}|ConvertTo-Json -Depth 5|Set-Content -LiteralPath $mappingPath -Encoding UTF8
    $plan=Join-Path $OutputDirectory ($project+'-plan.json');$before=Snapshot $source
    Tool @('migrate-project','--project-root',$source,'--mapping',$mappingPath,'--dry-run','--out',$plan)|Out-Null
    if((Snapshot $source) -cne $before){throw '[Migration.Structural] dry-run changed authored source.'}
    $proposal=Get-Content -LiteralPath $plan -Raw|ConvertFrom-Json
    if(@($proposal.Mappings.LevelId|Sort-Object -Unique).Count -ne 3){throw '[Migration.Identity] shared Common collapsed entry identities.'}
    $stage=Join-Path $OutputDirectory ($project+'-validation')
    $receipt=& (Join-Path $repo 'Scripts/Build/PrepareLevelMigration.ps1') -Project $project -ProjectRoot $source -Plan $plan -OutputDirectory $stage
    $badSource=Join-Path $OutputDirectory ($project+'-bad-source');New-Item -ItemType Directory -Force $badSource|Out-Null;foreach($part in @('Content','Config','Project.psd1')){Copy-Item -LiteralPath (Join-Path $source $part) -Destination $badSource -Recurse -Force}
    $room=Join-Path $badSource 'Content/Levels/RoomA.jetlevel';$roomText=[IO.File]::ReadAllText($room);$badText=if($project -eq 'Sandbox'){$roomText.Replace('speed = 0.75',"speed = 'invalid'")}else{$roomText.Replace('code = 17',"code = 'invalid'")};if($badText -ceq $roomText){throw '[Migration.Fixture] codec corruption did not change source.'};[IO.File]::WriteAllText($room,$badText)
    $badPlan=Join-Path $OutputDirectory ($project+'-bad-plan.json');Tool @('migrate-project','--project-root',$badSource,'--mapping',$mappingPath,'--dry-run','--out',$badPlan)|Out-Null;$badBefore=Snapshot $badSource;$badStage=Join-Path $OutputDirectory ($project+'-bad-validation');$rejected=$false;try{& (Join-Path $repo 'Scripts/Build/PrepareLevelMigration.ps1') -Project $project -ProjectRoot $badSource -Plan $badPlan -OutputDirectory $badStage|Out-Null}catch{$rejected=$true};if(!$rejected -or (Test-Path -LiteralPath (Join-Path $badStage 'validation.json')) -or (Snapshot $badSource) -cne $badBefore){throw '[Migration.Codec] rejected prospective codec inputs changed source or received a passing receipt.'}
    $journal=Join-Path $OutputDirectory ($project+'-transaction/journal.json')
    $rejected=$false;try{Tool @('migrate-project','--project-root',$source,'--mapping',$mappingPath,'--apply','--plan',$plan,'--validation',$plan,'--journal',$journal)|Out-Null}catch{$rejected=$true}
    if(!$rejected -or (Snapshot $source) -cne $before){throw '[Migration.Receipt] invalid receipt changed authored source.'}
    Tool @('migrate-project','--project-root',$source,'--mapping',$mappingPath,'--apply','--plan',$plan,'--validation',$receipt,'--journal',$journal)|Out-Null
    Tool @('validate','--project-root',$source)|Out-Null
    foreach($input in $proposal.Inputs|Where-Object {$_.Path -match '^Content/'}){if((Get-FileHash -LiteralPath (Join-Path $source $input.Path)).Hash.ToLowerInvariant() -cne $input.Hash){throw '[Migration.Preservation] source World/Common/leaf identity changed.'}}
    $cooked=Join-Path $OutputDirectory ($project+'-cooked');& (Join-Path $repo 'Scripts/Build/CookLevelStreamingContent.ps1') -Project $project -ProjectRoot $source -RepositoryRoot $repo -Platform Windows -OutputDirectory $cooked|Out-Null
    $manifest=Get-Content -LiteralPath (Join-Path $cooked 'manifest.json') -Raw|ConvertFrom-Json
    if($manifest.SchemaVersion -ne 2 -or @($manifest.Assets|Where-Object Kind -eq 4).Count -or @($manifest.LevelRoots).Count -lt 3){throw '[Migration.Closure] tagged direct roots or unloaded targets missing.'}
    $cases+=@{Project=$project;Status='Passed';Plan=$plan;PlanHash=(Get-FileHash -LiteralPath $plan).Hash;Validation=$receipt;ValidationHash=(Get-FileHash -LiteralPath $receipt).Hash;Journal=$journal;ManifestHash=(Get-FileHash -LiteralPath (Join-Path $cooked 'manifest.json')).Hash;Mappings=$proposal.Mappings}
}
@{Status='Passed';Cases=$cases;Scope='Isolated real-codec protocol/closure; not shipping APK or real GPU acceptance'}|ConvertTo-Json -Depth 10|Set-Content -LiteralPath (Join-Path $OutputDirectory 'report.json') -Encoding UTF8
Write-Host 'Two-project guarded migration/real-codec/closure fixtures passed.'
