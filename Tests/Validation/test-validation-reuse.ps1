$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'ValidationEvidence.ps1')
. (Join-Path $PSScriptRoot 'ValidationReuse.ps1')
$directory=Join-Path $root ('Saved/Validation/reuse-controls-'+[guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Force $directory|Out-Null
function Check([bool]$Condition,[string]$Message){if(-not $Condition){throw "[Reuse.Control] $Message"};Write-Host "[PASS] $Message"}
function Reject([scriptblock]$Action,[string]$Message){$rejected=$false;try{& $Action|Out-Null}catch{$rejected=$true};Check $rejected $Message}
$source=@{Revision='revision';BuildFingerprint='inputs';DirtyFingerprint='authored'}
$key=Get-JetValidationKey $source @('Windows','Debug','compiler-A')
Check ($key -ceq (Get-JetValidationKey $source @('Windows','Debug','compiler-A'))) 'stable input key'
foreach($changed in @(@('Android','Debug','compiler-A'),@('Windows','Release','compiler-A'),@('Windows','Debug','compiler-B'))){
    Check ($key -cne (Get-JetValidationKey $source $changed)) ('changed selection/toolchain invalidates '+($changed -join '/'))
}
$changedSource=$source.Clone();$changedSource.BuildFingerprint='new inputs'
Check ($key -cne (Get-JetValidationKey $changedSource @('Windows','Debug','compiler-A'))) 'changed source invalidates cached steps'
$cacheRoot=Join-Path $directory 'cache'
$input=Join-Path $directory 'input.bin';[IO.File]::WriteAllText($input,'input A')
$attempt=New-JetValidationCacheAttempt $cacheRoot 'control' $key
$log=Join-Path $attempt 'observed.log';[IO.File]::WriteAllText($log,'1/1 tests passed')
$entry=Complete-JetValidationCache $attempt $key @{Status='Passed';Cases=1} @($input)
Check ($null -ne (Find-JetValidationCache $cacheRoot 'control' $key)) 'matching execution and input hashes reuse evidence'
Check (-not(Test-JetFileRecords $null)) 'missing file inventory is invalid'
Reject {Complete-JetValidationCache $attempt $key @{} @($input)} 'completed cache receipt cannot be overwritten'
[IO.File]::WriteAllText($input,'input B')
Check ($null -eq (Find-JetValidationCache $cacheRoot 'control' $key)) 'changed input rejects cached execution'
[IO.File]::WriteAllText($input,'input A');[IO.File]::WriteAllText($log,'altered log')
Check ($null -eq (Find-JetValidationCache $cacheRoot 'control' $key)) 'changed raw log rejects cached execution'
[IO.File]::WriteAllText($log,'1/1 tests passed')
foreach($status in @('Failed','Deferred','Inconclusive','NotApplicable')){
    $receipt=Read-JetJson $entry.Path;$receipt.Status=$status
    $receipt|ConvertTo-Json -Depth 12|Set-Content -LiteralPath $entry.Path -Encoding UTF8
    Check ($null -eq (Find-JetValidationCache $cacheRoot 'control' $key)) ("$status cannot be reused as Passed")
}
$receipt.Status='Passed';$receipt.Key='wrong';$receipt|ConvertTo-Json -Depth 12|Set-Content -LiteralPath $entry.Path -Encoding UTF8
Check ($null -eq (Find-JetValidationCache $cacheRoot 'control' $key)) 'mismatched receipt key rejected'
$receipt.Key=$key;$receipt.Artifacts=@();$receipt|ConvertTo-Json -Depth 12|Set-Content -LiteralPath $entry.Path -Encoding UTF8
Check ($null -eq (Find-JetValidationCache $cacheRoot 'control' $key)) 'empty cache artifact inventory rejected'
[void]$receipt.Remove('Artifacts');$receipt|ConvertTo-Json -Depth 12|Set-Content -LiteralPath $entry.Path -Encoding UTF8
Check ($null -eq (Find-JetValidationCache $cacheRoot 'control' $key)) 'omitted cache artifact inventory rejected'
$incomplete=New-JetValidationCacheAttempt $cacheRoot 'incomplete' $key
[IO.File]::WriteAllText((Join-Path $incomplete 'partial.log'),'interrupted')
Check ($null -eq (Find-JetValidationCache $cacheRoot 'incomplete' $key)) 'interrupted attempt has no reusable receipt'
$prior=New-JetValidationCacheAttempt $cacheRoot 'latest' $key
[IO.File]::WriteAllText((Join-Path $prior 'observed.log'),'passed')
[void](Complete-JetValidationCache $prior $key @{Status='Passed'})
Check ($null -ne (Find-JetValidationCache $cacheRoot 'latest' $key)) 'completed latest attempt is reusable'
$newer=New-JetValidationCacheAttempt $cacheRoot 'latest' $key
Check ($null -eq (Find-JetValidationCache $cacheRoot 'latest' $key)) 'new interrupted attempt blocks an older success'
[IO.File]::WriteAllText((Join-Path $newer 'failed.log'),'failed')
Reject {Complete-JetValidationCache $newer $key @{Status='Failed'}} 'failed result cannot publish a Passed receipt'
Check ($null -eq (Find-JetValidationCache $cacheRoot 'latest' $key)) 'new failed result cannot fall back to an older success'
Reject {Assert-JetValidationOutput $root (Join-Path $root 'Tests/cache')} 'authored source cannot be an output root'
Reject {Assert-JetValidationOutput $root (Join-Path $root '../outside')} 'escaping output root rejected'

$inventory=Import-PowerShellDataFile (Join-Path $PSScriptRoot 'JetEngineValidation.psd1')
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Windows -CompositionProfile LevelStreaming
$all=@(Select-JetValidationSuites $inventory $graph @() @())
Check ($all.Count -eq $inventory.Suites.Count) 'default suite selection preserves the complete inventory'
$one=@(Select-JetValidationSuites $inventory $graph @('WorldTests') @())
Check ($one.Count -eq 1 -and $one[0].Id -eq 'WorldTests') 'explicit suite selection is exact'
$dependent=@(Select-JetValidationSuites $inventory $graph @() @('EngineRuntime'))
Check ('RuntimeTests' -in $dependent.Id -and 'SandboxLevelEntry' -in $dependent.Id -and 'ContentValidationLevelEntry' -in $dependent.Id) 'module selection includes both dependent consumers'
Reject {Select-JetValidationSuites $inventory $graph @('Absent') @()} 'unknown suite cannot disappear silently'
Reject {Select-JetValidationSuites $inventory $graph @('WorldTests','WorldTests') @()} 'duplicate suite selection rejected'
Reject {Select-JetValidationSuites $inventory $graph @('WorldTests') @('World')} 'ambiguous suite/module selection rejected'
Reject {Select-JetValidationSuites $inventory $graph @() @('Absent')} 'unknown module rejected'

$run=Join-Path $directory 'report';New-Item -ItemType Directory -Force $run|Out-Null
$artifact=Join-Path $directory 'test.exe';[IO.File]::WriteAllText($artifact,'original executable bytes')
$tool=Join-Path $directory 'compiler.exe';[IO.File]::WriteAllText($tool,'original compiler bytes')
$toolRecord=@(Get-JetFileRecords @($tool))
$buildPath=Join-Path $run 'build-receipt.json'
@{ToolchainArtifacts=$toolRecord}|ConvertTo-Json -Depth 6|Set-Content -LiteralPath $buildPath -Encoding UTF8
$reportPath=Join-Path $run 'report.json'
$report=@{SchemaVersion=1;Status='Passed';Coverage='Full';Revision=$source.Revision;BuildFingerprint=$source.BuildFingerprint
    Platform='Windows';Configuration='Debug';Project='Sandbox';CompositionProfile='Legacy';Scope='Native';ValidationToolchainKey='tool-key'
    Suites=@(@{Id='One';Artifact=$artifact;ArtifactHash=(Get-FileHash $artifact).Hash})}
$report|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $reportPath -Encoding UTF8
Save-JetValidationSnapshot $reportPath (Join-Path $directory 'artifacts')
function Valid-Snapshot {Test-JetValidationSnapshot $reportPath $source Windows Debug Sandbox Legacy Native 'tool-key'}
Check (Valid-Snapshot) 'complete same-source snapshot resumes'
[IO.File]::WriteAllText($artifact,'later relink')
Check (Valid-Snapshot) 'archived observed bytes survive a later shared-output relink'
[IO.File]::WriteAllText($tool,'changed compiler')
Check (-not (Valid-Snapshot)) 'toolchain changes invalidate matrix resumption'
[IO.File]::WriteAllText($tool,'original compiler bytes')
$snapshotPath=Join-Path $run 'snapshot.json';$snapshot=Read-JetJson $snapshotPath
[IO.File]::WriteAllText($snapshot.Artifacts[0].ArchivedPath,'corrupted archive')
Check (-not (Valid-Snapshot)) 'corrupted archived bytes reject matrix resumption'

$focus=$report.Clone();$focus.Coverage='Focused'
$focus|ConvertTo-Json -Depth 8|Set-Content -LiteralPath $reportPath -Encoding UTF8
Check (-not (Valid-Snapshot)) 'changed/focused report cannot resume a full gate'
foreach($configuration in @('Debug','All')){
    $selectionOutput=Join-Path $directory ('selection-'+$configuration)
    & powershell.exe -NoProfile -InputFormat None -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'run-validation.ps1') -Platform Windows -Configuration $configuration -Scope Fixtures -CompositionProfile LevelStreaming -CheckIds EvidenceProtocol -OutputDirectory $selectionOutput *> (Join-Path $directory ('selection-'+$configuration+'.log'))
    Check ($LASTEXITCODE -eq 0) ("fixture CLI executes Configuration $configuration")
    $summary=Read-JetJson (Join-Path $selectionOutput 'summary.json')
    Check ($summary.Reports.Count -eq 1 -and $summary.Reports[0].Configuration -eq 'Debug' -and
        $summary.Reports[0].ConfigurationIndependent -and $summary.Reports[0].Coverage -eq 'Focused' -and
        (Test-Path -LiteralPath (Join-Path $selectionOutput 'Windows-Debug/report.json'))) ("Configuration $configuration yields one correctly bound fixture report")
}
Write-Host "Validation reuse controls passed: $directory"
