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
    $events=@{};$startup=@();$preflight=@();$activation=@();$close=@();$unload=@();$memory=@();$packets=@()
    foreach($match in [regex]::Matches($Text,'event=(?:World|Level)\.(?:Prepared|OldClosed|Outcome);[^\r\n]+')){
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
        $preflight+=$before;$closed=$events[$key.Replace('.Outcome:', '.OldClosed:')]
        if($closed){$end=[uint64]$closed.elapsedUs;if($end -lt $before -or $end -gt $elapsed){throw '[LevelEvidence.Timing] invalid close checkpoint.'};$close+=($end-$before);$activation+=($elapsed-$end)}else{$activation+=($elapsed-$before)}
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
    @{StartupMicroseconds=$startup;PreflightMicroseconds=$preflight;CloseMicroseconds=$close;PostPreparedMicroseconds=$activation;UnloadMicroseconds=$unload;MemorySamples=$memory;PacketSamples=$packets;Semantics='Monotonic accepted/prepared/old-closed/outcome wall-time checkpoints. Close includes certified logical/CPU drain, activation includes settlement/plan release; neither is pure constructor CPU time. Named Peak fields are service high-water counters; other maxima are sampled, not total-process heap.'}
}
function Assert-LevelStreamingEvidence([string]$Text,[string]$Project,[string]$Platform,[string]$ProfileHash,$Manifest=$null){
    # Live stdout may end inside a buffered native resource sample. It is not
    # an event until its newline arrives; complete malformed events still fail.
    $lastNewline=$Text.LastIndexOf("`n")
    if($lastNewline -ge 0){$Text=$Text.Substring(0,$lastNewline+1)}
    if($Text -match 'event=targets;n='){return Assert-LevelCentricEvidence $Text $Project $Platform $ProfileHash $Manifest}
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
        $process=Start-LevelStreamingProcess @{FilePath=([Diagnostics.Process]::GetCurrentProcess().MainModule.FileName);ArgumentList=@('-NoProfile','-Command',"exit $expected");WindowStyle='Hidden';PassThru=$true}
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
    $closed=Get-LevelStreamingMeasurements ($sample+"`nevent=World.OldClosed;domain=1;world=0;slot=4294967295;generation=1;attempt=1;elapsedUs=12;state=1;target=2`n")
    if($closed.CloseMicroseconds[0] -ne 2 -or $closed.PostPreparedMicroseconds[0] -ne 3){throw '[LevelEvidence.SelfTest] old-close/activation checkpoint mismatch.'}
    foreach($bad in @($sample.Replace('elapsedUs=15','elapsedUs=9'),$sample.Replace('planPeak=32','planPeak=4194305'),$sample.Replace('attempt=1;elapsedUs=10','attempt=7;elapsedUs=10'))){
        $rejected=$false;try{Get-LevelStreamingMeasurements $bad|Out-Null}catch{$rejected=$true};if(!$rejected){throw '[LevelEvidence.SelfTest] accepted non-monotonic, over-cap or uncorrelated measurements.'}
    }
    Write-Host 'Level streaming evidence shape/rejection self-tests passed.'
}
function Assert-LevelCentricWorkload([string]$Text){
    $targets=@{};foreach($m in [regex]::Matches($Text,'event=targets;n=\d+;[^\r\n]+')){$f=Get-LevelStreamingFields $m.Value;$targets[$f.n]=$f}
    $mains=@{};foreach($m in [regex]::Matches($Text,'event=main;[^\r\n]+')){$f=Get-LevelStreamingFields $m.Value;foreach($key in @('asset','world','player','history')){if(!$f[$key]){throw "[LevelCentric.Main] missing $key"}};if($mains.ContainsKey($f.world) -and ($mains[$f.world].asset -cne $f.asset -or $mains[$f.world].player -cne $f.player)){throw '[LevelCentric.Main] rebound World identity.'};$mains[$f.world]=$f}
    $cycles=@{};$tuples=@{};$mainAssets=@{};$streamAssets=@{};$worldPlayers=@{};$worldOrder=@();$surfaces=@{};$lastWorld=$null;$held=$false;$gap=$false
    foreach($m in [regex]::Matches($Text,'event=cycle;n=\d+;[^\r\n]+')){
        $f=Get-LevelStreamingFields $m.Value;if($targets.ContainsKey($f.n)){$t=$targets[$f.n];if($t.world -cne $f.world){throw '[LevelCentric.Target] cycle/target World mismatch.'};foreach($key in @('main','stream','player')){$f[$key]=$t[$key]}}
        foreach($key in @('n','mesh','material','tuples','claims','held','submitted','completed','plan')){[uint64]$value=0;if(!$f.ContainsKey($key) -or ![uint64]::TryParse($f[$key],[ref]$value)){throw "[LevelCentric.Cycle] invalid $key"}}
        foreach($key in @('main','stream')){[guid]$id=[guid]::Empty;if(![guid]::TryParse($f[$key],[ref]$id) -or $id -eq [guid]::Empty){throw "[LevelCentric.Target] invalid $key asset"}}
        if($f.world -notmatch '^[1-9][0-9]*:[1-9][0-9]*$' -or $f.player -notmatch '^[1-9][0-9]*:[0-9]+:[1-9][0-9]*$' -or [uint64]$f.tuples -gt 64 -or [uint64]$f.claims -gt 64 -or [uint64]$f.held -gt 3 -or [uint64]$f.plan -gt 4MB -or [uint64]$f.completed -gt [uint64]$f.submitted){throw '[LevelCentric.Bound] invalid identity/counter qualification.'}
        if(!$mains.ContainsKey($f.world) -or $mains[$f.world].asset -cne $f.main -or $mains[$f.world].player -cne $f.player){throw '[LevelCentric.Identity] cycle is not bound to its explicit main opening.'}
        if($cycles.ContainsKey($f.n)){if($cycles[$f.n].world -cne $f.world -or $cycles[$f.n].player -cne $f.player -or $cycles[$f.n].stream -cne $f.stream){throw '[LevelCentric.Duplicate] conflicting cycle/session evidence.'};continue}
        if($lastWorld -cne $f.world){if($worldPlayers.ContainsKey($f.world)){throw '[LevelCentric.Identity] an ended World reappeared.'};$worldOrder+=$f.world;$lastWorld=$f.world}
        if($worldPlayers.ContainsKey($f.world) -and $worldPlayers[$f.world] -cne $f.player){throw '[LevelCentric.Identity] survivor changed inside a World.'};$worldPlayers[$f.world]=$f.player
        $cycles[$f.n]=$f;$tuples[$f.mesh+':'+$f.material]=$true;$mainAssets[$f.main]=$true;$streamAssets[$f.stream]=$true;$held=$held -or [uint64]$f.held -ge 2;$gap=$gap -or [uint64]$f.submitted -gt [uint64]$f.completed;if($f.surface){$surfaces[$f.surface]=$true}
    }
    if($cycles.Count -lt 100 -or $tuples.Count -le 64 -or $mainAssets.Count -lt 2 -or $streamAssets.Count -lt 2 -or $worldPlayers.Count -lt 2 -or !$held -or !$gap){throw '[LevelCentric.Workload] mixed main/stream/tuple/packet witnesses incomplete.'}
    for($n=0;$n -lt $cycles.Count;++$n){if(!$cycles.ContainsKey([string]$n)){throw '[LevelCentric.Workload] missing cycle.'}}
    $players=@{};$previousScore=[uint64]0;foreach($world in $worldOrder){$binding=$mains[$world];[uint64]$score=0;if(![uint64]::TryParse($binding.score,[ref]$score) -or ($world -cne $worldOrder[0] -and $score -le $previousScore)){throw '[LevelCentric.Session] score did not survive main replacement.'};$previousScore=$score;if($players.ContainsKey($binding.player)){throw '[LevelCentric.Identity] main reopening reused the old player.'};$players[$binding.player]=$true;if($world -cne $worldOrder[0] -and $binding.history -ne '1'){throw '[LevelCentric.History] terminal observation did not survive main open.'}}
    foreach($m in [regex]::Matches($Text,'state=Ready;surface=\d+;device=\d+;common=[0-9:]+(?:;world=[0-9:]+)?')){$f=Get-LevelStreamingFields $m.Value;$surfaces[$f.surface]=$true;if($f.world -and $worldPlayers.ContainsKey($f.world) -and $worldPlayers[$f.world] -cne $f.common){throw '[LevelCentric.Surface] surface reload rebound the active player.'}}
    $last=[regex]::Matches($Text,'event=final;[^\r\n]+')|Select-Object -Last 1;if(!$last){throw '[LevelCentric.Final] missing final observation.'};$final=Get-LevelStreamingFields $last.Value;if([int]$final.cycles -ne $cycles.Count){throw '[LevelCentric.Final] final cycle count mismatch.'}
    [pscustomobject]@{Cycles=$cycles.Count;DistinctTuples=$tuples.Count;MainAssets=$mainAssets.Count;StreamAssets=$streamAssets.Count;Worlds=$worldPlayers.Count;PlayersByWorld=$worldPlayers;MainBindings=$mains;Final=$final;LastWorld=$worldOrder[-1];HeldPacket=$held;SubmissionGap=$gap;SurfaceGenerations=@($surfaces.Keys)}
}
function Assert-LevelCentricEvidence([string]$Text,[string]$Project,[string]$Platform,[string]$ProfileHash,$Manifest){
    $work=Assert-LevelCentricWorkload $Text
    $p2=Assert-LevelPreparationPresentation $Text
    $last=[regex]::Matches($Text,'event=retained;[^\r\n]+')|Select-Object -Last 1;if(!$last){throw '[LevelCentric.Retained] explicit final binding missing.'};$retained=Get-LevelStreamingFields $last.Value
    if(!$Manifest -or $Manifest.SchemaVersion -ne 2 -or $Manifest.PSObject.Properties.Name -contains 'WorldRoots' -or @($Manifest.Assets|Where-Object Kind -eq 4).Count){throw '[LevelCentric.Package] exact Level-root manifest required.'}
    $main=@($Manifest.Assets|Where-Object {$_.Id -ceq $retained.main -and $_.Kind -eq 5});$mesh=@($Manifest.Assets|Where-Object {$_.Id -ceq $retained.mesh -and $_.Kind -eq 1});$material=@($Manifest.Assets|Where-Object {$_.Id -ceq $retained.material -and $_.Kind -eq 3})
    if($main.Count -ne 1 -or $mesh.Count -ne 1 -or $material.Count -ne 1 -or $retained.main -notin $Manifest.LevelRoots -or $retained.world -cne $work.LastWorld -or $work.MainBindings[$work.LastWorld].asset -cne $retained.main -or $retained.definitions -ne '1'){throw '[LevelCentric.Retained] final identities differ from the included main/visual set.'}
    $textures=@($Manifest.Assets|Where-Object {$_.Kind -eq 2 -and $_.Id -in $material[0].Dependencies});$f=$work.Final
    foreach($key in @('tuples','meshes','materials','claims','demands','requests')){if($f[$key] -ne '1'){throw "[LevelCentric.Trim] final $key differs from the exact main fixture."}}
    if($f.plan -ne '0' -or $f.retiring -ne '0' -or $f.scopes -ne '3' -or [int]$f.textures -ne $textures.Count){throw '[LevelCentric.Trim] final definition/CPU/GPU obligations remain.'}
    $budget=Get-ContentBudgetEvidence $Text $Platform $ProfileHash;$measurements=Get-LevelStreamingMeasurements $Text
    $fence=[regex]::Match($Text,'JetEngineGpuLifetimeProbe outcome=Success;[^\r\n]*nativePending=1;retained=1;discardResolved=1');$upload=[regex]::Match($Text,'JetEngineGpuUploadProbe outcome=Success;[^\r\n]*partialPending=1;finalResident=1')
    if(!$fence.Success -or !$upload.Success){throw '[LevelCentric.Native] real incomplete-fence/upload observations missing.'}
    [pscustomobject]@{Status='Passed';Project=$Project;Platform=$Platform;PreloadPresentation=$p2;Cycles=$work.Cycles;DistinctTuples=$work.DistinctTuples;MainAssets=$work.MainAssets;StreamAssets=$work.StreamAssets;Worlds=$work.Worlds;PlayersByWorld=$work.PlayersByWorld;MainBindings=$work.MainBindings;HeldPacket=$work.HeldPacket;SubmissionGap=$work.SubmissionGap;SurfaceGenerations=$work.SurfaceGenerations;Final=$f;Retained=@{Main=$retained.main;Mesh=$retained.mesh;Material=$retained.material;Textures=@($textures|ForEach-Object Id)};Budget=$budget;Measurements=$measurements;NativeFence=$fence.Value;NativeUpload=$upload.Value}
}
function Assert-LevelPreparationPresentation([string]$Text){
    $events=@();$previous=''
    foreach($match in [regex]::Matches($Text,'event=p2;[^\r\n]+')){$f=Get-LevelStreamingFields $match.Value;$signature=($f.step,$f.native,$f.plan,$f.updates,$f.world)-join ':';if($signature -ceq $previous){continue};$previous=$signature;$events+=@{Fields=$f;Index=$match.Index}}
    $sequence=@('prepared','discarded','prepared','hide-request','hidden','shown','discarded')
    if($events.Count -ne $sequence.Count){throw '[LevelEvidence.P2] missing or repeated preparation/presentation sequence.'}
    for($i=0;$i -lt $sequence.Count;++$i){$f=$events[$i].Fields;if($f.step -cne $sequence[$i] -or $f.world -cne $events[0].Fields.world){throw '[LevelEvidence.P2] operation order or World identity mismatch.'};foreach($key in @('native','plan','updates')){[uint64]$n=0;if(![uint64]::TryParse($f[$key],[ref]$n)){throw '[LevelEvidence.P2] invalid native/plan/update counter.'}}}
    $baseline=[uint64]$events[0].Fields.native
    foreach($i in @(0,2)){if([uint64]$events[$i].Fields.native -ne $baseline -or [uint64]$events[$i].Fields.plan -eq 0){throw '[LevelEvidence.P2] preparation constructed or did not retain a plan.'}}
    foreach($i in @(1,6)){if([uint64]$events[$i].Fields.native -ne $baseline -or [uint64]$events[$i].Fields.plan -ne 0){throw '[LevelEvidence.P2] discard did not restore native/plan charges.'}}
    foreach($i in @(3,4,5)){if([uint64]$events[$i].Fields.native -le $baseline -or [uint64]$events[$i].Fields.plan -ne 0){throw '[LevelEvidence.P2] activation did not consume the prepared configuration.'}}
    foreach($i in @(4,5)){if([uint64]$events[$i].Fields.updates -lt 58){throw '[LevelEvidence.P2] hidden/shown member updates missing.'}}
    $hidden=$Text.Substring($events[3].Index,$events[4].Index-$events[3].Index);$shown=$Text.Substring($events[4].Index,$events[5].Index-$events[4].Index)
    if($hidden -notmatch 'items=3;rendered=3;loading=0;' -or $shown -notmatch 'items=5;rendered=5;loading=0;'){throw '[LevelEvidence.P2] actual hidden/shown native render census missing.'}
    @{Status='Passed';World=$events[0].Fields.world;NativeBefore=$baseline;PreparedPlanBytes=[uint64]$events[0].Fields.plan;HiddenUpdates=[uint64]$events[4].Fields.updates;ShownUpdates=[uint64]$events[5].Fields.updates;HiddenDraws=3;ShownDraws=5;Sequence=$sequence}
}
function Assert-LevelLifecycle([string]$Text){
    # RAW logging may concatenate records on Windows. Match one flat JSON
    # object, respecting quoted braces, rather than consuming the entire line.
    $events=@([regex]::Matches($Text,'JetEngineLifecycle (\{(?:[^{}"\r\n]|"(?:\\.|[^"\\])*")*\})')|ForEach-Object {$_.Groups[1].Value|ConvertFrom-Json})
    $init=@($events|Where-Object {$_.stage -eq 'session.init' -and $_.outcome -eq 'success'}|Select-Object -ExpandProperty sessionGeneration -Unique)
    $shutdown=@($events|Where-Object {$_.stage -eq 'session.shutdown' -and $_.outcome -eq 'success'}|Select-Object -ExpandProperty sessionGeneration -Unique)
    if($init.Count -ne 2 -or $shutdown.Count -ne 2 -or $init[0] -ne $shutdown[0] -or $init[1] -ne $shutdown[1] -or $init[1] -le $init[0]){throw '[LevelLifecycle.Session] actual init/reset/checked shutdown observations incomplete.'}
    $preparing=@($events|Where-Object {$_.stage -eq 'surface.load' -and $_.reason -eq 'RenderTargetChange' -and $_.outcome -eq 'success' -and $_.worldId -eq 0})
    $playing=@($events|Where-Object {$_.stage -eq 'surface.load' -and $_.reason -eq 'RenderTargetChange' -and $_.outcome -eq 'success' -and $_.worldId -gt 0})
    if(!$preparing.Count -or !$playing.Count -or $Text -notmatch 'JetEngineLifecyclePreparing session=\d+;world=0;surface=Requested'){throw '[LevelLifecycle.Surface] real preparation/play reloads missing.'}
    foreach($load in @($preparing)+@($playing)){if(!@($events|Where-Object {$_.stage -eq 'surface.unload' -and $_.sessionGeneration -eq $load.sessionGeneration -and $_.worldId -eq $load.worldId -and $_.worldGeneration -eq $load.worldGeneration -and $_.surfaceGeneration -lt $load.surfaceGeneration -and $_.outcome -eq 'success'}).Count){throw '[LevelLifecycle.Surface] reload changed the retained World/session.'}}
    $reset=[regex]::Match($Text,'old=(\d+);next=(\d+);manager=Cancelled;token=NotFound;sameArena=1')
    if(!$reset.Success -or [uint64]$reset.Groups[1].Value -ne $init[0] -or [uint64]$reset.Groups[2].Value -ne $init[1]){throw '[LevelLifecycle.Access] actual reset did not certify old manager/token rejection.'}
    $cut=$Text.IndexOf('JetEngineLifecycleAction action=reset;outcome=Requested')
    if($cut -lt 0){throw '[LevelLifecycle.Reset] native reset request missing.'}
    $before=[regex]::Matches($Text.Substring(0,$cut),'event=main;[^\r\n]+')|Select-Object -Last 1;$after=[regex]::Match($Text.Substring($cut),'event=main;[^\r\n]+')
    if(!$before -or !$after.Success){throw '[LevelLifecycle.Identity] both actual gameplay sessions required.'};$old=Get-LevelStreamingFields $before.Value;$fresh=Get-LevelStreamingFields $after.Value
    if($old.world -ceq $fresh.world -or $old.player -ceq $fresh.player -or $fresh.score -ne '0'){throw '[LevelLifecycle.Identity] reset reused old World/player/session state.'}
    @{Status='Passed';Sessions=$init;CheckedShutdown=$shutdown;PreparationReloads=$preparing.Count;PlayingReloads=$playing.Count;OldWorld=$old.world;FreshWorld=$fresh.world;OldPlayer=$old.player;FreshPlayer=$fresh.player;Manager='Cancelled';Token='NotFound';ApplicationArena='Preserved';Mechanism='Actual Foundation render-target reload/API reset and native checked shutdown; not OS TERM/INIT or physical hardware.'}
}
