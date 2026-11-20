# Feature 015 — Mesh & Model Composition Evidence Schema and Assessor (distinct from Feature 014 ComponentEvidence)
. (Join-Path $PSScriptRoot '../Validation/ValidationEvidence.ps1')
. (Join-Path $PSScriptRoot 'ContentBudgetEvidence.ps1')

function New-MeshModelOutput([string]$Root, [string]$Path, [string]$Prefix) {
    if (-not $Path) {
        $Path = Join-Path $Root ("Saved/Validation/015/us6/$Prefix-" + [guid]::NewGuid().ToString('N'))
    }
    $full = [IO.Path]::GetFullPath($Path)
    $repo = [IO.Path]::GetFullPath($Root).TrimEnd('\', '/')
    if (-not $full.StartsWith($repo + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase) -or
        $full.Substring($repo.Length + 1) -notmatch '^(Saved|Intermediate|DerivedData)[\\/]') {
        throw '[MeshModel.Output] ignored repository output required.'
    }
    if (Test-Path -LiteralPath (Join-Path $full 'report.json')) {
        throw '[MeshModel.Output] existing receipt is immutable.'
    }
    New-Item -ItemType Directory -Force -Path $full | Out-Null
    return $full
}

function Read-MeshModelLog([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return '' }
    $stream = [IO.File]::Open($Path, 'Open', 'Read', 'ReadWrite')
    $reader = [IO.StreamReader]::new($stream)
    try { $reader.ReadToEnd() } finally { $reader.Dispose() }
}

function Write-MeshModelJson([string]$Path, $Value) {
    $stream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::Read)
    $writer = [IO.StreamWriter]::new($stream, [Text.UTF8Encoding]::new($false))
    try { $writer.Write(($Value | ConvertTo-Json -Depth 24)) } finally { $writer.Dispose() }
}

function Get-MeshModelFields([string]$Message) {
    $fields = @{}
    foreach ($part in $Message.Split(';')) {
        if ($part -notmatch '^([A-Za-z][A-Za-z0-9_]*)=(.*)$' -or $fields.ContainsKey($Matches[1])) {
            throw "[MeshModel.Evidence.Shape] malformed or duplicate field in '$Message'."
        }
        $fields[$Matches[1]] = $Matches[2]
    }
    return $fields
}

function Get-MeshModelNumber($Fields, [string]$Name, [uint64]$Maximum = [uint64]::MaxValue) {
    [uint64]$value = 0
    if (-not $Fields.ContainsKey($Name) -or $Fields[$Name] -notmatch '^(0|[1-9][0-9]*)$' -or
        -not [uint64]::TryParse($Fields[$Name], [ref]$value) -or $value -gt $Maximum) {
        throw "[MeshModel.Evidence.Number] invalid or out-of-range '$Name'."
    }
    return $value
}

function Get-MeshModelGameEvents([string]$Text) {
    $rawMatches = [regex]::Matches($Text, 'JetEngineGameDiagnostic (\{(?:[^{}"\r\n]|"(?:\\.|[^"\\])*")*\})')
    $events = @()
    if ($rawMatches.Count) {
        if ($rawMatches.Count -ne [regex]::Matches($Text, 'JetEngineGameDiagnostic ').Count) {
            throw '[MeshModel.Evidence.LogLoss] incomplete or truncated JetEngineGameDiagnostic record.'
        }
        foreach ($match in $rawMatches) {
            try {
                $obj = $match.Groups[1].Value | ConvertFrom-Json
            } catch {
                throw '[MeshModel.Evidence.Json] malformed JetEngineGameDiagnostic JSON.'
            }
            if ($obj.schema -ne 1 -or -not $obj.stage -or $null -eq $obj.message) {
                throw '[MeshModel.Evidence.Json] missing diagnostic schema/stage/message.'
            }
            $events += @{
                Stage = [string]$obj.stage
                Message = [string]$obj.message
                Session = $obj.sessionGeneration
                World = $obj.worldGeneration
                Surface = $obj.surfaceGeneration
                Sequence = $obj.sequence
                Index = $match.Index
            }
        }
        return $events
    }
    foreach ($match in [regex]::Matches($Text, 'JetEngineInputConsumer ([^\r\n]*);stage=([^;\r\n]+)')) {
        $events += @{
            Stage = [string]$match.Groups[2].Value
            Message = [string]$match.Groups[1].Value
            Session = $null
            World = $null
            Surface = $null
            Sequence = $null
            Index = $match.Index
        }
    }
    return $events
}

function Assert-MeshModelDiagnosticIntegrity($Events, $LifecycleExport = $null) {
    $utf8 = [Text.UTF8Encoding]::new($false, $true)
    $groups = @{}; $lastSerial = @{}; $seenSeq = @{}
    foreach ($ev in $Events) {
        if ($ev.Stage -in @('Component.Loss', 'Probe.ContextLoss', 'MeshModel.Loss')) {
            throw "[MeshModel.Evidence.LogLoss] diagnostic loss event observed ($($ev.Stage))."
        }
        if ($ev.Stage -notin @('Component.Part', 'Probe.ContextPart')) { continue }
        $msg = [string]$ev.Message
        if ($utf8.GetByteCount($ev.Stage) -gt 31 -or $utf8.GetByteCount($msg) -gt 95 -or
            $msg -cnotmatch '\Ag=([0-9a-f]{1,16}):([0-9a-f]{1,16});p=(0|[1-9][0-9]*)/([1-9][0-9]*);([\s\S]*)\z') {
            throw '[MeshModel.Evidence.Parts] malformed or oversized diagnostic part.'
        }
        $domain = [Convert]::ToUInt64($Matches[1], 16)
        $serial = [Convert]::ToUInt64($Matches[2], 16)
        $index = [int]$Matches[3]; $count = [int]$Matches[4]; $payload = $Matches[5]
        $limit = if ($ev.Stage -eq 'Component.Part') { 16 } else { 12 }
        if (-not $domain -or -not $serial -or $serial -eq [uint64]::MaxValue -or $count -gt $limit -or $index -ge $count -or
            $utf8.GetByteCount($payload) -gt 48 -or ($utf8.GetByteCount($msg) - $utf8.GetByteCount($payload)) -gt 47) {
            throw '[MeshModel.Evidence.Parts] invalid part header bounds or cap exceeded.'
        }
        if ($null -ne $ev.Sequence) {
            $seqKey = "$($ev.Session):$($ev.Sequence)"
            $sig = "$($ev.Stage)|$msg|$($ev.Session)|$($ev.World)|$($ev.Surface)"
            if ($seenSeq.ContainsKey($seqKey)) {
                if ($seenSeq[$seqKey] -cne $sig) { throw '[MeshModel.Evidence.Conflict] conflicting duplicate diagnostic sequence.' }
                continue
            }
            $seenSeq[$seqKey] = $sig
        }
        $scope = "$($ev.Stage):$domain"; $key = "$scope`:$serial"
        if (-not $groups.ContainsKey($key)) {
            if ($index -ne 0 -or ($lastSerial.ContainsKey($scope) -and $serial -le $lastSerial[$scope])) {
                throw '[MeshModel.Evidence.Serial] non-monotonic or partial diagnostic group serial.'
            }
            $lastSerial[$scope] = $serial
            $groups[$key] = @{ Count = $count; Parts = @{}; Session = $ev.Session; World = $ev.World; Surface = $ev.Surface }
        }
        $g = $groups[$key]
        if ($g.Count -ne $count -or $g.Parts.ContainsKey($index) -or $index -ne $g.Parts.Count -or
            $g.Session -ne $ev.Session -or $g.World -ne $ev.World -or $g.Surface -ne $ev.Surface) {
            throw '[MeshModel.Evidence.Conflict] duplicate, out-of-order, or mixed-scope diagnostic part.'
        }
        $g.Parts[$index] = $payload
    }
    foreach ($g in $groups.Values) {
        if ($g.Parts.Count -ne $g.Count) {
            throw '[MeshModel.Evidence.LogLoss] incomplete multi-part diagnostic group.'
        }
    }
    if ($LifecycleExport) {
        if ($null -eq $LifecycleExport.diagnosticsInconclusive -or $LifecycleExport.diagnosticsInconclusive -ne $false -or
            $null -eq $LifecycleExport.criticalDropped -or $LifecycleExport.criticalDropped -ne 0 -or
            -not $LifecycleExport.coreRetention -or
            $null -eq $LifecycleExport.coreRetention.criticalDropped -or $LifecycleExport.coreRetention.criticalDropped -ne 0 -or
            $null -eq $LifecycleExport.coreRetention.criticalTruncated -or $LifecycleExport.coreRetention.criticalTruncated -ne 0) {
            throw "[MeshModel.Evidence.LogLoss] critical diagnostic retention or export loss (inconclusive=$($LifecycleExport.diagnosticsInconclusive);critical=$($LifecycleExport.criticalDropped))."
        }
    }
}

function Assert-MeshModelShutdown([string]$Text, $Export = $null) {
    $events = @([regex]::Matches($Text, 'JetEngineLifecycle (\{(?:[^{}"\r\n]|"(?:\\.|[^"\\])*")*\})') | ForEach-Object { $_.Groups[1].Value | ConvertFrom-Json })
    $init = @($events | Where-Object { $_.stage -ceq 'session.init' -and $_.outcome -ceq 'success' })
    $shut = @($events | Where-Object { $_.stage -ceq 'session.shutdown' -and $_.outcome -ceq 'success' })
    if ($init.Count -lt 1 -or $shut.Count -lt 1 -or -not $init[0].sessionGeneration -or $shut[-1].sessionGeneration -ne $init[0].sessionGeneration) {
        throw '[MeshModel.Shutdown] missing initialized session or matching certified session.shutdown.'
    }
    $surfLoads = @($events | Where-Object { $_.stage -ceq 'surface.load' -and $_.reason -ceq 'RenderTargetChange' -and $_.outcome -ceq 'success' })
    if ($surfLoads.Count -lt 1) {
        throw '[MeshModel.Surface] expected at least one RenderTargetChange surface.load witness.'
    }
    if ($Export) {
        $ni = @($Export.events | Where-Object { $_.stage -ceq 'Initialize' -and $_.outcome -ceq 'Success' })
        $ns = @($Export.events | Where-Object { $_.stage -ceq 'FinalizeShutdown' -and $_.outcome -ceq 'Success' })
        if ($ni.Count -lt 1 -or $ns.Count -lt 1 -or $ni[0].sessionGeneration -ne $init[0].sessionGeneration) {
            throw '[MeshModel.Shutdown] missing or mismatched native FinalizeShutdown export certificate.'
        }
    }
}

function Assert-MeshModelDeviceSelection([string]$Serial, [string]$Kind, [int]$Port, $Facts = $null) {
    if ($Serial -cnotmatch '^[A-Za-z0-9_.:-]+$' -or $Kind -notin @('MuMu', 'NativeArm64') -or $Port -lt 1 -or $Port -gt 65535) {
        throw '[MeshModel.Device] explicit DeviceSerial, DeviceKind (MuMu|NativeArm64), and AdbServerPort required.'
    }
    if ($Facts) {
        if ($Facts.Abis -notmatch '(?:^|,)arm64-v8a(?:,|$)' -or $Facts.Api -notmatch '^[0-9]+$' -or [int]$Facts.Api -lt 31 -or
            ($Kind -eq 'NativeArm64' -and ($Facts.Abis -notmatch '^arm64-v8a(?:,|$)' -or $Facts.Kernel -cne 'aarch64' -or $Facts.NativeBridge -notin @('', '0')))) {
            throw '[MeshModel.Device] observed device ABI/API/kernel/bridge does not match declared DeviceKind.'
        }
    }
}

function Assert-MeshModelManifest($Manifest, [string]$Project, [string]$Platform, [string[]]$RequiredRoots) {
    if (-not $Manifest -or $Manifest.SchemaVersion -ne 2 -or $Manifest.Profile -cne "LevelStreaming-$Platform" -or
        ($Manifest.PSObject.Properties.Name -contains 'WorldRoots')) {
        throw "[MeshModel.Package] LevelStreaming-$Platform schema-2 manifest required."
    }
    $assets = @($Manifest.Assets)
    if ($assets.Count -lt 1 -or $assets.Count -gt 64) {
        throw "[MeshModel.Package] manifest catalog count $($assets.Count) outside 1..64."
    }
    $kind6 = @($assets | Where-Object { [int]$_.Kind -eq 6 })
    if ($kind6.Count -lt 1) {
        throw '[MeshModel.Package] missing cooked ModelDocument (Kind=6) assets.'
    }
    foreach ($rootId in $RequiredRoots) {
        if ($rootId -cnotmatch '^[0-9a-f-]{36}$' -or $rootId -notin @($Manifest.LevelRoots) -or
            @($assets | Where-Object { $_.Id -ceq $rootId -and [int]$_.Kind -eq 5 }).Count -ne 1) {
            throw "[MeshModel.Package] missing required Level root $rootId for $Project ($Platform)."
        }
    }
}

function Assert-MeshModelCapture([string]$CapturePath) {
    if (-not (Test-Path -LiteralPath $CapturePath -PathType Leaf)) {
        throw "[MeshModel.Visual] capture file missing: $CapturePath"
    }
    Add-Type -AssemblyName System.Drawing
    $img = [System.Drawing.Bitmap]::FromFile($CapturePath)
    try {
        if ($img.Width -lt 64 -or $img.Height -lt 64) {
            throw "[MeshModel.Visual] capture dimensions too small: $($img.Width)x$($img.Height)."
        }
        $nonBlack = 0
        $stepX = [Math]::Max(1, [int]($img.Width / 64))
        $stepY = [Math]::Max(1, [int]($img.Height / 64))
        for ($y = 0; $y -lt $img.Height; $y += $stepY) {
            for ($x = 0; $x -lt $img.Width; $x += $stepX) {
                $px = $img.GetPixel($x, $y)
                if ($px.R -gt 20 -or $px.G -gt 20 -or $px.B -gt 20) { ++$nonBlack }
            }
        }
        if ($nonBlack -lt 10) {
            throw "[MeshModel.Visual] captured image appears blank/unrendered (nonBlack=$nonBlack)."
        }
        return @{
            Path = [IO.Path]::GetFullPath($CapturePath)
            Hash = (Get-FileHash -LiteralPath $CapturePath -Algorithm SHA256).Hash
            Dimensions = "$($img.Width)x$($img.Height)"
            SampledNonBlackPixels = $nonBlack
            VisualStatus = 'Captured (Pending Manual Visual Inspection)'
        }
    } finally {
        $img.Dispose()
    }
}

function Assert-MeshModelEvidence(
    [string]$Text,
    [string]$Project,
    [string]$Platform,
    [string]$ProfileHash,
    $Manifest,
    $LifecycleExport = $null,
    [string]$Configuration = 'Debug'
) {
    if ($Configuration -ne 'Debug') {
        throw '[MeshModel.Probe.Configuration] Release builds must not certify Debug-only runtime probes.'
    }
    if ($Project -notin @('Sandbox', 'ContentValidation')) {
        throw "[MeshModel.Project] unsupported project '$Project'."
    }
    $expectedStage = if ($Project -eq 'Sandbox') { 'Sandbox.MeshModelProbe' } else { 'Validation.MeshModelProbe' }
    $lastNl = $Text.LastIndexOf("`n")
    if ($lastNl -ge 0) { $Text = $Text.Substring(0, $lastNl + 1) }

    $events = Get-MeshModelGameEvents $Text
    Assert-MeshModelDiagnosticIntegrity $events $LifecycleExport

    $probeEvents = @($events | Where-Object { $_.Stage -ceq $expectedStage })
    if (-not $probeEvents.Count) {
        throw "[MeshModel.Workload] no events found for stage '$expectedStage'."
    }

    $setup = $null; $baseline = $null; $visual = $null; $needSurface = $null; $surfaceOk = $null; $drainTarget = $null; $final = $null; $done = $null
    $cycles = [ordered]@{}
    $surfaces = @{}
    foreach ($lm in [regex]::Matches($Text, 'JetEngineLifecycle (\{(?:[^{}"\r\n]|"(?:\\.|[^"\\])*")*\})')) {
        try {
            $le = $lm.Groups[1].Value | ConvertFrom-Json
            if ($null -ne $le.surfaceGeneration -and [uint64]$le.surfaceGeneration -gt 0) {
                $surfaces[[string]$le.surfaceGeneration] = $true
            }
        } catch {}
    }
    if ($LifecycleExport) {
        foreach ($expEv in @($LifecycleExport.events) + @($LifecycleExport.coreCritical)) {
            if ($expEv -and $null -ne $expEv.surfaceGeneration -and [uint64]$expEv.surfaceGeneration -gt 0) {
                $surfaces[[string]$expEv.surfaceGeneration] = $true
            }
        }
    }
    foreach ($ev in $probeEvents) {
        $f = Get-MeshModelFields ([string]$ev.Message)
        if ($null -ne $ev.Surface) { $surfaces[[string]$ev.Surface] = $true }
        switch ($f.event) {
            'main_setup' { $setup = $f }
            'baseline' {
                if ($baseline -or $cycles.Count -gt 0) { throw '[MeshModel.Baseline] baseline must be frozen once before cycle 0.' }
                $baseline = $f
            }
            'visual_ready' { $visual = $f }
            'need_surface' { $needSurface = $f }
            'surface_ok' { $surfaceOk = $f }
            'drain_target' { $drainTarget = $f }
            'final' { $final = $f }
            'done' { $done = $f }
            'cycle' {
                $n = Get-MeshModelNumber $f 'n' 99
                if ($cycles.Contains([string]$n)) {
                    throw "[MeshModel.Cycle] duplicate/conflicting cycle $n detected."
                }
                if ([int]$n -ne $cycles.Count) {
                    throw "[MeshModel.Cycle] out-of-order cycle $n (expected $($cycles.Count))."
                }
                if ((Get-MeshModelNumber $f 'instances') -ne 12) {
                    throw "[MeshModel.Workload] expected 12 instances in cycle $n."
                }
                if ((Get-MeshModelNumber $f 'plan') -ne 0 -or (Get-MeshModelNumber $f 'ret') -ne 0) {
                    throw "[MeshModel.Drain] unexplained plan/retiring GPU hold in cycle $n."
                }
                if ((Get-MeshModelNumber $f 'tup') -gt 64 -or (Get-MeshModelNumber $f 'clm') -gt 64) {
                    throw "[MeshModel.Cap] tuple or claim cap (>64) exceeded in cycle $n."
                }
                $cycles[[string]$n] = $f
            }
        }
    }

    if (-not $setup -or -not $baseline -or -not $visual -or -not $surfaceOk -or -not $drainTarget -or -not $final -or -not $done) {
        throw '[MeshModel.Workload] missing required probe lifecycle milestones (main_setup/baseline/visual_ready/surface_ok/drain_target/final/done).'
    }
    if ((Get-MeshModelNumber $setup 'total') -ne 6 -or (Get-MeshModelNumber $setup 'nodes') -lt 4) {
        throw '[MeshModel.Setup] Main setup must compose 6 instances with >=4 nodes.'
    }
    if ($cycles.Count -ne 100) {
        throw "[MeshModel.Workload] expected 100 ordered settled cycles; observed=$($cycles.Count)."
    }
    if ((Get-MeshModelNumber $visual 'instances') -ne 12 -or (Get-MeshModelNumber $visual 'unused') -ne 0) {
        throw '[MeshModel.Residency] visual_ready must have 12 instances and zero unused-slot residency.'
    }
    $baseComp = Get-MeshModelNumber $baseline 'comp'
    $endComp = Get-MeshModelNumber $final 'end'
    $finalBase = Get-MeshModelNumber $final 'base'
    if ($finalBase -ne $baseComp -or $endComp -ne $baseComp) {
        throw "[MeshModel.Survivors] baseline/end component mismatch without exclusion allowed (frozen=$baseComp;reportedBase=$finalBase;end=$endComp)."
    }
    if ((Get-MeshModelNumber $final 'plan') -ne 0 -or (Get-MeshModelNumber $final 'ret') -ne 0 -or (Get-MeshModelNumber $final 'unused') -ne 0) {
        throw '[MeshModel.Drain] final drain retained plan/retiring/unused residency.'
    }
    if ((Get-MeshModelNumber $done 'replays') -ne 0 -or (Get-MeshModelNumber $done 'cycles') -ne 100) {
        throw '[MeshModel.Hooks] post-Ready hook replay detected or final cycle count != 100.'
    }
    if ($surfaces.Count -lt 2) {
        throw "[MeshModel.Surface] expected >=2 surface generations across RenderTargetChange reload; count=$($surfaces.Count)."
    }

    $fence = [regex]::Match($Text, 'JetEngineGpuLifetimeProbe outcome=Success;[^\r\n]*nativePending=1;retained=1;discardResolved=1')
    $upload = [regex]::Match($Text, 'JetEngineGpuUploadProbe outcome=Success;[^\r\n]*partialPending=1;finalResident=1')
    if (-not $fence.Success -or -not $upload.Success) {
        throw '[MeshModel.GPU] missing native fence lifetime or upload progress probe witness.'
    }
    $memMatches = [regex]::Matches($Text, 'JetEngineLevelMemory ([^\r\n]+)')
    if (-not $memMatches.Count) {
        throw '[MeshModel.Memory] missing JetEngineLevelMemory samples.'
    }
    foreach ($mm in $memMatches) {
        $mf = Get-MeshModelFields $mm.Groups[1].Value
        $planCur = Get-MeshModelNumber $mf 'planCurrent'
        $planPeak = Get-MeshModelNumber $mf 'planPeak'
        $planRes = Get-MeshModelNumber $mf 'planReserved'
        $natReq = Get-MeshModelNumber $mf 'nativeRequested'
        $natRes = Get-MeshModelNumber $mf 'nativeReserved'
        $fwMeta = Get-MeshModelNumber $mf 'frameworkMetadata'
        if ($planCur -gt $planPeak -or $planPeak -gt $planRes -or $planRes -gt 4MB -or
            $natReq -gt $natRes -or $natRes -gt 8MB -or $fwMeta -gt 4MB) {
            throw '[MeshModel.Memory] aggregate memory ceiling exceeded.'
        }
    }
    $packetMatches = [regex]::Matches($Text, 'age_us=(\d+);backpressure=(\d+);bytes=(\d+)')
    if (-not $packetMatches.Count) {
        throw '[MeshModel.Packets] missing frame packet telemetry.'
    }
    foreach ($pm in $packetMatches) {
        if ([uint64]$pm.Groups[3].Value -gt 24MB) {
            throw '[MeshModel.Packets] frame packet exceeded 24 MiB limit.'
        }
    }
    $budget = Get-ContentBudgetEvidence $Text $Platform $ProfileHash

    Assert-MeshModelShutdown $Text $LifecycleExport
    $requiredRoots = if ($Project -eq 'Sandbox') {
        @('71b70d5a-30b8-49dc-bb48-97cc3c320401', '71b70d5a-30b8-49dc-bb48-97cc3c320402')
    } else {
        @('4f649258-f969-451e-96b9-e7b7f3120401', '4f649258-f969-451e-96b9-e7b7f3120402')
    }
    Assert-MeshModelManifest $Manifest $Project $Platform $requiredRoots

    return [pscustomobject]@{
        SchemaVersion = 1
        Protocol = 'MeshModelProduction'
        Status = 'Passed'
        Project = $Project
        Platform = $Platform
        Configuration = $Configuration
        Instances = 12
        NodesPerModel = 4
        Cycles = $cycles.Count
        BaselineComponents = $baseComp
        EndComponents = $endComp
        BaselineTuples = (Get-MeshModelNumber $baseline 'tup')
        SurfaceGenerations = @($surfaces.Keys)
        DrainTargetSubmitted = (Get-MeshModelNumber $drainTarget 'submitted')
        OwnerHookReplays = 0
        UnusedSlotResidency = 0
        Budget = $budget
        NativeFence = $fence.Value
        NativeUpload = $upload.Value
    }
}

function Test-MeshModelEvidence {
    $prof = 'A' * 64
    $manifest = [pscustomobject]@{
        SchemaVersion = 2
        Profile = 'LevelStreaming-Windows'
        LevelRoots = @('71b70d5a-30b8-49dc-bb48-97cc3c320401', '71b70d5a-30b8-49dc-bb48-97cc3c320402')
        Assets = @(
            @{ Id = '71b70d5a-30b8-49dc-bb48-97cc3c320401'; Kind = 5 },
            @{ Id = '71b70d5a-30b8-49dc-bb48-97cc3c320402'; Kind = 5 },
            @{ Id = '71b70d5a-30b8-49dc-bb48-97cc3c320101'; Kind = 6 }
        )
    }

    $lines = [Collections.Generic.List[string]]::new()
    $emitDiag = {
        param([string]$stage, [string]$msg, [int]$surf = 1, [int]$seq = 0)
        $json = @{ schema = 1; stage = $stage; message = $msg; sessionGeneration = 1; worldGeneration = 1; surfaceGeneration = $surf; sequence = $seq } | ConvertTo-Json -Compress
        $lines.Add("JetEngineGameDiagnostic $json")
    }
    $seq = 1
    & $emitDiag 'Sandbox.MeshModelProbe' 'event=main_setup;authored=4;runtime=2;total=6;nodes=4' 1 ($seq++)
    & $emitDiag 'Sandbox.MeshModelProbe' 'event=baseline;comp=28;m=3;mat=7;tex=7;tup=6;clm=6' 1 ($seq++)
    & $emitDiag 'Sandbox.MeshModelProbe' 'event=visual_ready;cycle=0;instances=12;m=3;mat=7;tup=8;unused=0' 1 ($seq++)
    for ($c = 0; $c -lt 100; ++$c) {
        $surf = if ($c -ge 50) { 2 } else { 1 }
        if ($c -eq 50) { & $emitDiag 'Sandbox.MeshModelProbe' 'event=surface_ok;n=50;g=2' 2 ($seq++) }
        & $emitDiag 'Sandbox.MeshModelProbe' "event=cycle;n=$c;instances=12;m=3;mat=7;tup=6;clm=6;plan=0;ret=0" $surf ($seq++)
    }
    & $emitDiag 'Sandbox.MeshModelProbe' 'event=drain_target;submitted=500' 2 ($seq++)
    & $emitDiag 'Sandbox.MeshModelProbe' 'event=final;cycles=100;instances=12;base=28;end=28;plan=0;ret=0;unused=0' 2 ($seq++)
    & $emitDiag 'Sandbox.MeshModelProbe' 'event=done;cycles=100;surface=2;replays=0' 2 ($seq++)
    $lines.Add('JetEngineGpuLifetimeProbe outcome=Success;epoch=1;allocationBytes=1024;submitted=500;completed=500;nativePending=1;retained=1;discardResolved=1')
    $lines.Add('JetEngineGpuUploadProbe outcome=Success;epoch=1;bufferBytes=4096;peakFrameBytes=1024;frameAllowance=4194304;frames=2;partialPending=1;finalResident=1')
    $lines.Add("JetEngineResources profile=$prof;cpuAllocated=1024;cpuAsset=512;cpuIo=256;cpuUpload=256;gpuAllocated=4096;gpuResident=4096;gpuUploading=0;gpuRetiring=0;gpuPeak=8192;uploadFrame=1024;pendingUploads=0;demands=4;cacheHits=2;cpuAssetPeak=1024;cpuIoPeak=512;cpuUploadPeak=512;gpuRetiringPeak=1024;submitted=500;completed=500;ioPending=0;ioPeak=1;assetPending=0")
    $lines.Add('JetEngineLevelMemory planCurrent=0;planPeak=4096;planReserved=4194304;nativeRequested=65536;nativeReserved=131072;frameworkMetadata=8192;retainedOwners=1;heldPackets=0')
    $lines.Add('age_us=120;backpressure=0;bytes=2048')
    $lines.Add('JetEngineLifecycle {"stage":"session.init","outcome":"success","sessionGeneration":1}')
    $lines.Add('JetEngineLifecycle {"stage":"surface.load","reason":"InitialLoad","outcome":"success","sessionGeneration":1,"surfaceGeneration":1}')
    $lines.Add('JetEngineLifecycle {"stage":"surface.load","reason":"RenderTargetChange","outcome":"success","sessionGeneration":1,"surfaceGeneration":2}')
    $lines.Add('JetEngineLifecycle {"stage":"session.shutdown","outcome":"success","sessionGeneration":1}')

    $goodText = $lines -join "`n"
    $goodExport = @{
        diagnosticsInconclusive = $false
        ordinaryDropped = 128
        criticalDropped = 0
        coreRetention = @{ criticalDropped = 0; criticalTruncated = 0 }
        events = @(
            @{ stage = 'Initialize'; outcome = 'Success'; sessionGeneration = 1 },
            @{ stage = 'FinalizeShutdown'; outcome = 'Success'; sessionGeneration = 1 }
        )
    }
    $ok = Assert-MeshModelEvidence ($goodText + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug'
    if ($ok.Status -ne 'Passed' -or $ok.Cycles -ne 100) { throw '[MeshModel.SelfTest] baseline valid evidence rejected.' }

    # Helper to verify adversarial mutation is rejected
    $assertRejects = {
        param([string]$Label, [scriptblock]$Check)
        $rejected = $false
        try { & $Check | Out-Null } catch { $rejected = $true }
        if (-not $rejected) { throw "[MeshModel.SelfTest] failed to reject adversarial case: $Label" }
    }

    # 1) Wrong project / Release configuration bypass
    & $assertRejects 'ReleaseBypass' { Assert-MeshModelEvidence ($goodText + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Release' }
    & $assertRejects 'WrongStageProjectMismatch' { Assert-MeshModelEvidence ($goodText + "`n") 'ContentValidation' 'Windows' $prof $manifest $goodExport 'Debug' }

    # 2) Post-hoc baseline exclusion / changed survivor count / hook replay
    & $assertRejects 'SurvivorBaselineMismatch' { Assert-MeshModelEvidence ($goodText.Replace('end=28', 'end=27') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }
    & $assertRejects 'HookReplay' { Assert-MeshModelEvidence ($goodText.Replace('replays=0', 'replays=1') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }

    # 3) Geometry/cycle/hold violations (unused residency, unexplained plan/retiring hold, missing/duplicate cycle, >64 tuples)
    & $assertRejects 'UnusedSlotResidencyLeak' { Assert-MeshModelEvidence ($goodText.Replace('unused=0', 'unused=1') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }
    & $assertRejects 'UnexplainedPlanHold' { Assert-MeshModelEvidence ($goodText.Replace('plan=0;ret=0', 'plan=64;ret=0') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }
    & $assertRejects 'UnexplainedGpuRetire' { Assert-MeshModelEvidence ($goodText.Replace('event=cycle;n=5;instances=12;m=3;mat=7;tup=6;clm=6;plan=0;ret=0', 'event=cycle;n=5;instances=12;m=3;mat=7;tup=6;clm=6;plan=0;ret=128') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }
    & $assertRejects 'WrongInstanceCount' { Assert-MeshModelEvidence ($goodText.Replace('event=cycle;n=10;instances=12;', 'event=cycle;n=10;instances=6;') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }
    & $assertRejects 'DuplicateCycle' { Assert-MeshModelEvidence ($goodText.Replace('event=cycle;n=12;', 'event=cycle;n=11;') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }
    & $assertRejects 'TupleCapOver64' { Assert-MeshModelEvidence ($goodText.Replace('event=cycle;n=7;instances=12;m=3;mat=7;tup=6;', 'event=cycle;n=7;instances=12;m=3;mat=7;tup=65;') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }

    # 4) GPU probe / lag / memory cap
    & $assertRejects 'MissingGpuFence' { Assert-MeshModelEvidence ($goodText.Replace('discardResolved=1', 'discardResolved=0') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }
    & $assertRejects 'MemoryCapExceeded' { Assert-MeshModelEvidence ($goodText.Replace('planReserved=4194304', 'planReserved=4194305') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }

    # 5) Lost or conflicting logs & missing shutdown
    & $assertRejects 'ProbeContextLoss' { Assert-MeshModelEvidence ($goodText + "`nJetEngineGameDiagnostic {`"schema`":1,`"stage`":`"Probe.ContextLoss`",`"message`":`"lost`"}`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }
    & $assertRejects 'ExportCriticalDroppedDiagnostics' {
        $badExp = @{ diagnosticsInconclusive = $false; ordinaryDropped = 0; criticalDropped = 1; coreRetention = @{ criticalDropped = 0; criticalTruncated = 0 }; events = $goodExport.events }
        Assert-MeshModelEvidence ($goodText + "`n") 'Sandbox' 'Windows' $prof $manifest $badExp 'Debug'
    }
    & $assertRejects 'CoreCriticalRetentionLoss' {
        $badExp = @{ diagnosticsInconclusive = $true; ordinaryDropped = 0; criticalDropped = 0; coreRetention = @{ criticalDropped = 1; criticalTruncated = 0 }; events = $goodExport.events }
        Assert-MeshModelEvidence ($goodText + "`n") 'Sandbox' 'Windows' $prof $manifest $badExp 'Debug'
    }
    & $assertRejects 'UncertifiedShutdown' { Assert-MeshModelEvidence ($goodText.Replace('session.shutdown', 'session.other') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug' }

    # 6) Provenance / manifest / Feature 014 relabel rejections
    & $assertRejects 'MissingKind6ModelInManifest' {
        $badMan = [pscustomobject]@{ SchemaVersion = 2; Profile = 'LevelStreaming-Windows'; LevelRoots = $manifest.LevelRoots; Assets = @($manifest.Assets | Where-Object { $_.Kind -ne 6 }) }
        Assert-MeshModelEvidence ($goodText + "`n") 'Sandbox' 'Windows' $prof $badMan $goodExport 'Debug'
    }
    & $assertRejects 'RelabeledComponentEvidenceMissingMeshModel' {
        Assert-MeshModelEvidence ($goodText.Replace('Sandbox.MeshModelProbe', 'Sandbox.ComponentProbe') + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug'
    }
    & $assertRejects 'DeviceSelectionImplicitReject' { Assert-MeshModelDeviceSelection '' 'MuMu' 5037 }
    & $assertRejects 'NativeArm64EmulatorReject' {
        Assert-MeshModelDeviceSelection '127.0.0.1:7555' 'NativeArm64' 5037 @{ Abis = 'x86_64,arm64-v8a'; Api = '35'; Kernel = 'x86_64'; NativeBridge = '1' }
    }
    & $assertRejects 'ProfileHashDrift' { Assert-MeshModelEvidence ($goodText + "`n") 'Sandbox' 'Windows' ('B' * 64) $manifest $goodExport 'Debug' }

    $desktop = [regex]::Replace($goodText, 'JetEngineGameDiagnostic (\{[^\r\n]+\})', {
        param($m)
        $e = $m.Groups[1].Value | ConvertFrom-Json
        'JetEngineInputConsumer ' + $e.message + ';stage=' + $e.stage
    })
    $okDesktop = Assert-MeshModelEvidence ($desktop + "`n") 'Sandbox' 'Windows' $prof $manifest $goodExport 'Debug'
    if ($okDesktop.Status -ne 'Passed' -or $okDesktop.Cycles -ne 100) { throw '[MeshModel.SelfTest] desktop text-channel valid evidence rejected.' }

    Write-Host '[PASS] MeshModelEvidence assessor & adversarial self-tests passed.'
}
