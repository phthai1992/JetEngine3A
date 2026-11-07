$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'ValidationEvidence.ps1')
$artifact=$PSCommandPath
$hash=(Get-FileHash -LiteralPath $artifact -Algorithm SHA256).Hash
$binding=@{Revision='fixture-revision';DirtyFingerprint='dirty';CatalogHash='catalog';Platform='Windows';Configuration='Debug';Suites=@('One')}
function New-Report {
    @{SchemaVersion=1;Revision='fixture-revision';DirtyFingerprint='dirty';CatalogHash='catalog';Platform='Windows';Configuration='Debug';Suites=@(
        @{Id='One';Status='Passed';ExitCode=0;Artifact=$artifact;ArtifactHash=$hash;Kind='Tests';CaseCount=1;PassedCount=1}
    )}
}
Assert-JetEvidence (New-Report) $binding
foreach($mutation in @('MissingSuite','WrongRevision','WrongArtifact','Deferred','Inconclusive','UndeclaredNA')) {
    $report=New-Report
    switch($mutation) {
        MissingSuite {$report.Suites=@()}
        WrongRevision {$report.Revision='stale'}
        WrongArtifact {$report.Suites[0].ArtifactHash='wrong'}
        Deferred {$report.Suites[0].Status='Deferred'}
        Inconclusive {$report.Suites[0].Status='Inconclusive'}
        UndeclaredNA {$report.Suites[0].Status='NotApplicable';$report.Suites[0].Reason='convenient'}
    }
    $rejected=$false
    try { Assert-JetEvidence $report $binding } catch {
        $rejected=$_.Exception.Message -match '^\[Evidence\.'
    }
    if(-not $rejected) { throw "Evidence negative control passed: $mutation" }
    Write-Host "[PASS] evidence: $mutation"
}
$report=New-Report
$report.Suites[0].Status='NotApplicable';$report.Suites[0].Reason='declared platform rule'
Assert-JetEvidence $report $binding @{One='declared platform rule'}
Write-Host '[PASS] evidence: declared NotApplicable'
$composition=@{Profile='PlayObjects';Project='Sandbox';Descriptor='descriptor';DescriptorHash='d';Header='header';HeaderHash='h';Factory='Project::Create';Generated='generated';GeneratedHash='g'}
Assert-JetCompositionIdentity $composition $composition
foreach($key in @('Profile','Project','Descriptor','DescriptorHash','Header','HeaderHash','Factory','Generated','GeneratedHash')){
    $actual=$composition.Clone();$actual[$key]='wrong';$rejected=$false
    try{Assert-JetCompositionIdentity $actual $composition}catch{$rejected=$_.Exception.Message -match '^\[Evidence\.Composition\]'}
    if(!$rejected){throw "Composition negative control passed: $key"};Write-Host "[PASS] composition evidence: $key"
}
$legacy=@{CompositionProfile='Legacy';SelectedProjectName='Sandbox'};$managed=@{CompositionProfile='PlayObjects';SelectedProjectName='Sandbox'}
if((Get-JetBuildReceiptPath $PSScriptRoot Windows Debug $legacy) -eq (Get-JetBuildReceiptPath $PSScriptRoot Windows Debug $managed)){throw 'Profile receipt roots collide.'}
$otherLegacy=@{CompositionProfile='Legacy';SelectedProjectName='ContentValidation'}
if((Get-JetBuildReceiptPath $PSScriptRoot Windows Debug $legacy) -eq (Get-JetBuildReceiptPath $PSScriptRoot Windows Debug $otherLegacy)){throw 'Legacy project receipt roots collide.'}
if($env:OS -eq 'Windows_NT'){
    $root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
    $source=Get-JetSourceIdentity $root
    $code='$ProgressPreference=''SilentlyContinue'';'+". '"+(Join-Path $PSScriptRoot 'ValidationEvidence.ps1').Replace("'","''")+"';(Get-JetSourceIdentity '"+$root.Replace("'","''")+"').DirtyFingerprint"
    $encoded=[Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($code))
    foreach($name in @('powershell.exe','pwsh.exe')){
        $shell=Get-Command $name -ErrorAction SilentlyContinue;if(!$shell){continue}
        $fingerprint=(& $shell.Source -NoProfile -ExecutionPolicy Bypass -EncodedCommand $encoded|Out-String).Trim()
        if($LASTEXITCODE -ne 0 -or $fingerprint -cne $source.DirtyFingerprint){throw '[Evidence.Source] fingerprint differs across available PowerShell runtimes.'}
    }
    Write-Host '[PASS] evidence: source fingerprints agree across available PowerShell runtimes'
}
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory=Join-Path $root ('Saved/Validation/milestone-fixture-'+[guid]::NewGuid().ToString('N'));New-Item -ItemType Directory -Force $directory|Out-Null
$proof=Join-Path $directory 'observed.json';$bundlePath=Join-Path $directory 'bundle.json'
$source=Get-JetSourceIdentity $root
function Write-Proof([string]$Visual='Passed'){@{Status='Passed';Source=$source;VisualStatus=$Visual}|ConvertTo-Json -Depth 5|Set-Content $proof}
function New-Bundle {@{SchemaVersion=1;Status='Passed';Source=$source;ProfileHash=(Get-FileHash (Join-Path $root 'Docs/Validation/resource-budgets.md')).Hash;Legs=@(@{Id='Observed';Status='Passed';Evidence=@(@{Path=$proof;Hash=(Get-FileHash $proof).Hash})})}}
Write-Proof;(New-Bundle)|ConvertTo-Json -Depth 8|Set-Content $bundlePath
[void](Assert-JetMilestoneEvidence $bundlePath $root @('Observed'))
$buildBundle=New-Bundle;$buildBundle.SourceScope='BuildInputs';$buildBundle.Source=$source.Clone();$buildBundle.Source.DirtyFingerprint='documentation changed after execution'
$buildBundle|ConvertTo-Json -Depth 8|Set-Content $bundlePath
[void](Assert-JetMilestoneEvidence $bundlePath $root @('Observed'))
$buildBundle.Source.BuildFingerprint='stale native inputs';$buildBundle|ConvertTo-Json -Depth 8|Set-Content $bundlePath;$rejected=$false
try{[void](Assert-JetMilestoneEvidence $bundlePath $root @('Observed'))}catch{$rejected=$_.Exception.Message -match '^\[Evidence\.Milestone\]'}
if(!$rejected){throw 'Build-input milestone accepted stale native inputs.'}
Write-Host '[PASS] milestone: explicit build-input scope permits prose reconciliation and rejects stale native inputs'
foreach($mutation in @('MissingLeg','DeferredLeg','ChangedArtifact','StaleSource','PendingVisual','ChangedSupportingArtifact','FocusedCoverage')){
    Write-Proof;$bundle=New-Bundle
    switch($mutation){MissingLeg {$bundle.Legs=@()};DeferredLeg {$bundle.Legs[0].Status='Deferred'};ChangedArtifact {$bundle.Legs[0].Evidence[0].Hash='stale'};StaleSource {$bundle.Source=@{Revision=$source.Revision;DirtyFingerprint='stale'}};PendingVisual {Write-Proof 'Pending';$bundle.Legs[0].Evidence[0].Hash=(Get-FileHash $proof).Hash}}
    if($mutation -eq 'ChangedSupportingArtifact'){$bundle.Artifacts=@(@{Path=$artifact;Hash='stale'})}
    if($mutation -eq 'FocusedCoverage'){
        $proofBody=Read-JetJson $proof;$proofBody.Coverage='Focused';$proofBody|ConvertTo-Json -Depth 8|Set-Content $proof
        $bundle.Legs[0].Evidence[0].Hash=(Get-FileHash $proof).Hash
    }
    $bundle|ConvertTo-Json -Depth 8|Set-Content $bundlePath;$rejected=$false
    try{[void](Assert-JetMilestoneEvidence $bundlePath $root @('Observed'))}catch{$rejected=$_.Exception.Message -match '^\[Evidence\.Milestone\]'}
    if(!$rejected){throw "Milestone negative control passed: $mutation"};Write-Host "[PASS] milestone: $mutation"
}
