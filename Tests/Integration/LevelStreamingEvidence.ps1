. (Join-Path $PSScriptRoot 'ContentBudgetEvidence.ps1')
function Start-LevelStreamingProcess([hashtable]$Parameters){
    $process=Start-Process @Parameters
    # Windows PowerShell's PassThru object can otherwise lose the exit code
    # after the process disappears. Retain the native handle while it is live.
    $null=$process.Handle
    return $process
}
function Read-LevelStreamingLog([string]$Path){if(!(Test-Path -LiteralPath $Path)){return ''};$s=[IO.File]::Open($Path,'Open','Read','ReadWrite');$r=[IO.StreamReader]::new($s);try{$r.ReadToEnd()}finally{$r.Dispose()}}
function Get-LevelStreamingFields([string]$Text){$payload=($Text -split '"',2)[0];$out=@{};foreach($field in $payload.Split(';')){if($field -match '^([A-Za-z]+)=(.*)$'){$out[$Matches[1]]=$Matches[2]}};return $out}
function Get-LevelStreamingMeasurements([string]$Text){
    $events=@{};$startup=@();$preflight=@();$activation=@();$unload=@();$memory=@();$packets=@()
    foreach($match in [regex]::Matches($Text,'event=(?:World|Level)\.(?:Prepared|Outcome);[^\r\n]+')){
        $f=Get-LevelStreamingFields $match.Value
        foreach($key in @('domain','world','slot','generation','attempt','elapsedUs','state','target')){
            [uint64]$value=0;if(!$f.ContainsKey($key) -or ![uint64]::TryParse($f[$key],[ref]$value)){throw "[LevelEvidence.Timing] invalid $key"}
        }
        $id=($f.domain,$f.world,$f.slot,$f.generation,$f.attempt) -join ':'
        $events[$f.event+':'+$id]=$f # logcat text/JSON duplicates are one observation
    }
    foreach($key in @($events.Keys|Where-Object {$_ -match '^(?:World|Level)\.Outcome:'})){
        $f=$events[$key];if($f.state -ne '2'){continue}
        $elapsed=[uint64]$f.elapsedUs
        if($f.event -eq 'Level.Outcome' -and $f.target -eq '0'){$unload+=$elapsed;continue}
        $prepared=$events[$key.Replace('.Outcome:', '.Prepared:')]
        if(!$prepared){continue}
        $before=[uint64]$prepared.elapsedUs;if($before -gt $elapsed){throw '[LevelEvidence.Timing] non-monotonic prepared/outcome pair.'}
        if($f.event -eq 'World.Outcome'){$startup+=$elapsed}
        $preflight+=$before;$activation+=($elapsed-$before)
    }
    foreach($match in [regex]::Matches($Text,'JetEngineLevelMemory ([^\r\n]+)')){
        $f=Get-LevelStreamingFields $match.Groups[1].Value;$sample=@{}
        foreach($key in @('planCurrent','planPeak','planReserved','nativeRequested','nativeReserved','frameworkMetadata','retainedOwners','heldPackets')){
            [uint64]$value=0;if(!$f.ContainsKey($key) -or ![uint64]::TryParse($f[$key],[ref]$value)){throw "[LevelEvidence.Memory] invalid $key"};$sample[$key]=$value
        }
        if($sample.planCurrent -gt $sample.planPeak -or $sample.planPeak -gt $sample.planReserved -or $sample.planReserved -gt 4MB -or $sample.nativeRequested -gt $sample.nativeReserved -or $sample.nativeReserved -gt 8MB -or $sample.frameworkMetadata -gt 4MB -or $sample.retainedOwners -gt 4 -or $sample.heldPackets -gt 3){throw '[LevelEvidence.Memory] aggregate cap exceeded.'}
        $memory+=$sample
    }
    foreach($match in [regex]::Matches($Text,'age_us=(\d+);backpressure=(\d+);bytes=(\d+)')){
        $bytes=[uint64]$match.Groups[3].Value;if($bytes -gt 24MB){throw '[LevelEvidence.Memory] packet cap exceeded.'}
        $packets+=@{Bytes=$bytes;AgeMicroseconds=[uint64]$match.Groups[1].Value;Backpressure=[uint64]$match.Groups[2].Value}
    }
    if(!$startup.Count -or !$preflight.Count -or !$activation.Count -or !$unload.Count -or !$memory.Count -or !$packets.Count){throw '[LevelEvidence.Measurements] startup/preflight/activation/unload/memory/packet observations are required.'}
    @{StartupMicroseconds=$startup;PreflightMicroseconds=$preflight;PostPreparedMicroseconds=$activation;UnloadMicroseconds=$unload;MemorySamples=$memory;PacketSamples=$packets;Semantics='Monotonic wall time from accepted request through prepared/outcome; post-prepared includes activation/settlement/plan release, not pure constructor CPU time. Memory peaks are service high-water values where named Peak; other maxima are sampled, not total process heap.'}
}
function Assert-LevelStreamingEvidence([string]$Text,[string]$Project,[string]$Platform,[string]$ProfileHash){
    # Live stdout may end inside a buffered native resource sample. It is not
    # an event until its newline arrives; complete malformed events still fail.
    $lastNewline=$Text.LastIndexOf("`n")
    if($lastNewline -ge 0){$Text=$Text.Substring(0,$lastNewline+1)}
    $cycles=@();$seen=@{};$combinations=@{};$survivors=@{};$surfaces=@{};$held=$false;$incomplete=$false
    foreach($m in [regex]::Matches($Text,'event=cycle;n=\d+;[^\r\n]+')){
        $f=Get-LevelStreamingFields $m.Value
        foreach($key in @('n','mesh','material','tuples','claims','held','submitted','completed','plan')){[uint64]$number=0;if(!$f.ContainsKey($key) -or ![uint64]::TryParse($f[$key],[ref]$number)){throw "[LevelEvidence.Shape] missing/invalid $key"}}
        if([uint64]$f.tuples -gt 64 -or [uint64]$f.claims -gt 64 -or [uint64]$f.plan -gt 4MB -or [uint64]$f.completed -gt [uint64]$f.submitted){throw '[LevelEvidence.Cap] bounded counter invariant failed.'}
        $seen[$f.n]=$true;$combinations[$f.mesh+':'+$f.material]=$true;$survivors[$f.common]=$true
        if($f.surface){$surfaces[$f.surface]=$true};$held=$held -or [uint64]$f.held -gt 0;$incomplete=$incomplete -or [uint64]$f.submitted -gt [uint64]$f.completed;$cycles+=$f
    }
    foreach($m in [regex]::Matches($Text,'state=Ready;surface=\d+;device=\d+;common=[0-9:]+')){$f=Get-LevelStreamingFields $m.Value;$surfaces[$f.surface]=$true;$survivors[$f.common]=$true}
    if($seen.Count -lt 100 -or $combinations.Count -le 64 -or $survivors.Count -ne 1 -or !$held -or !$incomplete){throw '[LevelEvidence.Workload] distinct cycles, persistent identity or held/submission witness missing.'}
    $finalMatch=[regex]::Matches($Text,'event=final;[^\r\n]+')|Select-Object -Last 1
    if(!$finalMatch){throw '[LevelEvidence.Trim] final trim witness missing.'}
    $final=Get-LevelStreamingFields $finalMatch.Value
    foreach($key in @('tuples','meshes','materials','claims')){if($final[$key] -ne '1'){throw "[LevelEvidence.Trim] expected one Common $key"}}
    if($final.plan -ne '0' -or $final.retiring -ne '0' -or $final.demands -ne '1' -or $final.requests -ne '1' -or $final.scopes -ne '3'){throw '[LevelEvidence.Trim] CPU/plan/scope drain does not match the Common fixture.'}
    $budget=Get-ContentBudgetEvidence $Text $Platform $ProfileHash
    $fence=[regex]::Match($Text,'JetEngineGpuLifetimeProbe outcome=Success;[^\r\n]*nativePending=1;retained=1;discardResolved=1')
    $upload=[regex]::Match($Text,'JetEngineGpuUploadProbe outcome=Success;[^\r\n]*partialPending=1;finalResident=1')
    $fenceStatus=if($fence.Success){'Passed'}else{'Inconclusive'}
    $measurements=Get-LevelStreamingMeasurements $Text
    [pscustomobject]@{Status=$(if($fence.Success -and $upload.Success){'Passed'}else{'Inconclusive'});Project=$Project;Platform=$Platform;Cycles=$seen.Count;DistinctTuples=$combinations.Count;Common=@($survivors.Keys)[0];HeldPacket=$held;SubmissionGap=$incomplete;NativeFenceStatus=$fenceStatus;NativeFence=$fence.Value;NativeUpload=$upload.Value;SurfaceGenerations=@($surfaces.Keys);Final=$final;Budget=$budget;Measurements=$measurements}
}
function Test-LevelStreamingEvidence {
    foreach($expected in @(0,7)){
        $process=Start-LevelStreamingProcess @{FilePath=(Join-Path $PSHOME 'powershell.exe');ArgumentList=@('-NoProfile','-Command',"exit $expected");WindowStyle='Hidden';PassThru=$true}
        try{if(!$process.WaitForExit(10000)){throw '[LevelEvidence.SelfTest] exit-code probe timed out.'};$process.Refresh();if($process.ExitCode -ne $expected){throw '[LevelEvidence.SelfTest] native exit status was lost.'}}
        finally{if(!$process.HasExited){$process.Kill();$process.WaitForExit()};$process.Dispose()}
    }
    $invalid=$false;try{Assert-LevelStreamingEvidence 'event=final;cycles=120' 'Fixture' Windows ('A'*64)|Out-Null}catch{$invalid=$true};if(!$invalid){throw '[LevelEvidence.SelfTest] accepted a final receipt without workload/native observations.'}
    $f=Get-LevelStreamingFields 'event=cycle;n=1;common=1:2:3';if($f.n -ne '1' -or $f.common -ne '1:2:3'){throw '[LevelEvidence.SelfTest] field parser mismatch.'}
    $f=Get-LevelStreamingFields 'event=final;retiring=0"}';if($f.retiring -cne '0'){throw '[LevelEvidence.SelfTest] Android JSON diagnostic boundary mismatch.'}
    $sample=@'
event=World.Prepared;domain=1;world=0;slot=4294967295;generation=1;attempt=1;elapsedUs=10;state=1;target=2
event=World.Outcome;domain=1;world=0;slot=4294967295;generation=1;attempt=1;elapsedUs=15;state=2;target=2
event=Level.Outcome;domain=1;world=1;slot=1;generation=1;attempt=2;elapsedUs=4;state=2;target=0
JetEngineLevelMemory planCurrent=0;planPeak=32;planReserved=4194304;nativeRequested=64;nativeReserved=128;frameworkMetadata=256;retainedOwners=0;heldPackets=2
age_us=2;backpressure=0;bytes=1024
'@
    $m=Get-LevelStreamingMeasurements ($sample+"`n"+$sample)
    if($m.StartupMicroseconds.Count -ne 1 -or $m.StartupMicroseconds[0] -ne 15 -or $m.PostPreparedMicroseconds[0] -ne 5 -or $m.UnloadMicroseconds[0] -ne 4){throw '[LevelEvidence.SelfTest] timing correlation/deduplication mismatch.'}
    foreach($bad in @($sample.Replace('elapsedUs=15','elapsedUs=9'),$sample.Replace('planPeak=32','planPeak=4194305'),$sample.Replace('attempt=1;elapsedUs=10','attempt=7;elapsedUs=10'))){
        $rejected=$false;try{Get-LevelStreamingMeasurements $bad|Out-Null}catch{$rejected=$true};if(!$rejected){throw '[LevelEvidence.SelfTest] accepted non-monotonic, over-cap or uncorrelated measurements.'}
    }
    Write-Host 'Level streaming evidence shape/rejection self-tests passed.'
}
