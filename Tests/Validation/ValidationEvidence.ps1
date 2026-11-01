function ConvertTo-JetHashtable($Value) {
    if($null -eq $Value){return $null}
    if($Value -is [System.Management.Automation.PSCustomObject]) {
        $result=@{};foreach($property in $Value.PSObject.Properties){$result[$property.Name]=ConvertTo-JetHashtable $property.Value};return $result
    }
    if($Value -is [array]) { return ,@($Value|ForEach-Object {ConvertTo-JetHashtable $_}) }
    return $Value
}
function Read-JetJson([string]$Path) {
    ConvertTo-JetHashtable (ConvertFrom-Json ([IO.File]::ReadAllText($Path)))
}

function Get-JetDirtyPaths([string]$Root){
    # Culture sorting differs between Windows PowerShell/.NET Framework and
    # pwsh/.NET. Build and device child processes must hash the same byte order.
    $paths=[Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
    foreach($path in @(& git -C $Root ls-files --modified --deleted --others --exclude-standard)){[void]$paths.Add([string]$path)}
    if($LASTEXITCODE -ne 0){throw '[Evidence.Source] git dirty paths unavailable.'}
    foreach($path in $paths){$path}
}
function Get-JetSourceIdentity([string]$Root) {
    $revision=(& git -C $Root rev-parse HEAD | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) { throw '[Evidence.Source] git revision unavailable.' }
    $paths=@(Get-JetDirtyPaths $Root)
    $records=@($paths | ForEach-Object {
        $path=Join-Path $Root $_
        $hash=if(Test-Path -LiteralPath $path -PathType Leaf) { (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash }
        elseif(Test-Path -LiteralPath $path -PathType Container){
            # A changed submodule is a directory; bind its actual revision and
            # dirty file bytes rather than collapsing every state to "Deleted".
            $subRevision=(& git -C $path rev-parse HEAD|Out-String).Trim()
            if($LASTEXITCODE -ne 0){throw '[Evidence.Source] changed source directory is not a readable submodule.'}
            $subFiles=@(Get-JetDirtyPaths $path)
            $subRecords=@($subFiles|ForEach-Object {
                $nested=Join-Path $path $_
                $nestedHash=if(Test-Path -LiteralPath $nested -PathType Leaf){(Get-FileHash -LiteralPath $nested -Algorithm SHA256).Hash}else{'Deleted'}
                "$_=$nestedHash"
            })
            $subRevision+':'+($subRecords -join '|')
        }else{'Deleted'}
        "$_=$hash"
    })
    $sha=[Security.Cryptography.SHA256]::Create()
    try { $fingerprint=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($records -join "`n"))))).Replace('-','') }
    finally { $sha.Dispose() }
    @{ Revision=$revision; DirtyFingerprint=$fingerprint }
}

function Assert-JetBuildReceipt([string]$Root,[string]$Platform,[string]$Configuration,$Graph) {
    $path=Join-Path $Root "Saved/Validation/build-receipts/$Platform-$Configuration.json"
    if(-not (Test-Path -LiteralPath $path)){throw '[Evidence.Build] missing receipt; build with run-validation first.'}
    $receipt=Read-JetJson $path
    $source=Get-JetSourceIdentity $Root
    foreach($key in @('Revision','DirtyFingerprint')) {
        if($receipt[$key] -cne $source[$key]){throw "[Evidence.Build] stale $key; rebuild through run-validation."}
    }
    if($receipt.CatalogHash -cne $Graph.GraphProvenance.CatalogHash -or $receipt.Configuration -ne $Configuration -or $receipt.Platform -ne $Platform){throw '[Evidence.Build] stale catalog/platform/configuration.'}
    foreach($artifact in $receipt.Artifacts) {
        if(-not (Test-Path -LiteralPath $artifact.Path) -or (Get-FileHash -LiteralPath $artifact.Path -Algorithm SHA256).Hash -cne $artifact.Hash){throw '[Evidence.Build] stale artifact.'}
    }
    if('AssetFormatTests' -in $Graph.NativeSuites -and @($receipt.InputArtifacts|Where-Object {$_}).Count -eq 0){throw '[Evidence.Build] missing cooked fixture artifacts.'}
    foreach($inputArtifact in $receipt.InputArtifacts){
        if(-not(Test-Path -LiteralPath $inputArtifact.Path) -or
            (Get-FileHash -LiteralPath $inputArtifact.Path -Algorithm SHA256).Hash -cne $inputArtifact.Hash){throw '[Evidence.Build] stale cooked fixture artifact.'}
    }
    if(@(Compare-Object @($receipt.Artifacts.Target|Sort-Object) @($Graph.NativeSuites|Sort-Object)).Count){throw '[Evidence.Build] incomplete native artifact inventory.'}
    return $receipt
}

function Assert-JetMilestoneEvidence([string]$Path,[string]$Root,[string[]]$RequiredLegs){
    if(!$Path -or !(Test-Path -LiteralPath $Path -PathType Leaf)){throw '[Evidence.Milestone] explicit reviewed milestone evidence is required.'}
    $bundle=Read-JetJson $Path;$source=Get-JetSourceIdentity $Root
    if($bundle.SchemaVersion -ne 1 -or $bundle.Status -ne 'Passed'){throw '[Evidence.Milestone] incomplete bundle.'}
    foreach($field in @('Revision','DirtyFingerprint')){if($bundle.Source[$field] -cne $source[$field]){throw '[Evidence.Milestone] stale source binding.'}}
    $profile=(Get-FileHash (Join-Path $Root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash
    if($bundle.ProfileHash -cne $profile){throw '[Evidence.Milestone] wrong resource profile.'}
    # Supporting raw artifacts may themselves describe a historical failure.
    # They never replace required Passed leg reports, but their bytes must stay
    # immutable just like the reviewed reports referencing them.
    foreach($record in @($bundle.Artifacts|Where-Object {$_})){
        if(!$record.Path -or !$record.Hash -or !(Test-Path -LiteralPath $record.Path -PathType Leaf) -or (Get-FileHash -LiteralPath $record.Path).Hash -cne $record.Hash){throw '[Evidence.Milestone] supporting artifact is missing or changed.'}
    }
    if(@(Compare-Object @($RequiredLegs|Sort-Object) @($bundle.Legs.Id|Sort-Object)).Count){throw '[Evidence.Milestone] missing, duplicated or unknown milestone legs.'}
    foreach($leg in $bundle.Legs){
        if($leg.Status -ne 'Passed' -or !@($leg.Evidence|Where-Object {$_}).Count){throw '[Evidence.Milestone] unobserved or non-passing story/device leg.'}
        foreach($record in $leg.Evidence){
            if(!$record.Path -or !$record.Hash -or !(Test-Path -LiteralPath $record.Path -PathType Leaf) -or (Get-FileHash -LiteralPath $record.Path).Hash -cne $record.Hash){throw '[Evidence.Milestone] missing or changed evidence artifact.'}
            if($record.Path.EndsWith('.json',[StringComparison]::OrdinalIgnoreCase)){
                $report=Read-JetJson $record.Path
                if($report.Status -ne 'Passed'){throw '[Evidence.Milestone] referenced report has not passed.'}
                $binding=if($report.Source){$report.Source}else{$report}
                foreach($field in @('Revision','DirtyFingerprint')){if($binding[$field] -and $binding[$field] -cne $source[$field]){throw '[Evidence.Milestone] referenced report belongs to different source.'}}
                if($report.VisualStatus -and $report.VisualStatus -ne 'Passed'){throw '[Evidence.Milestone] visual observation is incomplete.'}
            }
        }
    }
    return $bundle.Legs
}
function Assert-JetEvidence {
    param([hashtable]$Report,[hashtable]$Expected,[hashtable]$NotApplicableRules=@{})
    if ($Report.SchemaVersion -ne 1) { throw '[Evidence.Schema] expected schema 1.' }
    foreach($field in @('Revision','DirtyFingerprint','CatalogHash','Platform','Configuration')) {
        if (-not $Expected[$field] -or $Report[$field] -cne $Expected[$field]) {
            throw "[Evidence.Binding] wrong or missing $field."
        }
    }
    $expectedSuites=@($Expected.Suites)
    $observed=@($Report.Suites)
    if (-not $expectedSuites.Count -or $observed.Count -ne $expectedSuites.Count -or
        @(Compare-Object @($observed.Id | Sort-Object) @($expectedSuites | Sort-Object)).Count -or
        @($observed.Id | Select-Object -Unique).Count -ne $observed.Count) {
        throw '[Evidence.Inventory] omitted, duplicate or unexpected required suite.'
    }
    foreach($suite in $observed) {
        if($suite.Status -eq 'NotApplicable') {
            if(-not $NotApplicableRules.ContainsKey($suite.Id) -or
                $suite.Reason -cne $NotApplicableRules[$suite.Id]) {
                throw '[Evidence.Applicability] undeclared NotApplicable.'
            }
            continue
        }
        if($suite.Status -ne 'Passed' -or $suite.ExitCode -ne 0) {
            throw "[Evidence.Status] required suite $($suite.Id) is $($suite.Status)."
        }
        if(-not $suite.Artifact -or -not $suite.ArtifactHash -or
            -not (Test-Path -LiteralPath $suite.Artifact -PathType Leaf) -or
            (Get-FileHash -LiteralPath $suite.Artifact -Algorithm SHA256).Hash -cne $suite.ArtifactHash) {
            throw '[Evidence.Artifact] missing or wrong artifact hash.'
        }
        if($suite.Kind -eq 'Tests' -and ($suite.CaseCount -le 0 -or $suite.PassedCount -ne $suite.CaseCount)) {
            throw '[Evidence.Cases] empty or incomplete execution.'
        }
    }
}
