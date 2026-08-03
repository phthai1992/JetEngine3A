[CmdletBinding()]
param(
    [ValidateRange(1, 600)]
    [int]$TimeoutSeconds = 60,

    [string]$SolutionPath,
    [string]$ExecutablePath,
    [string]$RuntimeReportPath,
    [string]$EvidenceDirectory,

    [switch]$SkipBuild,
    [switch]$ValidateOnly,
    [switch]$ParserSelfTest
)

Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'

$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$buildScript = Join-Path $repoRoot 'Scripts\Build\Windows\GenerateJetEngineSolution.ps1'

if (-not $SolutionPath) {
    $SolutionPath = Join-Path $repoRoot 'Build\Windows\JetEngine.sln'
}
if (-not $ExecutablePath) {
    $ExecutablePath = Join-Path $repoRoot 'Binaries\Win64\Automation\JetEngineSandbox.exe'
}

$SolutionPath = [IO.Path]::GetFullPath($SolutionPath)
$ExecutablePath = [IO.Path]::GetFullPath($ExecutablePath)
$stagedDirectory = Split-Path -Parent $ExecutablePath

if (-not $RuntimeReportPath) {
    $RuntimeReportPath = Join-Path $stagedDirectory 'Lifecycle\entry-lifecycle.json'
} elseif (-not [IO.Path]::IsPathRooted($RuntimeReportPath)) {
    $RuntimeReportPath = Join-Path $stagedDirectory $RuntimeReportPath
}
if (-not $EvidenceDirectory) {
    $EvidenceDirectory = Join-Path $stagedDirectory 'Lifecycle\StartupFailureLifecycle'
} elseif (-not [IO.Path]::IsPathRooted($EvidenceDirectory)) {
    $EvidenceDirectory = Join-Path $stagedDirectory $EvidenceDirectory
}

$RuntimeReportPath = [IO.Path]::GetFullPath($RuntimeReportPath)
$EvidenceDirectory = [IO.Path]::GetFullPath($EvidenceDirectory)

$scenarioReports = @{
    InitializeFailure = Join-Path $EvidenceDirectory 'initialize-failure.json'
    LoadSurfaceFailure = Join-Path $EvidenceDirectory 'load-surface-failure.json'
    DeviceReset = Join-Path $EvidenceDirectory 'device-reset.json'
}

function Get-MSBuildPath {
    $command = Get-Command 'msbuild.exe' -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }

    $programFilesX86 = [Environment]::GetFolderPath('ProgramFilesX86')
    $vswhere = Join-Path $programFilesX86 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $candidate = & $vswhere -products * -latest -requires Microsoft.Component.MSBuild `
            -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
        if ($candidate -and (Test-Path -LiteralPath $candidate)) { return $candidate }
    }

    throw 'MSBuild was not found. Install Visual Studio C++ build tools, including MSVC v142.'
}

function Invoke-AutomationBuild {
    if (-not (Test-Path -LiteralPath $buildScript -PathType Leaf)) {
        throw "Solution generator was not found: $buildScript"
    }

    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $buildScript
    if ($LASTEXITCODE -ne 0) {
        throw "JetEngine solution generation failed with exit code $LASTEXITCODE."
    }

    $msbuild = Get-MSBuildPath
    & $msbuild $SolutionPath '/t:JetEngineSandbox' `
        '/p:Configuration=Automation;Platform=x64' '/m' '/nologo'
    if ($LASTEXITCODE -ne 0) {
        throw "Automation build failed with exit code $LASTEXITCODE."
    }
}

function Get-ObjectPropertyValue {
    param(
        [Parameter(Mandatory = $true)]$InputObject,
        [Parameter(Mandatory = $true)][string[]]$Names
    )

    if ($InputObject -is [string]) { return $null }
    foreach ($name in $Names) {
        $property = $InputObject.PSObject.Properties | Where-Object {
            $_.Name -ieq $name
        } | Select-Object -First 1
        if ($property) { return $property.Value }
    }
    return $null
}

function Get-LifecycleEvents {
    param([Parameter(Mandatory = $true)]$Document)

    if ($Document -is [System.Array]) { return @($Document) }
    $events = Get-ObjectPropertyValue -InputObject $Document -Names @('events', 'lifecycleEvents')
    if ($null -eq $events) {
        throw 'Lifecycle report must be a JSON array or contain an events array.'
    }
    return @($events)
}

function Get-EventLabel {
    param([Parameter(Mandatory = $true)]$Event)

    if ($Event -is [string]) { return $Event.Trim() }
    $stage = Get-ObjectPropertyValue -InputObject $Event -Names @('stage', 'name')
    if ([string]::IsNullOrWhiteSpace([string]$stage)) {
        throw 'Every lifecycle event must contain a non-empty stage.'
    }

    $label = ([string]$stage).Trim()
    $reason = Get-ObjectPropertyValue -InputObject $Event -Names @('reason', 'reloadReason')
    if (-not [string]::IsNullOrWhiteSpace([string]$reason) -and $label -notmatch '\(') {
        $label = '{0}({1})' -f $label, ([string]$reason).Trim()
    }
    return $label
}

function Get-EventOutcome {
    param([Parameter(Mandatory = $true)]$Event)

    $outcome = Get-ObjectPropertyValue -InputObject $Event -Names @('outcome', 'result')
    if ([string]::IsNullOrWhiteSpace([string]$outcome)) { return 'Success' }
    return ([string]$outcome).Trim()
}

function Get-EventSessionGeneration {
    param([Parameter(Mandatory = $true)]$Event)

    $value = Get-ObjectPropertyValue -InputObject $Event `
        -Names @('sessionGeneration', 'runtimeSessionGeneration', 'session')
    if ($null -eq $value -or [string]::IsNullOrWhiteSpace([string]$value)) { return 0L }
    return [Convert]::ToInt64($value)
}

function Get-EventWorldId {
    param([Parameter(Mandatory = $true)]$Event)

    $value = Get-ObjectPropertyValue -InputObject $Event -Names @('worldId', 'WorldId')
    if ($null -eq $value -or [string]::IsNullOrWhiteSpace([string]$value)) { return 0L }
    return [Convert]::ToInt64($value)
}

function Get-MatchingIndices {
    param(
        [Parameter(Mandatory = $true)][object[]]$Events,
        [Parameter(Mandatory = $true)][string]$LabelPattern,
        [string]$Outcome,
        [long]$SessionGeneration = 0
    )

    $indices = @()
    for ($index = 0; $index -lt $Events.Count; ++$index) {
        if ((Get-EventLabel -Event $Events[$index]) -notmatch $LabelPattern) { continue }
        if ($Outcome -and (Get-EventOutcome -Event $Events[$index]) -ine $Outcome) { continue }
        if ($SessionGeneration -gt 0 -and
            (Get-EventSessionGeneration -Event $Events[$index]) -ne $SessionGeneration) { continue }
        $indices += $index
    }
    return @($indices)
}

function Read-LifecycleReport {
    param([Parameter(Mandatory = $true)][string]$Path)

    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Lifecycle report was not produced: $Path"
    }
    try {
        $document = Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json
    } catch {
        throw "Lifecycle report is not valid JSON: $Path. $($_.Exception.Message)"
    }
    $events = @(Get-LifecycleEvents -Document $document)
    if ($events.Count -eq 0) { throw "Lifecycle report contains no events: $Path" }
    return $events
}

function Assert-InitializeFailureReport {
    param([Parameter(Mandatory = $true)][object[]]$Events)

    $failedInitialize = @(Get-MatchingIndices -Events $Events `
        -LabelPattern '^Initialize$' -Outcome 'Failure')
    if ($failedInitialize.Count -ne 1) {
        throw "Initialize injection must record exactly one failed Initialize; observed $($failedInitialize.Count)."
    }
    foreach ($forbidden in @('^LoadRenderSurface', '^Tick$', '^RenderFrame$')) {
        if (@(Get-MatchingIndices -Events $Events -LabelPattern $forbidden).Count -ne 0) {
            throw "Initialize failure entered a forbidden later stage matching '$forbidden'."
        }
    }
}

function Assert-LoadSurfaceFailureReport {
    param([Parameter(Mandatory = $true)][object[]]$Events)

    $initialize = @(Get-MatchingIndices -Events $Events -LabelPattern '^Initialize$' -Outcome 'Success')
    $failedLoad = @(Get-MatchingIndices -Events $Events `
        -LabelPattern '^LoadRenderSurface(?:\(InitialLoad\))?$' -Outcome 'Failure')
    $gameStop = @(Get-MatchingIndices -Events $Events -LabelPattern '^(?:Game\.Stop|World\.EndPlay)$')

    if ($initialize.Count -ne 1 -or $failedLoad.Count -ne 1) {
        throw 'Load-surface injection must record one successful Initialize and one failed LoadRenderSurface.'
    }
    if ($initialize[0] -ge $failedLoad[0]) {
        throw 'Initialize must precede the injected LoadRenderSurface failure.'
    }
    if ($gameStop.Count -lt 1 -or $gameStop[0] -le $failedLoad[0]) {
        throw 'LoadRenderSurface failure must record game/World shutdown after the failed load.'
    }
    foreach ($forbidden in @('^Tick$', '^RenderFrame$')) {
        if (@(Get-MatchingIndices -Events $Events -LabelPattern $forbidden).Count -ne 0) {
            throw "LoadRenderSurface failure entered a forbidden later stage matching '$forbidden'."
        }
    }
}

function Assert-DeviceResetReport {
    param([Parameter(Mandatory = $true)][object[]]$Events)

    $sessionGenerations = @($Events | ForEach-Object {
        Get-EventSessionGeneration -Event $_
    } | Where-Object { $_ -gt 0 } | Select-Object -Unique)
    if ($sessionGenerations.Count -ne 2) {
        throw "One device reset must produce exactly two runtime sessions; observed $($sessionGenerations.Count)."
    }

    $oldSession = [long]$sessionGenerations[0]
    $newSession = [long]$sessionGenerations[1]
    if ($newSession -le $oldSession) {
        throw "The post-reset session generation must increase: old=$oldSession new=$newSession."
    }

    $transitions = 0
    $lastSession = 0L
    foreach ($event in $Events) {
        $session = Get-EventSessionGeneration -Event $event
        if ($session -le 0) { continue }
        if ($lastSession -gt 0 -and $session -ne $lastSession) { ++$transitions }
        $lastSession = $session
    }
    if ($transitions -ne 1) {
        throw "One-shot reset must change session generation exactly once; observed $transitions transitions."
    }

    $resetMarkers = @(Get-MatchingIndices -Events $Events `
        -LabelPattern '^(?:DeviceReset(?:\.Requested)?|RequestDeviceReset)$')
    if ($resetMarkers.Count -gt 0 -and $resetMarkers.Count -ne 1) {
        throw "Device reset marker must occur exactly once when present; observed $($resetMarkers.Count)."
    }

    $oldRender = @(Get-MatchingIndices -Events $Events -LabelPattern '^RenderFrame$' `
        -Outcome 'Success' -SessionGeneration $oldSession)
    $oldStop = @(Get-MatchingIndices -Events $Events `
        -LabelPattern '^(?:Game\.Stop|World\.EndPlay)$' -SessionGeneration $oldSession)
    $oldSurfaceRelease = @(Get-MatchingIndices -Events $Events `
        -LabelPattern '^(?:GraphicsSurface\.Unload|UnloadRenderSurface\(Shutdown\))$' `
        -SessionGeneration $oldSession)
    $oldExit = @(Get-MatchingIndices -Events $Events `
        -LabelPattern '^(?:(?:Host\.)?Exit|FinalizeShutdown)$' -SessionGeneration $oldSession)
    if ($oldRender.Count -lt 1) { throw 'Device reset must be injected after an old-session presentation.' }
    if ($oldStop.Count -lt 1) { throw 'Old-session game/World shutdown evidence is missing.' }
    if ($oldSurfaceRelease.Count -lt 1) { throw 'Old-session surface release evidence is missing.' }
    if ($oldExit.Count -ne 1) { throw 'Old-session Exit/FinalizeShutdown must occur exactly once.' }
    if ($oldStop[0] -ge $oldSurfaceRelease[0]) {
        throw 'Old game/World shutdown must precede old render-surface release.'
    }
    if ($oldSurfaceRelease[-1] -ge $oldExit[0]) {
        throw 'Old render-surface release must precede old-session Exit/FinalizeShutdown.'
    }

    $newInitialize = @(Get-MatchingIndices -Events $Events -LabelPattern '^Initialize$' `
        -Outcome 'Success' -SessionGeneration $newSession)
    $newLoad = @(Get-MatchingIndices -Events $Events `
        -LabelPattern '^LoadRenderSurface(?:\(InitialLoad\))?$' `
        -Outcome 'Success' -SessionGeneration $newSession)
    $newRender = @(Get-MatchingIndices -Events $Events -LabelPattern '^RenderFrame$' `
        -Outcome 'Success' -SessionGeneration $newSession)
    if ($newInitialize.Count -ne 1 -or $newLoad.Count -ne 1 -or $newRender.Count -lt 1) {
        throw 'Post-reset session must complete fresh Initialize/Load and resume rendering.'
    }
    if ($oldExit[0] -ge $newInitialize[0] -or
        $newInitialize[0] -ge $newLoad[0] -or $newLoad[0] -ge $newRender[0]) {
        throw 'Reset ordering must be old Exit, fresh Initialize/Load, then resumed RenderFrame.'
    }

    $oldWorldIds = @($Events | Where-Object {
        (Get-EventSessionGeneration -Event $_) -eq $oldSession
    } | ForEach-Object { Get-EventWorldId -Event $_ } | Where-Object { $_ -gt 0 } | Select-Object -Unique)
    $newWorldIds = @($Events | Where-Object {
        (Get-EventSessionGeneration -Event $_) -eq $newSession
    } | ForEach-Object { Get-EventWorldId -Event $_ } | Where-Object { $_ -gt 0 } | Select-Object -Unique)
    if ($oldWorldIds.Count -ne 1 -or $newWorldIds.Count -ne 1) {
        throw 'Each reset session must report exactly one stable non-zero worldId.'
    }
    if ([long]$oldWorldIds[0] -eq [long]$newWorldIds[0]) {
        throw "Device reset must create a new WorldId; both sessions reported $($oldWorldIds[0])."
    }

    return [pscustomobject]@{
        OldSessionGeneration = $oldSession
        NewSessionGeneration = $newSession
        OldWorldId = [long]$oldWorldIds[0]
        NewWorldId = [long]$newWorldIds[0]
        PostResetRenderFrames = $newRender.Count
        ResetMarkers = $resetMarkers.Count
    }
}

function Invoke-AutomationScenario {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][string[]]$Arguments,
        [Parameter(Mandatory = $true)][int[]]$AcceptedExitCodes,
        [Parameter(Mandatory = $true)][string]$EvidencePath
    )

    if (-not (Test-Path -LiteralPath $ExecutablePath -PathType Leaf)) {
        throw "Automation executable was not found: $ExecutablePath"
    }
    $processName = [IO.Path]::GetFileNameWithoutExtension($ExecutablePath)
    if (Get-Process -Name $processName -ErrorAction SilentlyContinue) {
        throw "$processName is already running. Close it before starting '$Name'."
    }

    $stdoutPath = Join-Path ([IO.Path]::GetTempPath()) `
        ("JetEngine-{0}-{1}.stdout.log" -f $Name, [Guid]::NewGuid())
    $stderrPath = Join-Path ([IO.Path]::GetTempPath()) `
        ("JetEngine-{0}-{1}.stderr.log" -f $Name, [Guid]::NewGuid())
    $startedUtc = [DateTime]::UtcNow
    $process = $null
    try {
        $process = Start-Process -FilePath $ExecutablePath -ArgumentList $Arguments `
            -WorkingDirectory $stagedDirectory -RedirectStandardOutput $stdoutPath `
            -RedirectStandardError $stderrPath -NoNewWindow -PassThru
        if (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            throw "Automation scenario '$Name' exceeded the $TimeoutSeconds-second timeout."
        }
        $process.WaitForExit()
        $process.Refresh()

        $stdout = if (Test-Path -LiteralPath $stdoutPath) { Get-Content -Raw -LiteralPath $stdoutPath } else { '' }
        $stderr = if (Test-Path -LiteralPath $stderrPath) { Get-Content -Raw -LiteralPath $stderrPath } else { '' }
        if ($null -ne $process.ExitCode -and $process.ExitCode -notin $AcceptedExitCodes) {
            throw "Scenario '$Name' exited with code $($process.ExitCode).`nSTDOUT:`n$stdout`nSTDERR:`n$stderr"
        }
        if (-not (Test-Path -LiteralPath $RuntimeReportPath -PathType Leaf)) {
            throw "Scenario '$Name' did not produce its lifecycle report: $RuntimeReportPath"
        }
        if ((Get-Item -LiteralPath $RuntimeReportPath).LastWriteTimeUtc -lt $startedUtc.AddSeconds(-2)) {
            throw "Scenario '$Name' left a stale lifecycle report: $RuntimeReportPath"
        }

        New-Item -ItemType Directory -Path (Split-Path -Parent $EvidencePath) -Force | Out-Null
        Copy-Item -LiteralPath $RuntimeReportPath -Destination $EvidencePath -Force
    } finally {
        Remove-Item -LiteralPath $stdoutPath, $stderrPath -Force -ErrorAction SilentlyContinue
        if ($process) { $process.Dispose() }
    }
}

function Invoke-ParserSelfTest {
    $initializeFailure = @(
        [pscustomobject]@{ stage = 'Initialize'; outcome = 'Failure'; sessionGeneration = 1 }
    )
    Assert-InitializeFailureReport -Events $initializeFailure

    $loadFailure = @(
        [pscustomobject]@{ stage = 'Initialize'; outcome = 'Success'; sessionGeneration = 1; worldId = 10 },
        [pscustomobject]@{ stage = 'LoadRenderSurface'; reason = 'InitialLoad'; outcome = 'Failure'; sessionGeneration = 1; worldId = 10 },
        [pscustomobject]@{ stage = 'Game.Stop'; outcome = 'Success'; sessionGeneration = 1; worldId = 10 }
    )
    Assert-LoadSurfaceFailureReport -Events $loadFailure

    $deviceReset = @(
        [pscustomobject]@{ stage = 'Initialize'; outcome = 'Success'; sessionGeneration = 1; worldId = 10 },
        [pscustomobject]@{ stage = 'LoadRenderSurface'; reason = 'InitialLoad'; outcome = 'Success'; sessionGeneration = 1; worldId = 10 },
        [pscustomobject]@{ stage = 'RenderFrame'; outcome = 'Success'; sessionGeneration = 1; worldId = 10 },
        [pscustomobject]@{ stage = 'DeviceReset.Requested'; outcome = 'Success'; sessionGeneration = 1; worldId = 10 },
        [pscustomobject]@{ stage = 'Game.Stop'; outcome = 'Success'; sessionGeneration = 1; worldId = 10 },
        [pscustomobject]@{ stage = 'UnloadRenderSurface'; reason = 'Shutdown'; outcome = 'Success'; sessionGeneration = 1; worldId = 10 },
        [pscustomobject]@{ stage = 'FinalizeShutdown'; outcome = 'Success'; sessionGeneration = 1; worldId = 10 },
        [pscustomobject]@{ stage = 'Initialize'; outcome = 'Success'; sessionGeneration = 2; worldId = 11 },
        [pscustomobject]@{ stage = 'LoadRenderSurface'; reason = 'InitialLoad'; outcome = 'Success'; sessionGeneration = 2; worldId = 11 },
        [pscustomobject]@{ stage = 'RenderFrame'; outcome = 'Success'; sessionGeneration = 2; worldId = 11 }
    )
    $result = Assert-DeviceResetReport -Events $deviceReset
    if ($result.OldWorldId -ne 10 -or $result.NewWorldId -ne 11) {
        throw 'Parser self-test returned incorrect WorldId evidence.'
    }

    $duplicateReset = @($deviceReset[0..3] + $deviceReset[3..($deviceReset.Count - 1)])
    $rejected = $false
    try { $null = Assert-DeviceResetReport -Events $duplicateReset } catch { $rejected = $true }
    if (-not $rejected) { throw 'Parser self-test did not reject a duplicate reset marker.' }

    Write-Host '[PASS] startup-failure-lifecycle parser self-test.'
}

if ($ParserSelfTest) {
    Invoke-ParserSelfTest
    return
}

if (-not $ValidateOnly -and -not $SkipBuild) {
    Invoke-AutomationBuild
}

if (-not $ValidateOnly) {
    Invoke-AutomationScenario -Name 'initialize-failure' `
        -Arguments @('--automation', '--fail-stage=initialize') -AcceptedExitCodes @(0, 1) `
        -EvidencePath $scenarioReports.InitializeFailure
    Invoke-AutomationScenario -Name 'load-surface-failure' `
        -Arguments @('--automation', '--fail-stage=load-surface') -AcceptedExitCodes @(0, 1) `
        -EvidencePath $scenarioReports.LoadSurfaceFailure
    Invoke-AutomationScenario -Name 'device-reset' `
        -Arguments @('--automation', '--inject-device-reset') -AcceptedExitCodes @(0) `
        -EvidencePath $scenarioReports.DeviceReset
}

$initializeEvents = @(Read-LifecycleReport -Path $scenarioReports.InitializeFailure)
$loadSurfaceEvents = @(Read-LifecycleReport -Path $scenarioReports.LoadSurfaceFailure)
$deviceResetEvents = @(Read-LifecycleReport -Path $scenarioReports.DeviceReset)

Assert-InitializeFailureReport -Events $initializeEvents
Assert-LoadSurfaceFailureReport -Events $loadSurfaceEvents
$resetResult = Assert-DeviceResetReport -Events $deviceResetEvents

Write-Host '[PASS] Initialize failure exited before load/update/render.'
Write-Host '[PASS] LoadRenderSurface failure stopped game/World before update/render.'
Write-Host (('[PASS] One-shot device reset: session {0}/World {1} -> session {2}/World {3}; ' +
    '{4} post-reset render frame(s).') -f $resetResult.OldSessionGeneration, $resetResult.OldWorldId,
    $resetResult.NewSessionGeneration, $resetResult.NewWorldId, $resetResult.PostResetRenderFrames)

[pscustomobject]@{
    InitializeFailureReport = $scenarioReports.InitializeFailure
    LoadSurfaceFailureReport = $scenarioReports.LoadSurfaceFailure
    DeviceResetReport = $scenarioReports.DeviceReset
    OldSessionGeneration = $resetResult.OldSessionGeneration
    NewSessionGeneration = $resetResult.NewSessionGeneration
    OldWorldId = $resetResult.OldWorldId
    NewWorldId = $resetResult.NewWorldId
    PostResetRenderFrames = $resetResult.PostResetRenderFrames
}
