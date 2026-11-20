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
    if(!(Test-Path -LiteralPath (Join-Path $Root 'Docs/Validation/resource-budgets.md') -PathType Leaf)){
        throw '[Evidence.Profile] maintained resource profile is missing.'
    }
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
    try {
        $fingerprint=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($records -join "`n"))))).Replace('-','')
        # Keep the complete authored snapshot for audit. Build identity also
        # binds every dirty native/source/content/build/test input and the
        # resource profile, while workflow/architecture prose may be reconciled
        # after a run without pretending its binaries were rebuilt.
        $buildRecords=@($records|Where-Object {
            ($_ -match '^(?:Engine|Framework|Projects|Scripts|Tests)/' -and $_ -notmatch '(?i)\.md=') -or
            $_ -match '^Docs/Validation/resource-budgets\.md=' -or $_ -match '^\.(?:gitmodules|gitattributes)='
        })
        $buildFingerprint=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(('NativeBuildInputsV1'+"`n"+($buildRecords -join "`n")))))).Replace('-','')
    }
    finally { $sha.Dispose() }
    @{ Revision=$revision; DirtyFingerprint=$fingerprint;BuildFingerprint=$buildFingerprint }
}

function Get-JetBuildReceiptPath([string]$Root,[string]$Platform,[string]$Configuration,$Graph) {
    $suffix="/$($Graph.CompositionProfile)/$($Graph.SelectedProjectName)"
    Join-Path $Root "Saved/Validation/build-receipts$suffix/$Platform-$Configuration.json"
}

function Get-JetCompositionIdentity([string]$Root,[string]$Platform,$Graph) {
    $project=$Graph.SelectedProjectName
    $descriptorPath=Join-Path $Root "Projects/$project/Project.psd1"
    $descriptor=Import-PowerShellDataFile -LiteralPath $descriptorPath
    $managed=$Graph.CompositionProfile -eq 'PlayObjects'
    $streaming=$Graph.CompositionProfile -eq 'LevelStreaming'
    $header=if($streaming){$descriptor.LevelStreamingApplicationHeader}elseif($managed){$descriptor.ApplicationHeader}else{$descriptor.Header}
    $factory=if($streaming){$descriptor.LevelStreamingApplicationFactory}elseif($managed){$descriptor.ApplicationFactory}else{$descriptor.Factory}
    $headerPath=Join-Path $Root "$($descriptor.PublicRoot)/$header"
    $generatedRoot=if($Platform -eq 'Windows'){$Graph.Paths.WindowsCompositionRoot}else{"$($Graph.Paths.AndroidIntermediateRoot)/ProjectSelection"}
    $generated=Join-Path $Root "$generatedRoot/$project/JetEngineProjectSelection.h"
    if(!(Test-Path -LiteralPath $headerPath) -or !(Test-Path -LiteralPath $generated)){throw '[Evidence.Composition] missing selected header or generated composition.'}
    @{Profile=$Graph.CompositionProfile;Project=$project;Descriptor=$descriptorPath;DescriptorHash=(Get-FileHash -LiteralPath $descriptorPath).Hash
        Header=$headerPath;HeaderHash=(Get-FileHash -LiteralPath $headerPath).Hash;Factory=$factory
        Generated=$generated;GeneratedHash=(Get-FileHash -LiteralPath $generated).Hash}
}

function Assert-JetCompositionIdentity($Actual,$Expected) {
    foreach($key in @('Profile','Project','Descriptor','DescriptorHash','Header','HeaderHash','Factory','Generated','GeneratedHash')){
        if(!$Actual -or $Actual[$key] -cne $Expected[$key]){throw "[Evidence.Composition] stale or mismatched $key."}
    }
}

function Get-JetProductionArtifact([string]$Root,[string]$Platform,[string]$Configuration,$Graph) {
    $relative=if($Platform -eq 'Android'){$Graph.Outputs.Apks[$Configuration]}else{
        $descriptor=Import-PowerShellDataFile (Join-Path $Root "Projects/$($Graph.SelectedProjectName)/Project.psd1")
        "$($Graph.Paths.WindowsBinaryRoot)/$Configuration/$($descriptor.Target).exe"
    }
    $path=Join-Path $Root $relative
    @{Path=$path;Hash=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash}
}

function Assert-JetBuildReceipt([string]$Root,[string]$Platform,[string]$Configuration,$Graph) {
    $path=Get-JetBuildReceiptPath $Root $Platform $Configuration $Graph
    if(-not (Test-Path -LiteralPath $path)){throw '[Evidence.Build] missing receipt; build with run-validation first.'}
    $receipt=Read-JetJson $path
    Assert-JetCompositionIdentity $receipt.Composition (Get-JetCompositionIdentity $Root $Platform $Graph)
    $production=Get-JetProductionArtifact $Root $Platform $Configuration $Graph
    if(!$receipt.ProductionArtifact -or $receipt.ProductionArtifact.Path -cne $production.Path -or $receipt.ProductionArtifact.Hash -cne $production.Hash){throw '[Evidence.Build] stale production artifact.'}
    if(!@($receipt.ToolchainArtifacts).Count){throw '[Evidence.Build] missing toolchain artifacts.'}
    foreach($tool in $receipt.ToolchainArtifacts){
        if(!(Test-Path -LiteralPath $tool.Path) -or (Get-FileHash -LiteralPath $tool.Path).Hash -cne $tool.Hash){throw '[Evidence.Build] changed toolchain artifact.'}
    }
    $source=Get-JetSourceIdentity $Root
    foreach($key in @('Revision','BuildFingerprint')) {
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
    foreach($compilerInput in @($receipt.CompilerInputs|Where-Object {$_})){
        if(!$compilerInput.Path -or !$compilerInput.Hash -or -not(Test-Path -LiteralPath $compilerInput.Path -PathType Leaf) -or
            (Get-FileHash -LiteralPath $compilerInput.Path).Hash -cne $compilerInput.Hash){throw '[Evidence.Build] stale compiler-resolved input.'}
    }
    if($receipt.Preparation){
        if(-not(Test-Path -LiteralPath $receipt.Preparation.Path -PathType Leaf) -or
           (Get-FileHash -LiteralPath $receipt.Preparation.Path).Hash -cne $receipt.Preparation.Hash){throw '[Evidence.Build] missing or changed fixture preparation receipt.'}
        $preparation=Read-JetJson $receipt.Preparation.Path
        if($preparation.Status -ne 'Passed' -or -not @($preparation.Artifacts|Where-Object {$_}).Count){throw '[Evidence.Build] incomplete fixture preparation.'}
        foreach($prepared in $preparation.Artifacts){
            if(-not(Test-Path -LiteralPath $prepared.Path -PathType Leaf) -or
               (Get-FileHash -LiteralPath $prepared.Path).Hash -cne $prepared.Hash){throw '[Evidence.Build] stale fixture preparation input/output.'}
        }
    }
    if(@(Compare-Object @($receipt.Artifacts.Target|Sort-Object) @($Graph.NativeSuites|Sort-Object)).Count){throw '[Evidence.Build] incomplete native artifact inventory.'}
    return $receipt
}

function Assert-JetMilestoneEvidence([string]$Path,[string]$Root,[string[]]$RequiredLegs){
    if(!$Path -or !(Test-Path -LiteralPath $Path -PathType Leaf)){throw '[Evidence.Milestone] explicit reviewed milestone evidence is required.'}
    $bundle=Read-JetJson $Path;$source=Get-JetSourceIdentity $Root
    if($bundle.SchemaVersion -ne 1 -or $bundle.Status -ne 'Passed'){throw '[Evidence.Milestone] incomplete bundle.'}
    if($bundle.SourceScope -and $bundle.SourceScope -notin @('Authored','BuildInputs')){throw '[Evidence.Milestone] unknown source scope.'}
    $sourceFields=if($bundle.SourceScope -eq 'BuildInputs'){@('Revision','BuildFingerprint')}else{@('Revision','DirtyFingerprint')}
    foreach($field in $sourceFields){if(!$bundle.Source[$field] -or $bundle.Source[$field] -cne $source[$field]){throw '[Evidence.Milestone] stale source binding.'}}
    $profile=(Get-FileHash (Join-Path $Root 'Docs/Validation/resource-budgets.md')).Hash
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
                if($report.Coverage -eq 'Focused'){throw '[Evidence.Milestone] focused validation cannot satisfy a full milestone leg.'}
                $binding=if($report.Source){$report.Source}else{$report}
                foreach($field in $sourceFields){if(($bundle.SourceScope -eq 'BuildInputs' -and !$binding[$field]) -or ($binding[$field] -and $binding[$field] -cne $source[$field])){throw '[Evidence.Milestone] referenced report belongs to different source.'}}
                if($report.VisualStatus -and $report.VisualStatus -ne 'Passed'){throw '[Evidence.Milestone] visual observation is incomplete.'}
            }
        }
    }
    return $bundle.Legs
}
function Assert-JetEvidence {
    param([hashtable]$Report,[hashtable]$Expected,[hashtable]$NotApplicableRules=@{})
    if ($Report.SchemaVersion -ne 1) { throw '[Evidence.Schema] expected schema 1.' }
    if($Expected.Coverage -and $Report.Coverage -cne $Expected.Coverage){throw '[Evidence.Coverage] selected coverage does not match the requested gate.'}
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

function Format-JetProcessArg([string]$Arg) {
    if ($null -eq $Arg -or $Arg.Length -eq 0) { return '""' }
    if ($Arg -notmatch '[\s"]') { return $Arg }
    $escaped = [regex]::Replace($Arg, '(\\*)"', '$1$1\"')
    $escaped = [regex]::Replace($escaped, '(\\+)$', '$1$1')
    return '"' + $escaped + '"'
}

function Read-JetSharedText([string]$Path) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { return '' }
    $stream = [IO.File]::Open($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
    try {
        $reader = New-Object IO.StreamReader($stream, [Text.Encoding]::UTF8, $true)
        try { return $reader.ReadToEnd() } finally { $reader.Dispose() }
    } finally {
        $stream.Dispose()
    }
}

# Runs a child process with direct file redirection (no anonymous stdout/stderr
# pipe) and MSBUILDDISABLENODEREUSE=1 so background MSVC daemons (mspdbsrv.exe)
# or MSBuild worker nodes cannot keep a pipe open and stall PowerShell's
# Out-String after the child exits.
function Invoke-JetProcessLogged(
    [string]$Executable,
    [string[]]$Arguments,
    [string]$Log,
    [string]$WorkingDirectory,
    [hashtable]$Environment = @{}
) {
    $resolvedExe = $Executable
    if (!(Test-Path -LiteralPath $resolvedExe -PathType Leaf)) {
        $cmd = Get-Command $Executable -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($cmd) { $resolvedExe = $cmd.Source }
    }
    $logDir = Split-Path -Parent $Log
    if ($logDir) { New-Item -ItemType Directory -Force $logDir | Out-Null }
    $token = [guid]::NewGuid().ToString('N').Substring(0, 8)
    $stdoutPath = "$Log.$token.stdout"
    $stderrPath = "$Log.$token.stderr"
    $effectiveEnv = @{}
    foreach ($k in $Environment.Keys) { $effectiveEnv[$k] = $Environment[$k] }
    if (-not $effectiveEnv.ContainsKey('MSBUILDDISABLENODEREUSE')) {
        $effectiveEnv['MSBUILDDISABLENODEREUSE'] = '1'
    }
    $oldEnv = @{}
    foreach ($k in $effectiveEnv.Keys) {
        $oldEnv[$k] = [Environment]::GetEnvironmentVariable($k, 'Process')
        [Environment]::SetEnvironmentVariable($k, $effectiveEnv[$k], 'Process')
    }
    $exitCode = -1
    try {
        $startParams = @{
            FilePath               = $resolvedExe
            WorkingDirectory       = $WorkingDirectory
            RedirectStandardOutput = $stdoutPath
            RedirectStandardError  = $stderrPath
            NoNewWindow            = $true
            PassThru               = $true
        }
        $rawArgs = @($Arguments | Where-Object { $null -ne $_ } | ForEach-Object { [string]$_ })
        $exeLeaf = [IO.Path]::GetFileName($resolvedExe).ToLowerInvariant()
        if ($exeLeaf -in @('powershell.exe', 'powershell', 'pwsh.exe', 'pwsh')) {
            $hasInputFormat = $false
            foreach ($a in $rawArgs) {
                if ($a -ieq '-InputFormat') { $hasInputFormat = $true; break }
            }
            if (-not $hasInputFormat) {
                $rawArgs = @('-InputFormat', 'None') + $rawArgs
            }
        }
        $argList = @($rawArgs | ForEach-Object { Format-JetProcessArg $_ })
        if ($argList.Count -gt 0) {
            $startParams['ArgumentList'] = ($argList -join ' ')
        }
        $proc = Start-Process @startParams
        $null = $proc.Handle
        $proc.WaitForExit()
        $exitCode = [int]$proc.ExitCode
    } finally {
        foreach ($k in $oldEnv.Keys) {
            [Environment]::SetEnvironmentVariable($k, $oldEnv[$k], 'Process')
        }
    }
    $stdoutText = Read-JetSharedText $stdoutPath
    $stderrText = Read-JetSharedText $stderrPath
    $combined = if ($stdoutText -and $stderrText) {
        $stdoutText.TrimEnd("`r", "`n") + "`r`n" + $stderrText
    } elseif ($stderrText) {
        $stderrText
    } else {
        $stdoutText
    }
    [IO.File]::WriteAllText($Log, $combined)
    Remove-Item -LiteralPath $stdoutPath -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stderrPath -Force -ErrorAction SilentlyContinue
    return @{ Output = $combined; ExitCode = $exitCode }
}
