[CmdletBinding()]
param(
    [string]$DeviceSerial,
    [string]$AdbPath,
    [ValidateSet('NativeArm64','MuMu')][string]$DeviceKind='NativeArm64',
    [string]$CapturePath,
    [ValidateRange(1, 30)][int]$ShortBackgroundSeconds = 2,
    [ValidateRange(1, 60)][int]$LongBackgroundSeconds = 10,
    [ValidateRange(1, 30)][int]$SettingsSeconds = 2,
    [ValidateRange(1, 30)][int]$ResumeTimeoutSeconds = 5,
    [switch]$RunSelfTests
)

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$applicationId = 'com.jetengine.sandbox.debug'
$activity = 'android.app.NativeActivity'
$component = "$applicationId/$activity"
$lifecyclePrefix = 'JetEngineLifecycle '
$markerPrefix = 'JetEngineMarker '
$allowedStages = @(
    'session.init', 'world.open', 'world.close', 'surface.bind', 'surface.load',
    'presentation.first', 'surface.unload', 'surface.clear', 'session.shutdown', 'input.bindings'
)
# Stages not tied to a surface ReloadReason -- session- and World-scoped
# events use an empty reason, matching session.init.
$reasonlessStages = @('session.init', 'world.open', 'world.close')
$allowedReasons = @(
    '', 'InitialLoad', 'Resize', 'RenderTargetChange', 'SurfaceRecreated', 'Shutdown'
)
$allowedOutcomes = @('success', 'failure', 'skipped')

function Stop-ResumeValidation([string]$Stage, [string]$Message) {
    throw "[$Stage] $Message"
}

function Resolve-AdbExecutable([string]$Requested) {
    if ($Requested) {
        $resolved = [IO.Path]::GetFullPath($Requested)
        if (-not (Test-Path -LiteralPath $resolved -PathType Leaf)) {
            Stop-ResumeValidation 'Device.Connection' "adb does not exist: $resolved"
        }
        return $resolved
    }
    $command = Get-Command adb.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    $sdkRoot = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { $env:ANDROID_HOME }
    if ($sdkRoot) {
        $candidate = Join-Path $sdkRoot 'platform-tools\adb.exe'
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            return [IO.Path]::GetFullPath($candidate)
        }
    }
    Stop-ResumeValidation 'Device.Connection' `
        'adb.exe was not found; install Android platform-tools or pass -AdbPath.'
}

function Invoke-Adb([string[]]$Arguments) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    try {
        $output = (& $script:ResolvedAdb @Arguments 2>&1 | Out-String).Trim()
        $exitCode = $LASTEXITCODE
    } catch {
        $timer.Stop()
        Stop-ResumeValidation 'Device.Connection' `
            "adb invocation failed for '$($Arguments -join ' ')': $($_.Exception.Message)"
    }
    $timer.Stop()
    return [pscustomobject]@{
        Output = $output
        ExitCode = $exitCode
        ElapsedMs = [int]$timer.ElapsedMilliseconds
    }
}

function Invoke-DeviceAdb([string]$Serial, [string[]]$Arguments) {
    return Invoke-Adb (@('-s', $Serial) + $Arguments)
}

function Assert-AdbSuccess($Result, [string]$Stage, [string]$Action) {
    if ($Result.ExitCode -ne 0) {
        $resolvedStage = if ($Result.Output -match '(?i)device (?:offline|unauthorized|not found)|no devices|disconnected|closed') {
            'Device.Connection'
        } else { $Stage }
        Stop-ResumeValidation $resolvedStage "$Action failed: $($Result.Output)"
    }
}

function ConvertFrom-Logcat([string]$Text) {
    $events = @()
    $index = 0
    foreach ($line in ($Text -split "`r?`n")) {
        ++$index
        $processId = $null
        $tag = ''
        $message = $line
        if ($line -match '^\S+\s+\S+\s+(\d+)\s+\d+\s+[VDIWEF]\s+([^:]+):\s?(.*)$') {
            $processId = [int64]$matches[1]
            $tag = $matches[2].Trim()
            $message = $matches[3]
        } elseif ($line -match '^[VDIWEF]/([^\(]+)\(\s*(\d+)\):\s?(.*)$') {
            $tag = $matches[1].Trim()
            $processId = [int64]$matches[2]
            $message = $matches[3]
        }
        $events += [pscustomobject]@{
            Index = $index
            Pid = $processId
            Tag = $tag
            Message = $message
            Raw = $line
        }
    }
    return $events
}

function ConvertFrom-LifecycleEvent($LogEvent) {
    if (-not $LogEvent.Message.StartsWith($lifecyclePrefix, [StringComparison]::Ordinal)) {
        return $null
    }
    $json = $LogEvent.Message.Substring($lifecyclePrefix.Length)
    if (-not $json -or $json -match "[`r`n]") {
        Stop-ResumeValidation 'Device.Resume' `
            "lifecycle record at log line $($LogEvent.Index) is not one compact line."
    }
    try { $record = $json | ConvertFrom-Json }
    catch {
        Stop-ResumeValidation 'Device.Resume' `
            "malformed lifecycle JSON at log line $($LogEvent.Index): $($_.Exception.Message)"
    }
    foreach ($field in @('schema','stage','reason','outcome','sessionGeneration','surfaceGeneration','worldId','worldGeneration')) {
        if ($record.PSObject.Properties.Name -notcontains $field) {
            Stop-ResumeValidation 'Device.Resume' `
                "lifecycle record at log line $($LogEvent.Index) is missing '$field'."
        }
    }
    if ($record.schema -ne 1) {
        Stop-ResumeValidation 'Device.Resume' `
            "unsupported lifecycle schema at log line $($LogEvent.Index): $($record.schema)"
    }
    if ($allowedStages -notcontains [string]$record.stage) {
        Stop-ResumeValidation 'Device.Resume' `
            "unknown lifecycle stage at log line $($LogEvent.Index): $($record.stage)"
    }
    if ($record.stage -eq 'input.bindings') {
        if ($record.reason -notmatch '^resolved=(\d+);expected=(\d+)$' -or
            [int]$Matches[2] -le 0 -or
            ($record.outcome -eq 'success' -and $Matches[1] -ne $Matches[2])) {
            Stop-ResumeValidation 'Device.Resume' 'invalid input.bindings count evidence.'
        }
    } elseif ($allowedReasons -notcontains [string]$record.reason) {
        Stop-ResumeValidation 'Device.Resume' `
            "unknown lifecycle reason at log line $($LogEvent.Index): $($record.reason)"
    }
    if ($allowedOutcomes -notcontains [string]$record.outcome) {
        Stop-ResumeValidation 'Device.Resume' `
            "unknown lifecycle outcome at log line $($LogEvent.Index): $($record.outcome)"
    }
    if ($reasonlessStages -contains [string]$record.stage -and $record.reason -ne '') {
        Stop-ResumeValidation 'Device.Resume' "$($record.stage) must use an empty reason."
    }
    if (($reasonlessStages -notcontains [string]$record.stage) -and $record.reason -eq '') {
        Stop-ResumeValidation 'Device.Resume' `
            "stage '$($record.stage)' must have a contract reason."
    }
    if ($record.outcome -eq 'skipped' -and
        @('surface.unload','surface.clear','session.shutdown') -notcontains $record.stage) {
        Stop-ResumeValidation 'Device.Resume' `
            "skipped is not valid for stage '$($record.stage)'."
    }
    $numeric = @{}
    foreach ($field in @('sessionGeneration','surfaceGeneration','worldId','worldGeneration')) {
        [uint64]$value = 0
        if (-not [uint64]::TryParse([string]$record.$field, [ref]$value)) {
            Stop-ResumeValidation 'Device.Resume' `
                "lifecycle field '$field' is not unsigned at log line $($LogEvent.Index)."
        }
        $numeric[$field] = $value
    }
    return [pscustomobject]@{
        Index = $LogEvent.Index
        Pid = $LogEvent.Pid
        Stage = [string]$record.stage
        Reason = [string]$record.reason
        Outcome = [string]$record.outcome
        SessionGeneration = $numeric.sessionGeneration
        SurfaceGeneration = $numeric.surfaceGeneration
        WorldId = $numeric.worldId
        WorldGeneration = $numeric.worldGeneration
        Json = $json
    }
}

# Game-authored marker records (feature 005). Emitted under their own log
# prefix because the JetEngineLifecycle record above has a closed stage/reason/
# outcome vocabulary that rejects unknown values -- a game stage is not part of
# it. See specs/005-world-entity-transform/trace-marker-path.md.
function ConvertFrom-MarkerEvent($LogEvent) {
    $prefix=if($LogEvent.Message.StartsWith('JetEngineGameDiagnostic ',[StringComparison]::Ordinal)){'JetEngineGameDiagnostic '}else{$markerPrefix}
    if (-not $LogEvent.Message.StartsWith($prefix, [StringComparison]::Ordinal)) {
        return $null
    }
    $json = $LogEvent.Message.Substring($prefix.Length)
    if (-not $json -or $json -match "[`r`n]") {
        Stop-ResumeValidation 'Device.Resume' `
            "marker record at log line $($LogEvent.Index) is not one compact line."
    }
    try { $record = $json | ConvertFrom-Json }
    catch {
        Stop-ResumeValidation 'Device.Resume' `
            "malformed marker JSON at log line $($LogEvent.Index): $($_.Exception.Message)"
    }
    foreach ($field in @('schema','stage','phase','sessionGeneration','surfaceGeneration','worldGeneration','message')) {
        if ($record.PSObject.Properties.Name -notcontains $field) {
            Stop-ResumeValidation 'Device.Resume' `
                "marker record at log line $($LogEvent.Index) is missing '$field'."
        }
    }
    if ($record.schema -ne 1) {
        Stop-ResumeValidation 'Device.Resume' `
            "unsupported marker schema at log line $($LogEvent.Index): $($record.schema)"
    }
    if($prefix -eq 'JetEngineGameDiagnostic ' -and $record.stage -ne 'Sandbox.MarkerEntity'){return $null}

    $fields = @{}
    foreach ($pair in ([string]$record.message -split ';')) {
        if ($pair -match '^(?<Key>[A-Za-z0-9_]+)=(?<Value>.*)$') { $fields[$Matches.Key] = $Matches.Value }
    }
    foreach ($required in @('worldId','entityWorld','entityIndex','entityGeneration','alive')) {
        if (-not $fields.ContainsKey($required)) {
            Stop-ResumeValidation 'Device.Resume' `
                "marker payload at log line $($LogEvent.Index) is missing '$required'."
        }
    }
    return [pscustomobject]@{
        Index = $LogEvent.Index
        Pid = $LogEvent.Pid
        Stage = [string]$record.stage
        SessionGeneration = [uint64]$record.sessionGeneration
        SurfaceGeneration = [uint64]$record.surfaceGeneration
        WorldGeneration = [uint64]$record.worldGeneration
        Message = [string]$record.message
        WorldId = [uint64]$fields['worldId']
        EntityWorld = [uint32]$fields['entityWorld']
        EntityIndex = [uint32]$fields['entityIndex']
        EntityGeneration = [uint32]$fields['entityGeneration']
        Alive = ([string]$fields['alive'] -eq '1')
    }
}

function Get-MarkerEvents([object[]]$LogEvents) {
    $records = @()
    foreach ($event in $LogEvents) {
        $record = ConvertFrom-MarkerEvent $event
        if ($null -ne $record) { $records += $record }
    }
    return $records
}

# The US4 measurement: the same entity, alive, with the same placement, on both
# sides of a real surface teardown/recreate -- not merely present afterwards.
function Assert-MarkerSurvival([object[]]$LogEvents, [uint64]$ExpectedPid,
                               [uint64]$LoadSurfaceGeneration) {
    $markers = @(Get-MarkerEvents $LogEvents | Where-Object { $_.Pid -eq $ExpectedPid })
    if ($markers.Count -eq 0) {
        return [pscustomobject]@{ Status='Inconclusive'; Reason='no game-authored marker records were observed for the running PID' }
    }

    $before = @($markers | Where-Object { $_.SurfaceGeneration -lt $LoadSurfaceGeneration })
    $after = @($markers | Where-Object { $_.SurfaceGeneration -ge $LoadSurfaceGeneration })
    if ($before.Count -eq 0 -or $after.Count -eq 0) {
        return [pscustomobject]@{
            Status = 'Inconclusive'
            Reason = ("marker records did not bracket the surface recreation " +
                      "(before=$($before.Count), after=$($after.Count) at generation $LoadSurfaceGeneration)")
        }
    }

    $distinct = @($markers | ForEach-Object { $_.Message } | Sort-Object -Unique)
    if ($distinct.Count -ne 1) {
        Stop-ResumeValidation 'Device.Resume' `
            ("marker entity changed across surface recreation; observed $($distinct.Count) distinct payloads:`n" +
             ($distinct -join "`n"))
    }
    $dead = @($markers | Where-Object { -not $_.Alive })
    if ($dead.Count) {
        Stop-ResumeValidation 'Device.Resume' `
            'marker entity reported not alive across surface recreation.'
    }
    $reference = $markers[0]
    if ($reference.EntityGeneration -eq 0 -or $reference.EntityWorld -eq 0) {
        Stop-ResumeValidation 'Device.Resume' "marker entity identity is invalid: $($reference.Message)"
    }
    $expectedTag = [uint32]($reference.WorldId -band 0xFFFFFFFF)
    if ($reference.EntityWorld -ne $expectedTag) {
        Stop-ResumeValidation 'Device.Resume' `
            "marker entity world tag $($reference.EntityWorld) does not match issuing WorldId $($reference.WorldId)."
    }
    return [pscustomobject]@{
        Status = 'Passed'
        Samples = $markers.Count
        SamplesBefore = $before.Count
        SamplesAfter = $after.Count
        Entity = ("{0}:{1}:{2}" -f $reference.EntityWorld, $reference.EntityIndex, $reference.EntityGeneration)
        WorldId = $reference.WorldId
    }
}

function Get-LifecycleEvents([object[]]$LogEvents) {
    $records = @()
    foreach ($event in $LogEvents) {
        $record = ConvertFrom-LifecycleEvent $event
        if ($null -ne $record) { $records += $record }
    }
    return $records
}

function Assert-SameProcess([string]$Before, [string]$After) {
    if (-not $Before -or -not $After -or $Before.Trim() -ne $After.Trim()) {
        Stop-ResumeValidation 'Device.Resume' `
            "Sandbox PID changed across resume: before='$Before' after='$After'."
    }
}

function Assert-SurfaceRecreation([object[]]$LogEvents, [uint64]$ExpectedPid,
                                  $BeforeRecord, [int]$ResumeMilliseconds) {
    if ($ResumeMilliseconds -gt ($ResumeTimeoutSeconds * 1000)) {
        Stop-ResumeValidation 'Device.Resume' `
            "resume exceeded $ResumeTimeoutSeconds seconds: ${ResumeMilliseconds}ms."
    }
    $marker = @($LogEvents | Where-Object {
        $_.Pid -eq $ExpectedPid -and $_.Tag -ceq 'Platform.Android' -and $_.Message.Trim() -ceq 'term window'
    } | Select-Object -First 1)
    if ($marker.Count -eq 0) {
        return [pscustomobject]@{ Status='Inconclusive'; Reason='exact Platform.Android / term window marker was not observed' }
    }

    $allLifecycle = @(Get-LifecycleEvents $LogEvents)
    $afterMarker = @($allLifecycle | Where-Object {
        $_.Pid -eq $ExpectedPid -and $_.Index -gt $marker[0].Index
    })
    if (@($afterMarker | Where-Object { $_.Stage -eq 'session.shutdown' }).Count -gt 0) {
        Stop-ResumeValidation 'Device.Resume' `
            'session.shutdown occurred during native-surface recreation.'
    }
    $recreated = @($afterMarker | Where-Object { $_.Reason -eq 'SurfaceRecreated' })
    $expectedStages = @(
        'surface.unload', 'surface.clear', 'surface.bind', 'surface.load', 'presentation.first'
    )
    if ($recreated.Count -lt $expectedStages.Count) {
        return [pscustomobject]@{
            Status = 'Pending'
            Reason = "mapped term-window marker lacks the complete SurfaceRecreated sequence: observed=$($recreated.Stage -join ',')"
        }
    }
    $sequence = @($recreated | Select-Object -First $expectedStages.Count)
    for ($index = 0; $index -lt $expectedStages.Count; ++$index) {
        if ($sequence[$index].Stage -ne $expectedStages[$index] -or
            $sequence[$index].Outcome -ne 'success') {
            Stop-ResumeValidation 'Device.Resume' `
                "invalid SurfaceRecreated sequence at position ${index}: expected=$($expectedStages[$index])/success observed=$($sequence[$index].Stage)/$($sequence[$index].Outcome)"
        }
    }
    $unload = $sequence[0]
    $clear = $sequence[1]
    $bind = $sequence[2]
    $load = $sequence[3]
    $presentation = $sequence[4]
    $betweenUnloadAndLoad = @($afterMarker | Where-Object {
        $_.Index -gt $unload.Index -and $_.Index -lt $load.Index -and
        $_.Stage -eq 'presentation.first' -and $_.Outcome -eq 'success'
    })
    if ($betweenUnloadAndLoad.Count) {
        Stop-ResumeValidation 'Device.Resume' `
            'presentation occurred after unload and before the next successful load.'
    }
    # sessionGeneration is the play-session identity proxy (the play session
    # is created once per engine session and is never recreated by a surface
    # event); worldId and worldGeneration are the engine-owned World's
    # identity (004-core-lifecycle-architecture moved World ownership from
    # the game to EngineRuntime, so these now reflect the World object
    # itself, not a game-reported value). None of the three may change
    # across a surface replacement -- a surface event never touches World or
    # play-session identity.
    foreach ($record in $sequence) {
        if ($record.SessionGeneration -ne $BeforeRecord.SessionGeneration -or
            $record.WorldId -ne $BeforeRecord.WorldId -or
            $record.WorldGeneration -ne $BeforeRecord.WorldGeneration) {
            Stop-ResumeValidation 'Device.Resume' `
                'sessionGeneration/worldId/worldGeneration changed across SurfaceRecreated.'
        }
    }
    foreach ($record in @($unload,$clear,$bind)) {
        if ($record.SurfaceGeneration -ne $BeforeRecord.SurfaceGeneration) {
            Stop-ResumeValidation 'Device.Resume' `
                "surfaceGeneration advanced before successful load at stage '$($record.Stage)'."
        }
    }
    if ($load.SurfaceGeneration -ne ($BeforeRecord.SurfaceGeneration + 1) -or
        $presentation.SurfaceGeneration -ne $load.SurfaceGeneration) {
        Stop-ResumeValidation 'Device.Resume' `
            'surfaceGeneration did not advance exactly once at successful load.'
    }
    return [pscustomobject]@{
        Status = 'Passed'
        SessionGeneration = $load.SessionGeneration
        PreviousSurfaceGeneration = $BeforeRecord.SurfaceGeneration
        SurfaceGeneration = $load.SurfaceGeneration
        WorldId = $load.WorldId
        MarkerLine = $marker[0].Index
        PresentationLine = $presentation.Index
        ResumeMilliseconds = $ResumeMilliseconds
    }
}

function Assert-FinalShutdown([object[]]$LifecycleEvents) {
    $effective = @($LifecycleEvents | Where-Object {
        $_.Stage -eq 'session.shutdown' -and $_.Reason -eq 'Shutdown' -and $_.Outcome -eq 'success'
    })
    if ($effective.Count -ne 1) {
        Stop-ResumeValidation 'Device.Resume' `
            "expected exactly one effective final shutdown; observed=$($effective.Count)."
    }
    $shutdown = $effective[0]
    $laterProduction = @($LifecycleEvents | Where-Object {
        $_.Index -gt $shutdown.Index -and $_.Stage -in @('surface.bind','surface.load','presentation.first')
    })
    if ($laterProduction.Count) {
        Stop-ResumeValidation 'Device.Resume' `
            'surface work occurred after effective final shutdown.'
    }
    return $shutdown
}

function Save-ResumeLog([string]$Serial, [string]$Content, [int]$Attempt) {
    $root = Join-Path $repoRoot 'Saved\AndroidValidation'
    New-Item -ItemType Directory -Force -Path $root | Out-Null
    $safeSerial = $Serial -replace '[^A-Za-z0-9_.-]', '_'
    $stamp = [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff')
    $path = Join-Path $root "surface-resume-attempt$Attempt-$safeSerial-$stamp.log"
    [IO.File]::WriteAllText($path, $Content, [Text.UTF8Encoding]::new($false))
    return $path
}

function Get-CurrentPid([string]$Serial) {
    $result = Invoke-DeviceAdb $Serial @('shell','pidof',$applicationId)
    Assert-AdbSuccess $result 'Device.Connection' 'reading Sandbox PID'
    if ($result.Output.Trim() -notmatch '^\d+$') {
        Stop-ResumeValidation 'Device.Resume' "Sandbox process is not running: $($result.Output)"
    }
    return $result.Output.Trim()
}

function Get-LatestPresentation([string]$Serial, [uint64]$ExpectedPid) {
    $log = Invoke-DeviceAdb $Serial @('logcat','-d','-v','threadtime')
    Assert-AdbSuccess $log 'Device.Connection' 'collecting baseline lifecycle log'
    $records = @(Get-LifecycleEvents @(ConvertFrom-Logcat $log.Output) | Where-Object {
        $_.Pid -eq $ExpectedPid -and $_.Stage -eq 'presentation.first' -and $_.Outcome -eq 'success'
    })
    if ($records.Count -eq 0) {
        Stop-ResumeValidation 'Device.Resume' `
            'no successful baseline presentation record exists for the running PID.'
    }
    return $records[-1]
}

function Invoke-BackgroundStep([string]$Serial, [int]$Attempt) {
    if ($Attempt -eq 1 -or $Attempt -eq 2) {
        $homeKeyResult = Invoke-DeviceAdb $Serial @('shell','input','keyevent','KEYCODE_HOME')
        Assert-AdbSuccess $homeKeyResult 'Device.Resume' 'backgrounding Sandbox'
        Start-Sleep -Seconds $(if ($Attempt -eq 1) { $ShortBackgroundSeconds } else { $LongBackgroundSeconds })
    } else {
        $settings = Invoke-DeviceAdb $Serial @('shell','am','start','-W','-a','android.settings.SETTINGS')
        Assert-AdbSuccess $settings 'Device.Resume' 'foregrounding Android Settings'
        Start-Sleep -Seconds $SettingsSeconds
    }
}

function Invoke-SurfaceResume([string]$Serial) {
    $script:ResolvedAdb = Resolve-AdbExecutable $AdbPath
    if (-not $Serial) {
        Stop-ResumeValidation 'Device.Selection' `
            '-DeviceSerial is required for deterministic physical-device lifecycle validation.'
    }
    $beforePid = Get-CurrentPid $Serial
    $beforeRecord = Get-LatestPresentation $Serial ([uint64]$beforePid)
    $preservedLogs = @()

    # MuMu gives each app a virtual display; Home on display0 would otherwise
    # leave the game active elsewhere. Move only this test app's root task to
    # display0. Native input/window callbacks still come from the actual OS.
    $originalDisplay=$null;$rootTask=$null
    if($DeviceKind -eq 'MuMu'){
        $stacks=Invoke-DeviceAdb $Serial @('shell','am','stack','list')
        Assert-AdbSuccess $stacks 'Device.Resume' 'listing MuMu app display'
        $block=[regex]::Match($stacks.Output,'(?s)RootTask id=(\d+)[^\r\n]*displayId=(\d+)[^\r\n]*\r?\n(?:(?!RootTask id=).)*'+[regex]::Escape($component))
        if(!$block.Success){Stop-ResumeValidation 'Device.Selection' 'MuMu app root task/display not found.'}
        $rootTask=$block.Groups[1].Value;$originalDisplay=$block.Groups[2].Value
        $moved=Invoke-DeviceAdb $Serial @('shell','am','display','move-stack',$rootTask,'0')
        Assert-AdbSuccess $moved 'Device.Resume' 'moving test game to the Home display'
    }

    try {
    for ($attempt = 1; $attempt -le 3; ++$attempt) {
        $clear = Invoke-DeviceAdb $Serial @('logcat','-c')
        Assert-AdbSuccess $clear 'Device.Connection' 'clearing logcat before resume attempt'
        # Retain a real pre-unload game-owned marker in the same log interval.
        $markerTimer=[Diagnostics.Stopwatch]::StartNew()
        do{
            $sample=Invoke-DeviceAdb $Serial @('logcat','-d','--pid',$beforePid)
            if($sample.Output -match '"stage":"Sandbox.MarkerEntity"'){break}
            Start-Sleep -Milliseconds 100
        }while($markerTimer.Elapsed.TotalSeconds -lt 3)
        Invoke-BackgroundStep $Serial $attempt
        $resumeTimer = [Diagnostics.Stopwatch]::StartNew()
        $resume = Invoke-DeviceAdb $Serial @('shell','am','start','-W','-n',$component)
        Assert-AdbSuccess $resume 'Device.Resume' 'returning to Sandbox'
        $afterPid = Get-CurrentPid $Serial
        Assert-SameProcess $beforePid $afterPid

        $logText = ''
        $evaluation = $null
        $logEvents = @()
        do {
            $currentPid = Get-CurrentPid $Serial
            Assert-SameProcess $beforePid $currentPid
            $log = Invoke-DeviceAdb $Serial @('logcat','-d','-v','threadtime')
            Assert-AdbSuccess $log 'Device.Connection' 'collecting surface-resume log'
            $logText = $log.Output
            if ($logText -match '(?im)FATAL EXCEPTION|AndroidRuntime.*FATAL|Fatal signal|SIGSEGV|ANR in|JetEngineLifecycle .*"outcome":"failure"') {
                $saved = Save-ResumeLog $Serial $logText $attempt
                Stop-ResumeValidation 'Device.Resume' `
                    "fatal/failing lifecycle log during resume; preserved log: $saved"
            }
            $logEvents = @(ConvertFrom-Logcat $logText)
            $evaluation = Assert-SurfaceRecreation $logEvents `
                ([uint64]$beforePid) $beforeRecord ([int]$resumeTimer.ElapsedMilliseconds)
            if ($evaluation.Status -eq 'Passed') {
                # The first present can precede the next tick-cadenced game
                # marker. Wait within the same deadline for both witnesses.
                $survival=Assert-MarkerSurvival $logEvents ([uint64]$beforePid) $evaluation.SurfaceGeneration
                if($survival.Status -eq 'Passed'){break}
            }
            if ($resumeTimer.Elapsed.TotalSeconds -lt $ResumeTimeoutSeconds) {
                Start-Sleep -Milliseconds 250
            }
        } while ($resumeTimer.Elapsed.TotalSeconds -lt $ResumeTimeoutSeconds)
        $resumeTimer.Stop()

        $preservedLogs += Save-ResumeLog $Serial $logText $attempt
        if ($evaluation.Status -eq 'Passed') {
            # The surface was genuinely recreated; now assert the game-owned
            # state that had to survive it (feature 005, FR-018 / SC-003).
            $markerEvaluation = Assert-MarkerSurvival $logEvents ([uint64]$beforePid) `
                $evaluation.SurfaceGeneration
            if ($markerEvaluation.Status -ne 'Passed') {
                return [pscustomobject]@{
                    Status = 'Inconclusive'
                    Serial = $Serial
                    Pid = $beforePid
                    Reason = "surface recreation passed but entity survival was not measured: $($markerEvaluation.Reason)"
                    EvidenceLogs = $preservedLogs
                    ManualTriangleConfirmationRequired = $true
                }
            }
            if($CapturePath){
                $capture=[IO.Path]::GetFullPath($CapturePath)
                New-Item -ItemType Directory -Force (Split-Path -Parent $capture)|Out-Null
                $remote='/data/local/tmp/jetengine-surface-'+[guid]::NewGuid().ToString('N')+'.png'
                try{
                    $shot=Invoke-DeviceAdb $Serial @('shell','screencap','-p',$remote)
                    Assert-AdbSuccess $shot 'Device.Capture' 'capturing the recreated surface'
                    $pull=Invoke-DeviceAdb $Serial @('pull',$remote,$capture)
                    Assert-AdbSuccess $pull 'Device.Capture' 'saving the recreated-surface capture'
                }finally{
                    if($remote -notmatch '^/data/local/tmp/jetengine-surface-[a-f0-9]{32}\.png$'){throw 'Invalid capture cleanup path.'}
                    $cleanup=Invoke-DeviceAdb $Serial @('shell','rm',$remote)
                    Assert-AdbSuccess $cleanup 'Device.Capture' 'removing the owned capture'
                }
            }
            return [pscustomobject]@{
                Status = 'Passed'
                Serial = $Serial
                Pid = $beforePid
                Attempt = $attempt
                SessionGeneration = $evaluation.SessionGeneration
                PreviousSurfaceGeneration = $evaluation.PreviousSurfaceGeneration
                SurfaceGeneration = $evaluation.SurfaceGeneration
                WorldId = $evaluation.WorldId
                ResumeMilliseconds = $evaluation.ResumeMilliseconds
                MarkerEntity = $markerEvaluation.Entity
                MarkerSamples = $markerEvaluation.Samples
                MarkerSamplesBeforeReload = $markerEvaluation.SamplesBefore
                MarkerSamplesAfterReload = $markerEvaluation.SamplesAfter
                EvidenceLog = $preservedLogs[-1]
                CapturePath = $CapturePath
                ManualTriangleConfirmationRequired = $true
            }
        }
        if ($evaluation.Status -eq 'Pending') {
            Stop-ResumeValidation 'Device.Resume' `
                "$($evaluation.Reason); preserved log: $($preservedLogs[-1])"
        }
        $latestPresentation = @(Get-LifecycleEvents $logEvents | Where-Object {
            $_.Pid -eq [uint64]$beforePid -and
            $_.Stage -eq 'presentation.first' -and $_.Outcome -eq 'success'
        } | Select-Object -Last 1)
        if ($latestPresentation.Count) {
            if ($latestPresentation[0].SessionGeneration -ne $beforeRecord.SessionGeneration -or
                $latestPresentation[0].WorldId -ne $beforeRecord.WorldId -or
                $latestPresentation[0].SurfaceGeneration -lt $beforeRecord.SurfaceGeneration) {
                Stop-ResumeValidation 'Device.Resume' `
                    'session/world changed or surface generation regressed during bounded escalation.'
            }
            $beforeRecord = $latestPresentation[0]
        }
    }
    } finally {
        if($null -ne $originalDisplay -and $originalDisplay -ne '0'){
            $restore=Invoke-DeviceAdb $Serial @('shell','am','display','move-stack',$rootTask,$originalDisplay)
            if($restore.ExitCode -ne 0 -and $restore.Output -match 'Unknown displayId='){
                # MuMu can destroy its now-empty virtual display while Home is
                # active. Close only our test task; the next normal app launch
                # lets MuMu allocate its own display again. Do not create a
                # replacement platform display or leave the moved app behind.
                $stopped=Invoke-DeviceAdb $Serial @('shell','am','force-stop',$applicationId)
                Assert-AdbSuccess $stopped 'Device.Resume' 'closing test task after MuMu removed its display'
                Write-Warning "MuMu removed original display $originalDisplay; test app stopped after evidence capture."
            }else{Assert-AdbSuccess $restore 'Device.Resume' 'restoring MuMu app display'}
        }
    }
    return [pscustomobject]@{
        Status = 'Inconclusive'
        Serial = $Serial
        Pid = $beforePid
        Reason = 'No bounded attempt observed exact Platform.Android / term window followed by canonical SurfaceRecreated records.'
        EvidenceLogs = $preservedLogs
        ManualTriangleConfirmationRequired = $true
    }
}

function New-LogLine([int]$Index, [int]$ProcessId, [string]$Tag, [string]$Message) {
    return ('08-03 12:00:{0:00}.000 {1,5} {1,5} I {2}: {3}' -f $Index,$ProcessId,$Tag,$Message)
}

function New-LifecycleJson([string]$Stage, [string]$Reason, [string]$Outcome,
                           [uint64]$Session, [uint64]$Surface, [uint64]$World,
                           [uint64]$WorldGeneration = 5) {
    return $lifecyclePrefix + ('{{"schema":1,"stage":"{0}","reason":"{1}","outcome":"{2}","sessionGeneration":{3},"surfaceGeneration":{4},"worldId":{5},"worldGeneration":{6}}}' `
        -f $Stage,$Reason,$Outcome,$Session,$Surface,$World,$WorldGeneration)
}

function New-MarkerJson([uint64]$Surface, [string]$Payload, [uint64]$Session = 1,
                        [uint64]$WorldGeneration = 5) {
    return $markerPrefix + ('{{"schema":1,"stage":"Sandbox.MarkerEntity","phase":"Tick","sessionGeneration":{0},"surfaceGeneration":{1},"worldGeneration":{2},"message":"{3}"}}' `
        -f $Session,$Surface,$WorldGeneration,$Payload)
}

function Assert-ExpectedFailure([scriptblock]$Action) {
    $failed = $false
    try { & $Action | Out-Null }
    catch { $failed = $_.Exception.Message -match '^\[Device\.Resume\]' }
    if (-not $failed) { throw 'Expected Device.Resume failure was not observed.' }
}

function Invoke-SelfTests {
    $processId = 321
    $binding = New-LogLine 1 $processId 'JetEngine' (New-LifecycleJson 'input.bindings' 'resolved=18;expected=18' 'success' 1 0 99)
    if (@(Get-LifecycleEvents @(ConvertFrom-Logcat $binding)).Count -ne 1) {
        throw 'Current production input.bindings lifecycle record must be accepted.'
    }
    $badBinding = New-LogLine 1 $processId 'JetEngine' (New-LifecycleJson 'input.bindings' 'resolved=0;expected=18' 'success' 1 0 99)
    Assert-ExpectedFailure { Get-LifecycleEvents @(ConvertFrom-Logcat $badBinding) }
    $beforeEvent = [pscustomobject]@{
        Index=1; Pid=[int64]$processId; Stage='presentation.first'; Reason='InitialLoad'; Outcome='success';
        SessionGeneration=[uint64]1; SurfaceGeneration=[uint64]7; WorldId=[uint64]99; WorldGeneration=[uint64]5
    }
    $lines = @(
        (New-LogLine 1 $processId 'Platform.Android' 'term window'),
        (New-LogLine 2 $processId 'JetEngine' (New-LifecycleJson 'surface.unload' 'SurfaceRecreated' 'success' 1 7 99)),
        (New-LogLine 3 $processId 'JetEngine' (New-LifecycleJson 'surface.clear' 'SurfaceRecreated' 'success' 1 7 99)),
        (New-LogLine 4 $processId 'JetEngine' (New-LifecycleJson 'surface.bind' 'SurfaceRecreated' 'success' 1 7 99)),
        (New-LogLine 5 $processId 'JetEngine' (New-LifecycleJson 'surface.load' 'SurfaceRecreated' 'success' 1 8 99)),
        (New-LogLine 6 $processId 'JetEngine' (New-LifecycleJson 'presentation.first' 'SurfaceRecreated' 'success' 1 8 99))
    )
    $events = @(ConvertFrom-Logcat ($lines -join "`n"))
    $result = Assert-SurfaceRecreation $events $processId $beforeEvent 400
    if ($result.Status -ne 'Passed' -or $result.SurfaceGeneration -ne 8) {
        throw 'canonical SurfaceRecreated validation failed.'
    }
    Assert-ExpectedFailure {
        Assert-SurfaceRecreation $events $processId $beforeEvent `
            (($ResumeTimeoutSeconds * 1000) + 1)
    }
    $withoutMarker = @($events | Where-Object { $_.Tag -ne 'Platform.Android' })
    if ((Assert-SurfaceRecreation $withoutMarker $processId $beforeEvent 400).Status -ne 'Inconclusive') {
        throw 'missing callback marker must be Inconclusive.'
    }
    Assert-ExpectedFailure { Assert-SameProcess '321' '322' }

    $badVocabulary = New-LogLine 1 $processId 'JetEngine' `
        ($lifecyclePrefix + '{"schema":1,"stage":"surface.magic","reason":"SurfaceRecreated","outcome":"success","sessionGeneration":1,"surfaceGeneration":7,"worldId":99,"worldGeneration":5}')
    Assert-ExpectedFailure { Get-LifecycleEvents @(ConvertFrom-Logcat $badVocabulary) }
    $badOutcome = New-LogLine 1 $processId 'JetEngine' `
        ($lifecyclePrefix + '{"schema":1,"stage":"surface.load","reason":"SurfaceRecreated","outcome":"begin","sessionGeneration":1,"surfaceGeneration":7,"worldId":99,"worldGeneration":5}')
    Assert-ExpectedFailure { Get-LifecycleEvents @(ConvertFrom-Logcat $badOutcome) }
    $badSchema = New-LogLine 1 $processId 'JetEngine' `
        ($lifecyclePrefix + '{"schema":2,"stage":"surface.load","reason":"SurfaceRecreated","outcome":"success","sessionGeneration":1,"surfaceGeneration":7,"worldId":99,"worldGeneration":5}')
    Assert-ExpectedFailure { Get-LifecycleEvents @(ConvertFrom-Logcat $badSchema) }

    $wrongOrder = @($lines)
    $wrongOrder[2] = New-LogLine 3 $processId 'JetEngine' `
        (New-LifecycleJson 'surface.bind' 'SurfaceRecreated' 'success' 1 7 99)
    Assert-ExpectedFailure { Assert-SurfaceRecreation @(ConvertFrom-Logcat ($wrongOrder -join "`n")) `
        $processId $beforeEvent 400 }

    $earlyPresentation = @($lines[0..1]) + @(
        (New-LogLine 3 $processId 'JetEngine' (New-LifecycleJson 'presentation.first' 'Resize' 'success' 1 7 99))) +
        @($lines[2..5])
    Assert-ExpectedFailure { Assert-SurfaceRecreation @(ConvertFrom-Logcat ($earlyPresentation -join "`n")) `
        $processId $beforeEvent 400 }

    $changedWorld = @($lines)
    $changedWorld[4] = New-LogLine 5 $processId 'JetEngine' `
        (New-LifecycleJson 'surface.load' 'SurfaceRecreated' 'success' 1 8 100)
    Assert-ExpectedFailure { Assert-SurfaceRecreation @(ConvertFrom-Logcat ($changedWorld -join "`n")) `
        $processId $beforeEvent 400 }

    $changedWorldGeneration = @($lines)
    $changedWorldGeneration[4] = New-LogLine 5 $processId 'JetEngine' `
        (New-LifecycleJson 'surface.load' 'SurfaceRecreated' 'success' 1 8 99 6)
    Assert-ExpectedFailure { Assert-SurfaceRecreation @(ConvertFrom-Logcat ($changedWorldGeneration -join "`n")) `
        $processId $beforeEvent 400 }

    $doubleAdvance = @($lines)
    $doubleAdvance[4] = New-LogLine 5 $processId 'JetEngine' `
        (New-LifecycleJson 'surface.load' 'SurfaceRecreated' 'success' 1 9 99)
    $doubleAdvance[5] = New-LogLine 6 $processId 'JetEngine' `
        (New-LifecycleJson 'presentation.first' 'SurfaceRecreated' 'success' 1 9 99)
    Assert-ExpectedFailure { Assert-SurfaceRecreation @(ConvertFrom-Logcat ($doubleAdvance -join "`n")) `
        $processId $beforeEvent 400 }

    $shutdownDuring = @($lines[0..2]) + @(
        (New-LogLine 4 $processId 'JetEngine' (New-LifecycleJson 'session.shutdown' 'Shutdown' 'success' 1 7 99))) +
        @($lines[3..5])
    Assert-ExpectedFailure { Assert-SurfaceRecreation @(ConvertFrom-Logcat ($shutdownDuring -join "`n")) `
        $processId $beforeEvent 400 }

    $shutdownLines = @(
        (New-LogLine 1 $processId 'JetEngine' (New-LifecycleJson 'surface.unload' 'Shutdown' 'success' 1 8 99)),
        (New-LogLine 2 $processId 'JetEngine' (New-LifecycleJson 'surface.clear' 'Shutdown' 'success' 1 8 99)),
        (New-LogLine 3 $processId 'JetEngine' (New-LifecycleJson 'session.shutdown' 'Shutdown' 'success' 1 8 99))
    )
    [void](Assert-FinalShutdown @(Get-LifecycleEvents @(ConvertFrom-Logcat ($shutdownLines -join "`n"))))
    $duplicateShutdown = $shutdownLines + @(
        (New-LogLine 4 $processId 'JetEngine' (New-LifecycleJson 'session.shutdown' 'Shutdown' 'success' 1 8 99)))
    Assert-ExpectedFailure { Assert-FinalShutdown @(Get-LifecycleEvents `
        @(ConvertFrom-Logcat ($duplicateShutdown -join "`n"))) }
    $workAfterShutdown = $shutdownLines + @(
        (New-LogLine 4 $processId 'JetEngine' (New-LifecycleJson 'surface.bind' 'SurfaceRecreated' 'success' 1 8 99)))
    Assert-ExpectedFailure { Assert-FinalShutdown @(Get-LifecycleEvents `
        @(ConvertFrom-Logcat ($workAfterShutdown -join "`n"))) }

    # --- Feature 005 marker survival (positive and negative) ---
    $markerPayload = ('worldId=99;entityWorld=99;entityIndex=0;entityGeneration=1;alive=1;' +
        'tx=2.500000;ty=-3.250000;tz=4.750000;rx=0.000000;ry=0.000000;rz=0.186403;rw=0.982473;' +
        'sx=2.000000;sy=3.000000;sz=0.500000;w30=2.500000;w31=-3.250000;w32=4.750000')
    $markerLines = @(
        (New-LogLine 1 $processId 'JetEngine' (New-MarkerJson 7 $markerPayload)),
        (New-LogLine 2 $processId 'JetEngine' (New-MarkerJson 8 $markerPayload))
    )
    $markerEvents = @(ConvertFrom-Logcat ($markerLines -join "`n"))
    $markerResult = Assert-MarkerSurvival $markerEvents $processId 8
    if ($markerResult.Status -ne 'Passed' -or $markerResult.Entity -ne '99:0:1' -or
        $markerResult.SamplesBefore -ne 1 -or $markerResult.SamplesAfter -ne 1) {
        throw 'canonical marker-survival validation failed.'
    }

    # A marker seen only on one side of the reload measures nothing.
    $oneSided = @(ConvertFrom-Logcat ((@($markerLines[0])) -join "`n"))
    if ((Assert-MarkerSurvival $oneSided $processId 8).Status -ne 'Inconclusive') {
        throw 'a marker that does not bracket the reload must be Inconclusive.'
    }
    if ((Assert-MarkerSurvival @() $processId 8).Status -ne 'Inconclusive') {
        throw 'absent markers must be Inconclusive.'
    }

    # A changed placement across the reload is the exact failure US4 exists to catch.
    $changedPlacement = @($markerLines[0],
        (New-LogLine 2 $processId 'JetEngine' (New-MarkerJson 8 ($markerPayload -replace 'tx=2\.500000', 'tx=0.000000'))))
    Assert-ExpectedFailure { Assert-MarkerSurvival `
        @(ConvertFrom-Logcat ($changedPlacement -join "`n")) $processId 8 }

    # A reissued identity (slot reused) is a different entity, not a survivor.
    $changedIdentity = @($markerLines[0],
        (New-LogLine 2 $processId 'JetEngine' (New-MarkerJson 8 ($markerPayload -replace 'entityGeneration=1', 'entityGeneration=2'))))
    Assert-ExpectedFailure { Assert-MarkerSurvival `
        @(ConvertFrom-Logcat ($changedIdentity -join "`n")) $processId 8 }

    $notAlive = @(
        (New-LogLine 1 $processId 'JetEngine' (New-MarkerJson 7 ($markerPayload -replace 'alive=1', 'alive=0'))),
        (New-LogLine 2 $processId 'JetEngine' (New-MarkerJson 8 ($markerPayload -replace 'alive=1', 'alive=0')))
    )
    Assert-ExpectedFailure { Assert-MarkerSurvival `
        @(ConvertFrom-Logcat ($notAlive -join "`n")) $processId 8 }

    # A world tag that does not derive from the issuing WorldId means the
    # identity is not the one that World handed out.
    $wrongTag = @(
        (New-LogLine 1 $processId 'JetEngine' (New-MarkerJson 7 ($markerPayload -replace 'entityWorld=99', 'entityWorld=98'))),
        (New-LogLine 2 $processId 'JetEngine' (New-MarkerJson 8 ($markerPayload -replace 'entityWorld=99', 'entityWorld=98')))
    )
    Assert-ExpectedFailure { Assert-MarkerSurvival `
        @(ConvertFrom-Logcat ($wrongTag -join "`n")) $processId 8 }

    $badMarkerSchema = New-LogLine 1 $processId 'JetEngine' `
        ($markerPrefix + '{"schema":2,"stage":"Sandbox.MarkerEntity","phase":"Tick","sessionGeneration":1,"surfaceGeneration":7,"worldGeneration":5,"message":"' + $markerPayload + '"}')
    Assert-ExpectedFailure { Get-MarkerEvents @(ConvertFrom-Logcat $badMarkerSchema) }

    $incompletePayload = New-LogLine 1 $processId 'JetEngine' (New-MarkerJson 7 'worldId=99;alive=1')
    Assert-ExpectedFailure { Get-MarkerEvents @(ConvertFrom-Logcat $incompletePayload) }

    # The two log vocabularies must stay independent: a marker line must not be
    # parsed as a lifecycle record (its stage is not in that closed set).
    if (@(Get-LifecycleEvents $markerEvents).Count -ne 0) {
        throw 'marker records must not be parsed as lifecycle records.'
    }

    Write-Host 'Android surface-resume lifecycle positive/negative self-tests passed.' -ForegroundColor Green
    Write-Host 'Android marker-entity survival positive/negative self-tests passed.' -ForegroundColor Green
}

if ($RunSelfTests) {
    Invoke-SelfTests
    return
}

$surfaceResult = Invoke-SurfaceResume $DeviceSerial
$surfaceResult | Format-List
$json = $surfaceResult | ConvertTo-Json -Compress -Depth 5
Write-Output "SurfaceResumeResult $json"
if ($surfaceResult.Status -eq 'Inconclusive') {
    Write-Error $surfaceResult.Reason -ErrorAction Continue
    exit 2
}
Write-Host 'Android same-process surface recreation passed; manual triangle confirmation remains required.' -ForegroundColor Green
