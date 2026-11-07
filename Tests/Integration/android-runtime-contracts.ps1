[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$DeviceSerial,
    [ValidateSet('Debug','Release')][string]$Configuration='Debug',
    [ValidateSet('NativeArm64','MuMu')][string]$DeviceKind='NativeArm64',
    [string[]]$SuiteIds,
    [string]$SuiteSelection,
    [string]$OutputDirectory,
    [string]$RepositoryRoot,
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy',
    [ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox'
)
$ErrorActionPreference='Stop'
if($SuiteSelection){
    if($SuiteIds){throw '[Contracts.Inventory] select SuiteIds or SuiteSelection, not both.'}
    $SuiteIds=@($SuiteSelection -split ',')
}
if(-not $RepositoryRoot) { $RepositoryRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..')) }
. (Join-Path $RepositoryRoot 'Tests/Validation/ValidationEvidence.ps1')
$graph=& (Join-Path $RepositoryRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform Android -CompositionProfile $CompositionProfile -Project $Project
$inventory=Import-PowerShellDataFile (Join-Path $RepositoryRoot 'Tests/Validation/JetEngineValidation.psd1')
$receipt=Assert-JetBuildReceipt $RepositoryRoot Android $Configuration $graph
$selected=@($inventory.Suites | Where-Object { $_.Android -and (-not $SuiteIds -or $_.Id -in $SuiteIds) })
if(-not $selected.Count -or ($SuiteIds -and @($SuiteIds | Where-Object { $_ -notin $selected.Id }).Count)) {
    throw '[Contracts.Inventory] empty or unknown suite selection.'
}
$sdkRoot=if($env:ANDROID_SDK_ROOT){$env:ANDROID_SDK_ROOT}else{$env:ANDROID_HOME}
$adb=Join-Path $sdkRoot 'platform-tools/adb.exe'
$runtime=Join-Path $sdkRoot "ndk/$($graph.Target.NdkRevision)/sources/cxx-stl/llvm-libc++/libs/arm64-v8a/libc++_shared.so"
if(-not $OutputDirectory){$OutputDirectory=Join-Path $RepositoryRoot ('Saved/Validation/android-contracts-'+[guid]::NewGuid().ToString('N'))}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
function Invoke-Adb([string[]]$Arguments) {
    $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try {$output=(& $adb @Arguments 2>&1 | Out-String).Trim();$code=$LASTEXITCODE}
    finally {$ErrorActionPreference=$previous}
    if($code -ne 0){throw "[Contracts.Adb] exit=${code}: $output"}
    return $output
}
$devices=Invoke-Adb @('devices')
if($devices -notmatch ('(?m)^'+[regex]::Escape($DeviceSerial)+'\s+device\s*$')) {throw '[Contracts.Selection] explicit serial is not authorized/connected.'}
$abi=Invoke-Adb @('-s',$DeviceSerial,'shell','getprop','ro.product.cpu.abilist')
$api=Invoke-Adb @('-s',$DeviceSerial,'shell','getprop','ro.build.version.sdk')
if($abi -notmatch '(^|,)arm64-v8a(,|$)' -or [int]$api -lt 31){throw '[Contracts.Capability] ARM64/API31 required.'}
if($DeviceKind -eq 'NativeArm64' -and $abi -notmatch '^arm64-v8a(?:,|$)') {throw '[Contracts.Capability] native ARM64 evidence unavailable; select the explicit MuMu exception only for an authorized emulator run.'}
$device=@{Serial=$DeviceSerial;Kind=$DeviceKind;Abis=$abi;Api=[int]$api
    Model=(Invoke-Adb @('-s',$DeviceSerial,'shell','getprop','ro.product.model'))
    Kernel=(Invoke-Adb @('-s',$DeviceSerial,'shell','uname','-m'))
    NativeBridge=(Invoke-Adb @('-s',$DeviceSerial,'shell','getprop','ro.dalvik.vm.native.bridge'))}
$source=Get-JetSourceIdentity $RepositoryRoot
$remote='/data/local/tmp/jetengine-contracts-'+[guid]::NewGuid().ToString('N')
if($remote -notmatch '^/data/local/tmp/jetengine-contracts-[a-f0-9]{32}$'){throw 'Unsafe staging path.'}
$results=@()
try {
    [void](Invoke-Adb @('-s',$DeviceSerial,'shell','mkdir','-p',$remote))
    [void](Invoke-Adb @('-s',$DeviceSerial,'push',$runtime,"$remote/libc++_shared.so"))
    # Project prototype/Level-entry suites also read cooked fixtures. A focused
    # selection must receive the same validated input tree as the full inventory.
    $fixtureRoot=$receipt.FixtureDirectory
    [void](Invoke-Adb @('-s',$DeviceSerial,'push',$fixtureRoot,"$remote/cooked-fixtures"))
    foreach($suite in $selected){
        $target=@($graph.Projects|Where-Object Name -eq $suite.Android)[0]
        if(-not $target -or $target.Name -notin $graph.NativeSuites){throw '[Contracts.Inventory] missing declared native target.'}
        $binary=Join-Path $RepositoryRoot $graph.Outputs[$target.StableOutputKey][$Configuration]
        $timer=[Diagnostics.Stopwatch]::StartNew()
        $record=@{Id=$suite.Id;Kind=$suite.Kind;Target=$target.Name;Status='Failed';ExitCode=-1;Artifact=$binary;ArtifactHash='';Device=$device;CaseCount=0;PassedCount=0}
        try {
            $record.ArtifactHash=(Get-FileHash -LiteralPath $binary -Algorithm SHA256).Hash
            [void](Invoke-Adb @('-s',$DeviceSerial,'push',$binary,"$remote/$($target.Name)"))
            [void](Invoke-Adb @('-s',$DeviceSerial,'shell','chmod','755',"$remote/$($target.Name)"))
            $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
            try {
                $output=(& $adb -s $DeviceSerial shell "cd $remote && LD_LIBRARY_PATH=$remote JETENGINE_COOKED_FIXTURES=$remote/cooked-fixtures ./$($target.Name)" 2>&1 | Out-String)
                $record.ExitCode=$LASTEXITCODE
            } finally {$ErrorActionPreference=$previous}
            [IO.File]::WriteAllText((Join-Path $OutputDirectory ($suite.Id+'.log')),$output)
            if($suite.Kind -eq 'Tests') {
                if($output -notmatch '(?m)^(\d+)/(\d+) tests passed\s*$'){throw 'Missing case summary.'}
                $record.PassedCount=[int]$Matches[1];$record.CaseCount=[int]$Matches[2]
                if($record.CaseCount -le 0 -or $record.PassedCount -ne $record.CaseCount -or
                    [regex]::Matches($output,'(?m)^\[PASS\] ').Count -ne $record.CaseCount){throw 'Incomplete named case execution.'}
            }
            if($record.ExitCode -ne 0){throw 'Native process failed.'}
            $record.Status='Passed'
        } catch {$record.Reason=$_.Exception.Message}
        $record.DurationMilliseconds=$timer.ElapsedMilliseconds
        $results+=$record
        Write-Host "$($suite.Id): $($record.Status) ($($record.PassedCount)/$($record.CaseCount))"
    }
} finally {
    if($remote -notmatch '^/data/local/tmp/jetengine-contracts-[a-f0-9]{32}$'){throw 'Unsafe cleanup path.'}
    [void](Invoke-Adb @('-s',$DeviceSerial,'shell','rm','-rf',$remote))
}
$report=@{SchemaVersion=1;UtcTimestamp=[DateTime]::UtcNow.ToString('o');Revision=$source.Revision;DirtyFingerprint=$source.DirtyFingerprint
    CatalogHash=$graph.GraphProvenance.CatalogHash;Platform='Android';Configuration=$Configuration;Suites=$results;Device=$device;Toolchain=$receipt.Toolchain;InputArtifacts=$receipt.InputArtifacts}
$report | ConvertTo-Json -Depth 12 | Set-Content -Encoding UTF8 (Join-Path $OutputDirectory 'report.json')
$expected=@{Revision=$source.Revision;DirtyFingerprint=$source.DirtyFingerprint;CatalogHash=$graph.GraphProvenance.CatalogHash;Platform='Android';Configuration=$Configuration;Suites=@($selected.Id)}
Assert-JetEvidence $report $expected
Write-Host "Android contract evidence: $OutputDirectory"
