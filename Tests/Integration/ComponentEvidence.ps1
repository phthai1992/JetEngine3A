# Feature 014 evidence only. Existing PlayObject/Level assessors keep their protocols.
. (Join-Path $PSScriptRoot '../Validation/ValidationEvidence.ps1')
. (Join-Path $PSScriptRoot 'ContentBudgetEvidence.ps1')
. (Join-Path $PSScriptRoot 'PlayObjectEvidence.ps1')

function Get-ComponentFields([string]$Message) {
    $fields=@{}
    foreach($part in $Message.Split(';')) {
        if($part -notmatch '^([A-Za-z][A-Za-z0-9_]*)=(.*)$' -or $fields.ContainsKey($Matches[1])) {
            throw '[Component.Evidence.Shape] malformed or duplicate field.'
        }
        $fields[$Matches[1]]=$Matches[2]
    }
    return $fields
}
function Get-ComponentNumber($Fields,[string]$Name,[uint64]$Maximum=[uint64]::MaxValue) {
    [uint64]$number=0
    if(!$Fields.ContainsKey($Name) -or $Fields[$Name] -notmatch '^(0|[1-9][0-9]*)$' -or
        ![uint64]::TryParse($Fields[$Name],[ref]$number) -or $number -gt $Maximum) {
        throw "[Component.Evidence.Number] invalid $Name."
    }
    return $number
}
function Get-ComponentLogEvents([string]$Text) {
    # Android emits both observer channels. Select JSON as a whole, never merge
    # it with the text mirror (which would hide duplicate hooks by deduplication).
    $json=@([regex]::Matches($Text,'JetEngineGameDiagnostic (\{(?:[^{}"\r\n]|"(?:\\.|[^"\\])*")*\})'))
    $events=@()
    if($json.Count) {
        foreach($match in $json) {
            try {$event=$match.Groups[1].Value|ConvertFrom-Json} catch {throw '[Component.Evidence.Json] malformed observer record.'}
            if($event.schema -ne 1 -or !$event.stage -or $null -eq $event.message){throw '[Component.Evidence.Json] missing observer fields.'}
            $events+=@{Stage=[string]$event.stage;Message=[string]$event.message;Index=$match.Index;
                Session=$event.sessionGeneration;World=$event.worldGeneration;Surface=$event.surfaceGeneration}
        }
        if($json.Count -ne [regex]::Matches($Text,'JetEngineGameDiagnostic ').Count){throw '[Component.Evidence.Json] incomplete observer export.'}
    } else {
        # Failure payloads can themselves contain stage=; the sink's final
        # stage field owns the record, as in the existing PlayObject protocol.
        foreach($match in [regex]::Matches($Text,'JetEngineInputConsumer ([^\r\n]*);stage=([^;\r\n]+)')) {
            $events+=@{Stage=$match.Groups[2].Value;Message=$match.Groups[1].Value;Index=$match.Index}
        }
    }
    return $events
}
function Assert-ComponentDiagnosticGroups($Events) {
    $utf8=[Text.UTF8Encoding]::new($false,$true)
    $groups=@{};$last=@{};$sequences=@{}
    foreach($event in $Events) {
        if($event.Stage -in @('Component.Loss','Probe.ContextLoss')){throw '[Component.Evidence.Loss] diagnostic detail lost or serial exhausted.'}
        if($event.Stage -notin @('Component.Part','Probe.ContextPart')){continue}
        $message=[string]$event.Message
        if($utf8.GetByteCount($event.Stage) -gt 31 -or $utf8.GetByteCount($message) -gt 95 -or
            $message -cnotmatch '\Ag=([0-9a-f]{1,16}):([0-9a-f]{1,16});p=(0|[1-9][0-9]*)/([1-9][0-9]*);([\s\S]*)\z') {
            throw '[Component.Evidence.Parts] malformed or oversized part.'
        }
        $domain=[Convert]::ToUInt64($Matches[1],16);$serial=[Convert]::ToUInt64($Matches[2],16)
        $index=[int]$Matches[3];$count=[int]$Matches[4];$payload=$Matches[5]
        $limit=if($event.Stage -eq 'Component.Part'){16}else{12}
        if(!$domain -or !$serial -or $serial -eq [uint64]::MaxValue -or $count -gt $limit -or $index -ge $count -or
            $utf8.GetByteCount($payload) -gt 48 -or $utf8.GetByteCount($message)-$utf8.GetByteCount($payload) -gt 47) {
            throw '[Component.Evidence.Parts] invalid group key/index/count/byte cap.'
        }
        $scope=($event.Stage,$domain)-join ':';$key=($scope,$serial)-join ':'
        $signature=($event.Stage,$message,$event.Session,$event.World,$event.Surface)-join '|'
        if($event.Sequence) {
            $sequenceKey=($event.Session,$event.Sequence)-join ':'
            if($sequences.ContainsKey($sequenceKey)) {
                if($sequences[$sequenceKey] -cne $signature){throw '[Component.Evidence.Parts] conflicting native re-export.'}
                continue
            }
            $sequences[$sequenceKey]=$signature
        }
        if(!$groups.ContainsKey($key)) {
            if($index -ne 0 -or ($last.ContainsKey($scope) -and $serial -le $last[$scope])){throw '[Component.Evidence.Serial] reused/nonmonotonic session failure serial.'}
            $last[$scope]=$serial
            $groups[$key]=@{Stage=$event.Stage;Domain=$domain;Serial=$serial;Count=$count;Parts=@{};
                Session=$event.Session;World=$event.World;Surface=$event.Surface}
        }
        $group=$groups[$key]
        if($group.Count -ne $count -or $group.Parts.ContainsKey($index) -or $index -ne $group.Parts.Count -or
            $group.Session -ne $event.Session -or $group.World -ne $event.World -or $group.Surface -ne $event.Surface) {
            throw '[Component.Evidence.Parts] duplicate, mixed-scope or conflicting part.'
        }
        $group.Parts[$index]=$payload
    }
    foreach($group in $groups.Values) {
        if($group.Parts.Count -ne $group.Count){throw '[Component.Evidence.Parts] incomplete diagnostic group.'}
        $joined=(@(for($i=0;$i -lt $group.Count;++$i){$group.Parts[$i]}) -join '')
        if($group.Stage -eq 'Component.Part') {
            if($joined -cnotmatch '^v=1;s=([1-9][0-9]*);c=([1-9][0-9]*);r=([0-9]+);k=([0-9]+);t=([0-9]+);l=([0-9]+);m=([0-9]+);owner=([0-9a-f]+):([0-9a-f]+):([0-9a-f]+);component=([0-9a-f]+):([0-9a-f]+):([0-9a-f]+);') {
                throw '[Component.Evidence.Parts] invalid versioned failure envelope.'
            }
            $header=$Matches[0];$lengths=@([int]$Matches[4],[int]$Matches[5],[int]$Matches[6],[int]$Matches[7])
            if([int]$Matches[1] -gt 12 -or [Convert]::ToUInt64($Matches[8],16) -ne $group.Domain -or
                [Convert]::ToUInt64($Matches[11],16) -ne $group.Domain -or $Matches[10] -match '^0+$' -or $Matches[13] -match '^0+$') {
                throw '[Component.Evidence.Parts] foreign owner/component identity.'
            }
            $bytes=$utf8.GetBytes($joined.Substring($header.Length));$offset=0;$values=@()
            foreach($length in $lengths) {
                if($length -lt 0 -or $offset+$length -gt $bytes.Length){throw '[Component.Evidence.Parts] invalid field byte lengths.'}
                $values+=,$utf8.GetString($bytes,$offset,$length);$offset+=$length
            }
            if($offset -ne $bytes.Length -or $values[0] -cnotmatch '^(?:@root|[a-z][a-z0-9_]{0,63})$' -or !$values[1]){throw '[Component.Evidence.Parts] incomplete key/type/detail.'}
        } else {
            if($joined -cnotmatch '^stage=(Content\.Operation|Play\.Census);message=([\x20-\x7e]+)$'){throw '[Component.Evidence.Context] malformed context payload.'}
            $fields=Get-ComponentFields $Matches[2]
            if((Get-ComponentNumber $fields domain) -ne $group.Domain){throw '[Component.Evidence.Context] context belongs to a different domain.'}
        }
        $group.Payload=$joined
        $group
    }
}
function Assert-ComponentExport($Export,$LogEvents,[string]$Stage) {
    if(!$Export -or $null -eq $Export.diagnosticsInconclusive -or $Export.diagnosticsInconclusive -ne $false -or
        $null -eq $Export.criticalDropped -or $Export.criticalDropped -ne 0 -or !$Export.coreRetention -or
        $null -eq $Export.coreRetention.criticalDropped -or $Export.coreRetention.criticalDropped -ne 0 -or
        $null -eq $Export.coreRetention.criticalTruncated -or $Export.coreRetention.criticalTruncated -ne 0) {
        throw '[Component.Evidence.Loss] missing export or critical retention/export loss.'
    }
    $critical=@();$seen=@{};$utf8=[Text.UTF8Encoding]::new($false,$true)
    foreach($event in $Export.coreCritical) {
        $sequence=Get-ComponentNumber @{sequence=[string]$event.sequence} sequence
        if(!$sequence -or !$event.stage -or $utf8.GetByteCount($event.stage) -gt 31 -or $utf8.GetByteCount([string]$event.message) -gt 95){throw '[Component.Evidence.Export] invalid critical record.'}
        $key=($event.sessionGeneration,$event.sequence)-join ':'
        $signature=($event.stage,$event.message,$event.worldGeneration,$event.surfaceGeneration,$event.outcome)-join '|'
        if($seen.ContainsKey($key)) {
            if($seen[$key] -cne $signature){throw '[Component.Evidence.Export] conflicting sequence.'}
            continue
        }
        $seen[$key]=$signature
        $critical+=@{Stage=$event.stage;Message=$event.message;Sequence=$event.sequence;Session=$event.sessionGeneration;
            World=$event.worldGeneration;Surface=$event.surfaceGeneration}
    }
    $original=@($LogEvents|Where-Object Stage -CEQ $Stage)
    $retained=@($critical|Where-Object Stage -CEQ $Stage)
    if(!$original.Count -or $original.Count -ne $retained.Count){throw '[Component.Evidence.Export] required witness missing from critical retention.'}
    for($i=0;$i -lt $original.Count;++$i) {
        if($original[$i].Message -cne $retained[$i].Message){throw '[Component.Evidence.Export] observer/critical witness mismatch.'}
    }
    $groups=@(Assert-ComponentDiagnosticGroups $critical)
    $contexts=@($groups|Where-Object Stage -CEQ 'Probe.ContextPart')
    $expected=@($LogEvents|Where-Object {$_.Stage -in @('Content.Operation','Play.Census') -and $utf8.GetByteCount($_.Message) -gt 95})
    if(!$contexts.Count -or $contexts.Count -ne $expected.Count){throw '[Component.Evidence.Context] missing complete native context.'}
    foreach($event in $expected) {
        $payload='stage='+$event.Stage+';message='+$event.Message
        if(@($contexts|Where-Object Payload -CEQ $payload).Count -ne 1){throw '[Component.Evidence.Context] context does not match original observer bytes.'}
    }
    return $groups
}
function Assert-ComponentProduction([string]$Text,[string]$Project,[string]$Platform,[string]$ProfileHash,$Export=$null) {
    $stage=switch($Project){Sandbox {'Sandbox.ComponentProbe'} ContentValidation {'Validation.ComponentProbe'} default {throw '[Component.Evidence.Project] unknown project.'}}
    if($Platform -notin @('Windows','Android') -or $ProfileHash -cnotmatch '^[A-F0-9]{64}$'){throw '[Component.Evidence.Profile] invalid platform/profile hash.'}
    if($Text -match 'Fatal signal|FATAL EXCEPTION|diagnostics export Inconclusive|(?:logcat|chatty)[^\r\n]*(?:dropped|overrun)|Component\.Loss|Probe\.ContextLoss'){throw '[Component.Evidence.Loss] native failure or diagnostic loss.'}
    $events=@(Get-ComponentLogEvents $Text)
    if(@($events|Where-Object {$_.Stage -match '^(Play\.Failure|Component\.Part|.*ComponentProbe)$' -and $_.Stage -cne $stage}).Count){throw '[Component.Evidence.Failure] failed callback or foreign project witness.'}
    $groups=@(Assert-ComponentDiagnosticGroups $events)
    if($Platform -eq 'Windows'){$groups=@(Assert-ComponentExport $Export $events $stage)}
    $probe=@($events|Where-Object Stage -CEQ $stage)
    $owners=@{};$identities=@{};$states=@('Pending','Ready','Ending','Expired');$cycle=0;$stateIndex=0;$awaitHooks=$false;$current='';$domain=''
    $census=@{};$camera=@();$surfaces=@{};$done=$false;$fences=$null;$drainTarget=$null;$stream=$null;$lastCensus=$null;$loading=$false;$closing=$false
    foreach($event in $probe) {
        if($done){throw '[Component.Evidence.Order] component witness after done.'}
        if([Text.Encoding]::UTF8.GetByteCount($event.Message) -gt 95){throw '[Component.Evidence.Shape] oversized probe witness.'}
        $f=Get-ComponentFields $event.Message
        switch -CaseSensitive ($f.event) {
            owner {
                $i=[string](Get-ComponentNumber $f i 1)
                if($owners.ContainsKey($i) -or $cycle -or $f.id -cnotmatch '^([1-9][0-9]*):[0-9]+:[1-9][0-9]*$' -or $f.id -in $owners.Values){throw '[Component.Evidence.Identity] invalid or rebound owner.'}
                if($domain -and $domain -cne $Matches[1]){throw '[Component.Evidence.Identity] cross-domain owner.'}
                $domain=$Matches[1];$owners[$i]=$f.id
            }
            state {
                if($owners.Count -ne 2 -or $awaitHooks -or (Get-ComponentNumber $f n 99) -ne $cycle -or $f.s -cne $states[$stateIndex] -or
                    $f.id -cnotmatch ('^'+[regex]::Escape($domain)+':[0-9]+:[1-9][0-9]*$')){throw '[Component.Evidence.Cycle] missing, duplicate or reordered state.'}
                if($stateIndex -eq 0) {
                    if($identities.ContainsKey($f.id) -or $f.id -in $owners.Values){throw '[Component.Evidence.Identity] component identity rebound.'}
                    $identities[$f.id]=$true;$current=$f.id
                } elseif($f.id -cne $current){throw '[Component.Evidence.Identity] identity changed within a cycle.'}
                ++$stateIndex;if($stateIndex -eq 4){$stateIndex=0;$awaitHooks=$true}
            }
            hooks {
                if(!$awaitHooks -or (Get-ComponentNumber $f n 100) -ne $cycle+1){throw '[Component.Evidence.Hooks] duplicate or incomplete hook checkpoint.'}
                foreach($name in @('p','s','t','r')){if((Get-ComponentNumber $f $name 100) -ne $cycle+1){throw '[Component.Evidence.Hooks] hook replay or omission.'}}
                ++$cycle;$awaitHooks=$false
            }
            {$_ -in @('rig_pending','stream_ready','stream_gone','surface_survived','final')} {
                $order=@('rig_pending','stream_ready','stream_gone','surface_survived','final')
                if($census.Count -ge 5 -or $f.event -cne $order[$census.Count] -or ($lastCensus -and !$census[$lastCensus].Memory)){throw '[Component.Evidence.Census] missing, duplicate or reordered census.'}
                $count=Get-ComponentNumber $f c 8192
                foreach($name in @('p','e','r','q')){[void](Get-ComponentNumber $f $name $(if($name -eq 'q'){4096}else{8192}))}
                if(($f.event -eq 'rig_pending' -and ($count -ne 13 -or $f.p -ne '5')) -or
                    ($f.event -eq 'stream_ready' -and ($cycle -ne 100 -or $count -le 13 -or !$stream)) -or
                    ($f.event -in @('stream_gone','surface_survived') -and $count -ne 13) -or
                    ($f.event -eq 'final' -and $count -ne 4)){throw '[Component.Evidence.Census] actual census differs from the selected component fixture.'}
                if($f.event -ne 'rig_pending' -and ($f.p -ne '0' -or $f.e -ne '0' -or $f.r -ne '0' -or $f.q -ne '0')){throw '[Component.Evidence.Census] retained work after certified boundary.'}
                $lastCensus=$f.event;$census[$lastCensus]=@{Components=$f}
            }
            resources {
                if(!$lastCensus -or $census[$lastCensus].Resources){throw '[Component.Evidence.Census] unbound/duplicate resources.'}
                foreach($name in @('t','m','c')){[void](Get-ComponentNumber $f $name 64)}
                [void](Get-ComponentNumber $f held 3)
                [void](Get-ComponentNumber $f gpu $(if($Platform -eq 'Windows'){256MB}else{128MB}))
                [void](Get-ComponentNumber $f ret $(if($Platform -eq 'Windows'){64MB}else{32MB}))
                if($lastCensus -eq 'final' -and ($f.held -ne '0' -or $f.ret -ne '0')){throw '[Component.Evidence.Census] outstanding final GPU/packet ownership.'}
                $census[$lastCensus].Resources=$f
            }
            assets {
                if(!$lastCensus -or !$census[$lastCensus].Resources -or $census[$lastCensus].Assets){throw '[Component.Evidence.Census] unbound/duplicate assets.'}
                foreach($name in @('materials','textures','scopes','demands','requests')){[void](Get-ComponentNumber $f $name 1024)}
                $census[$lastCensus].Assets=$f
            }
            memory {
                if(!$lastCensus -or !$census[$lastCensus].Assets -or $census[$lastCensus].Memory){throw '[Component.Evidence.Census] unbound/duplicate memory.'}
                [void](Get-ComponentNumber $f native 8MB);[void](Get-ComponentNumber $f plan 4MB);[void](Get-ComponentNumber $f metadata 4MB)
                if(!$f.native -or $f.native -eq '0' -or $f.plan -ne '0'){throw '[Component.Evidence.Census] invalid retained main native/plan accounting.'}
                $census[$lastCensus].Memory=$f
            }
            {$_ -in @('camera_selected','camera_added','camera_removed')} {$camera+=@{Fields=$f;Index=$event.Index}}
            surface {
                $g=Get-ComponentNumber $f g;$d=Get-ComponentNumber $f d;[void](Get-ComponentNumber $f cycles 100)
                $key="$d`:$g";if(!$g -or !$d -or $surfaces.ContainsKey($key)){throw '[Component.Evidence.Surface] invalid/repeated generation.'};$surfaces[$key]=$true
            }
            stream_load {if($cycle -ne 100 -or $loading){throw '[Component.Evidence.Stream] invalid stream order.'};$loading=$true}
            stream_member {
                if(!$loading -or $stream -or $f.id -cnotmatch ('^'+[regex]::Escape($domain)+':[0-9]+:[1-9][0-9]*$') -or $identities.ContainsKey($f.id) -or $f.id -in $owners.Values){throw '[Component.Evidence.Stream] rebound stream member.'};$stream=$f.id
            }
            owners_closing {if($closing -or !$census.surface_survived -or $census.final){throw '[Component.Evidence.Order] premature owner close.'};$closing=$true}
            drain_target {
                if(!$closing -or $drainTarget -or $census.final){throw '[Component.Evidence.Fence] duplicate/unbound drain target.'}
                $drainTarget=Get-ComponentNumber $f submitted
                if(!$drainTarget){throw '[Component.Evidence.Fence] missing native drain target.'}
            }
            fences {
                if($fences -or !$closing -or !$census.final){throw '[Component.Evidence.Fence] duplicate/unbound final fence.'}
                $submitted=Get-ComponentNumber $f submitted;$completed=Get-ComponentNumber $f completed
                if(!$drainTarget -or $submitted -ne $drainTarget -or $completed -lt $submitted){throw '[Component.Evidence.Fence] outstanding native drain target.'};$fences=$f
            }
            done {
                if($done -or $cycle -ne 100 -or $stateIndex -or $awaitHooks -or $f.cycles -ne '100' -or $f.surface -ne '1' -or !$fences){throw '[Component.Evidence.Done] incomplete workload.'};$done=$true
            }
            default {throw '[Component.Evidence.Shape] unknown component event.'}
        }
    }
    if(!$done -or $census.Count -ne 5 -or !$census.final.Memory -or $surfaces.Count -lt 2 -or
        [uint64]$census.final.Memory.native -ge [uint64]$census.rig_pending.Memory.native -or
        $census.final.Resources.held -ne '0' -or $census.final.Resources.ret -ne '0'){throw '[Component.Evidence.Final] missing surface, population or certified resource drain.'}
    foreach($group in $groups){if([string]$group.Domain -cne $domain){throw '[Component.Evidence.Identity] retained diagnostics belong to a foreign registry domain.'}}
    $ready=@($events|Where-Object {$_.Stage -ceq 'Play.Census' -and $_.Message -cmatch '^event=Ready;'})
    if($ready.Count -ne 1 -or (Get-ComponentFields $ready[0].Message).domain -cne $domain){throw '[Component.Evidence.Identity] owners/components are not bound to the published native World.'}
    $expected=@('camera_selected:first','camera_added:unchanged','camera_selected:second','camera_removed:empty','camera_selected:first')
    if($camera.Count -ne $expected.Count){throw '[Component.Evidence.Camera] missing/duplicate camera actions.'}
    for($i=0;$i -lt $expected.Count;++$i) {
        $f=$camera[$i].Fields;$value=if($f.which){$f.which}elseif($f.selection){$f.selection}else{$f.expected_view}
        if($f.event+':'+$value -cne $expected[$i]){throw '[Component.Evidence.Camera] camera order/selection mismatch.'}
    }
    if($camera[0].Fields.ready_parts -ne '4'){throw '[Component.Evidence.Mesh] four qualified mesh parts missing.'}
    $budget=Get-ContentBudgetEvidence $Text $Platform $ProfileHash
    $fence=[regex]::Match($Text,'JetEngineGpuLifetimeProbe outcome=Success;[^\r\n]*nativePending=1;retained=1;discardResolved=1')
    $upload=[regex]::Match($Text,'JetEngineGpuUploadProbe outcome=Success;[^\r\n]*partialPending=1;finalResident=1')
    $draws=@($events|Where-Object Stage -CEQ 'Render.Content')
    $rig=@($draws|Where-Object {$_.Index -gt $camera[0].Index -and $_.Index -lt $camera[3].Index -and $_.Message -match '^items=4;rendered=4;loading=0;batches=[1-9][0-9]*$'})
    $empty=@($draws|Where-Object {$_.Index -gt $camera[3].Index -and $_.Index -lt $camera[4].Index -and $_.Message -match '^items=0;rendered=0;loading=0;batches=0$'})
    $missing=@();if(!$fence.Success){$missing+='Native incomplete-fence witness'};if(!$upload.Success){$missing+='Native upload witness'}
    if(!$rig.Count){$missing+='Submitted four-mesh scene'};if(!$empty.Count){$missing+='Submitted empty view between selected-camera removal and restoration'}
    [pscustomobject]@{Status=$(if($missing.Count){'Inconclusive'}else{'Passed'});Project=$Project;Platform=$Platform;Cycles=$cycle;Owners=$owners;
        SurfaceGenerations=@($surfaces.Keys);Final=$census.final;Fences=$fences;Budget=$budget;DiagnosticGroups=$groups.Count;
        NativeFence=$fence.Value;NativeUpload=$upload.Value;MissingObservations=$missing;VisualStatus='Pending inspection'}
}

function New-ComponentOutput([string]$Root,[string]$Requested,[string]$Name) {
    if(!$Requested){$Requested=Join-Path $Root ('Saved/Validation/014/'+$Name+'-'+[guid]::NewGuid().ToString('N'))}
    if(![IO.Path]::IsPathRooted($Requested)){$Requested=Join-Path $Root $Requested}
    $path=[IO.Path]::GetFullPath($Requested)
    if(Test-Path -LiteralPath $path){throw '[Component.Output] output already exists; every attempt requires a fresh directory.'}
    if($path.StartsWith($Root+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) {
        $relative=$path.Substring($Root.Length+1).Replace('\','/')+'/report.json'
        & git -C $Root check-ignore --quiet -- $relative
        if($LASTEXITCODE -ne 0){throw '[Component.Output] generated evidence inside the repository must use an ignored directory.'}
    } elseif($path.TrimEnd('\','/') -ieq $Root.TrimEnd('\','/')){throw '[Component.Output] repository root is not an output directory.'}
    [void](New-Item -ItemType Directory -Path $path)
    return $path
}
function Read-ComponentLog([string]$Path) {
    if(!(Test-Path -LiteralPath $Path)){return ''}
    $stream=[IO.File]::Open($Path,'Open','Read','ReadWrite');$reader=[IO.StreamReader]::new($stream)
    try{return $reader.ReadToEnd()}finally{$reader.Dispose()}
}
function Write-ComponentJson([string]$Path,$Value) {
    $stream=[IO.File]::Open($Path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::Read)
    $writer=[IO.StreamWriter]::new($stream,[Text.UTF8Encoding]::new($false))
    try{$writer.Write(($Value|ConvertTo-Json -Depth 24))}finally{$writer.Dispose()}
}
function Get-ComponentFileRecords([string]$Directory) {
    @(Get-ChildItem -LiteralPath $Directory -Recurse -File|Sort-Object FullName|ForEach-Object {@{Path=$_.FullName;Hash=(Get-FileHash -LiteralPath $_.FullName).Hash}})
}
function Get-ComponentFailureStatus([string]$Message) {
    if($Message -match '^\[Component\.(?:Evidence\.Loss|Transport|Timeout)\]'){return 'Inconclusive'}
    return 'Failed'
}
function Assert-ComponentShutdown([string]$Text,$Export=$null) {
    # Host lifecycle observations and Core runtime events have distinct names.
    # Require the host's completed session and, on Windows, its native certificate.
    $events=@([regex]::Matches($Text,'JetEngineLifecycle (\{(?:[^{}"\r\n]|"(?:\\.|[^"\\])*")*\})')|ForEach-Object {$_.Groups[1].Value|ConvertFrom-Json})
    $init=@($events|Where-Object {$_.stage -ceq 'session.init' -and $_.outcome -ceq 'success'})
    $closed=@($events|Where-Object {$_.stage -ceq 'session.shutdown' -and $_.outcome -ceq 'success'})
    if($init.Count -ne 1 -or $closed.Count -ne 1 -or !$init[0].sessionGeneration -or $init[0].sessionGeneration -ne $closed[0].sessionGeneration) {
        throw '[Component.Shutdown] actual initialized session lacks its certified native shutdown.'
    }
    if($Export) {
        $nativeInit=@($Export.events|Where-Object {$_.stage -ceq 'Initialize' -and $_.outcome -ceq 'Success'})
        $nativeClosed=@($Export.events|Where-Object {$_.stage -ceq 'FinalizeShutdown' -and $_.outcome -ceq 'Success'})
        if($nativeInit.Count -ne 1 -or $nativeClosed.Count -ne 1 -or
            $nativeInit[0].sessionGeneration -ne $init[0].sessionGeneration -or
            $nativeClosed[0].sessionGeneration -ne $closed[0].sessionGeneration) {
            throw '[Component.Shutdown] missing or mismatched native finalization certificate.'
        }
    }
}
function Invoke-ComponentEnvironment([hashtable]$Values,[scriptblock]$Action) {
    $previous=@{}
    foreach($key in $Values.Keys){$previous[$key]=[Environment]::GetEnvironmentVariable($key,'Process')}
    try {foreach($key in $Values.Keys){[Environment]::SetEnvironmentVariable($key,$Values[$key],'Process')}; & $Action}
    finally {foreach($key in $previous.Keys){[Environment]::SetEnvironmentVariable($key,$previous[$key],'Process')}}
}
function Invoke-ComponentProperties([scriptblock]$Adb,[hashtable]$Values,[scriptblock]$Action) {
    $previous=@{}
    foreach($key in $Values.Keys) {
        if($key -cnotmatch '^debug\.jetengine\.[a-z_]+$'){throw '[Component.Property] invalid property name.'}
        $previous[$key]=& $Adb @('shell','getprop',$key)
        if($previous[$key] -cnotmatch '^[A-Za-z0-9_.:-]*$'){throw '[Component.Property] unexpected previous property value.'}
    }
    try {foreach($key in $Values.Keys){[void](& $Adb @('shell',("setprop "+$key+" '"+$Values[$key]+"'")))}; & $Action}
    finally {
        $failures=@()
        foreach($key in $previous.Keys){try{[void](& $Adb @('shell',("setprop "+$key+" '"+$previous[$key]+"'")))}catch{$failures+=$_.Exception.Message}}
        if($failures.Count){throw ('[Component.Property] restoration failed: '+($failures -join '; '))}
    }
}
function Assert-ComponentDeviceSelection([string]$Serial,[string]$Kind,[int]$Port,$Facts=$null) {
    if($Serial -cnotmatch '^[A-Za-z0-9_.:-]+$' -or $Kind -notin @('MuMu','NativeArm64') -or $Port -lt 1 -or $Port -gt 65535){throw '[Component.Device] explicit DeviceSerial, DeviceKind and AdbServerPort required.'}
    if($Facts -and ($Facts.Abis -notmatch '(?:^|,)arm64-v8a(?:,|$)' -or $Facts.Api -notmatch '^[0-9]+$' -or [int]$Facts.Api -lt 31 -or
        ($Kind -eq 'NativeArm64' -and ($Facts.Abis -notmatch '^arm64-v8a(?:,|$)' -or $Facts.Kernel -cne 'aarch64' -or $Facts.NativeBridge -notin @('','0'))))) {
        throw '[Component.Device] selected ABI/API/kernel/native-bridge does not match the declared device kind.'
    }
}
function Get-ComponentBinding([string]$Root,[string]$Platform,[string]$Configuration,[string]$Project) {
    $graph=& (Join-Path $Root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform $Platform -Project $Project -CompositionProfile LevelStreaming
    $receipt=Assert-JetBuildReceipt $Root $Platform $Configuration $graph
    $manifestPath=Join-Path (Split-Path -Parent $receipt.Composition.Generated) 'cooked/manifest.json'
    $manifest=Read-JetJson $manifestPath
    $level=if($Project -eq 'Sandbox'){'52e884c6-8a87-4284-975e-d1cf8031f086'}else{'7efbcc78-19ef-4b57-a1b2-6bb13578f087'}
    if($manifest.SchemaVersion -ne 2 -or $manifest.Profile -cne "LevelStreaming-$Platform" -or $level -cnotin $manifest.LevelRoots -or
        @($manifest.Assets|Where-Object {$_.Id -ceq $level -and $_.Kind -eq 5}).Count -ne 1){throw '[Component.Binding] selected manifest lacks the component Level.'}
    $packagedCookedRoot=Split-Path -Parent $manifestPath
    if($Platform -eq 'Android') {
        $packagedCookedRoot=Join-Path $Root ($graph.Outputs.StagingRoot+'/assets/Cooked')
        Assert-ComponentPackagedCatalog $manifestPath $packagedCookedRoot $Project
    }
    $paths=@($receipt.ProductionArtifact.Path,$receipt.Composition.Descriptor,$receipt.Composition.Header,$receipt.Composition.Generated,
        (Join-Path $Root 'Scripts/Build/JetEngineModules.psd1'),(Join-Path $Root 'Docs/Validation/resource-budgets.md'),
        (Get-JetBuildReceiptPath $Root $Platform $Configuration $graph))
    $paths+=@(Get-ChildItem -LiteralPath (Split-Path -Parent $manifestPath) -Recurse -File|ForEach-Object FullName)
    if($Platform -eq 'Android'){$paths+=@(Get-ChildItem -LiteralPath $packagedCookedRoot -Recurse -File|ForEach-Object FullName)}
    $files=@($paths|Sort-Object -Unique|ForEach-Object {@{Path=$_;Hash=(Get-FileHash -LiteralPath $_).Hash}})
    @{Source=Get-JetSourceIdentity $Root;Platform=$Platform;Configuration=$Configuration;Project=$Project;Composition=$receipt.Composition;
        ProfileHash=(Get-FileHash -LiteralPath (Join-Path $Root 'Docs/Validation/resource-budgets.md')).Hash;
        Artifact=$receipt.ProductionArtifact;Manifest=$manifestPath;PackagedCookedRoot=$packagedCookedRoot;ComponentLevel=$level;Files=$files;BuildReceipt=$receipt;Graph=$graph}
}
function Assert-ComponentBinding($Binding,$Source,[string]$ProfilePath) {
    foreach($key in @('Revision','BuildFingerprint','DirtyFingerprint')) {
        if(!$Binding.Source[$key] -or $Binding.Source[$key] -cne $Source[$key]){throw '[Component.Binding] source changed during the attempt.'}
    }
    if($Binding.Platform -notin @('Windows','Android') -or $Binding.Composition.Profile -cne 'LevelStreaming' -or
        $Binding.Composition.Project -cne $Binding.Project -or $Binding.ProfileHash -cnotmatch '^[A-F0-9]{64}$' -or
        (Get-FileHash -LiteralPath $ProfilePath).Hash -cne $Binding.ProfileHash -or !@($Binding.Files).Count){throw '[Component.Binding] profile/composition drift.'}
    foreach($file in $Binding.Files) {
        if(!$file.Path -or $file.Hash -cnotmatch '^[A-F0-9]{64}$' -or !(Test-Path -LiteralPath $file.Path -PathType Leaf) -or
            (Get-FileHash -LiteralPath $file.Path).Hash -cne $file.Hash){throw '[Component.Binding] hashed input/artifact drift.'}
    }
    if(@($Binding.Files|Where-Object {$_.Path -ceq $Binding.Artifact.Path -and $_.Hash -ceq $Binding.Artifact.Hash}).Count -ne 1){throw '[Component.Binding] selected production artifact is unbound.'}
}
function Assert-ComponentPackagedCatalog([string]$Manifest,[string]$CookedRoot,[string]$Project) {
    # StageCookedFixtures publishes payloads, a runtime manifest and the exact
    # selected project catalog. The cooker's diagnostic index is not packaged.
    $catalog=Join-Path $CookedRoot ('Catalogs/'+$Project+'.json')
    $runtime=Join-Path $CookedRoot 'manifest.json'
    if(!(Test-Path -LiteralPath $catalog -PathType Leaf) -or !(Test-Path -LiteralPath $runtime -PathType Leaf) -or
        (Get-FileHash -LiteralPath $catalog).Hash -cne (Get-FileHash -LiteralPath $Manifest).Hash){
        throw '[Component.Package] staged catalog does not match the selected composition.'
    }
    $selectedJson=Get-Content -LiteralPath $Manifest -Raw|ConvertFrom-Json|ConvertTo-Json -Depth 20 -Compress
    $runtimeJson=Get-Content -LiteralPath $runtime -Raw|ConvertFrom-Json|ConvertTo-Json -Depth 20 -Compress
    if($selectedJson -cne $runtimeJson){throw '[Component.Package] staged runtime manifest differs from the selected catalog.'}
}
function Assert-ComponentApkContent([string]$Apk,[string]$CookedRoot) {
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive=[IO.Compression.ZipFile]::OpenRead($Apk)
    try {
        $names=@($archive.Entries|ForEach-Object FullName)
        if(@($names|Group-Object|Where-Object Count -ne 1).Count -or 'lib/arm64-v8a/libForgeGame.so' -cnotin $names -or
            @($names|Where-Object {$_ -match '^lib/' -and $_ -notmatch '^lib/arm64-v8a/'}).Count){throw '[Component.Package] duplicate entries or wrong native ABI.'}
        if(!$archive.GetEntry('lib/arm64-v8a/libForgeGame.so').Length){throw '[Component.Package] empty native library.'}
        $expected=@(Get-ChildItem -LiteralPath $CookedRoot -Recurse -File|ForEach-Object {'assets/Cooked/'+$_.FullName.Substring($CookedRoot.Length+1).Replace('\','/')})
        $actual=@($names|Where-Object {$_ -cmatch '^assets/Cooked/' -and ! $_.EndsWith('/')})
        if(@(Compare-Object $expected $actual -CaseSensitive).Count){throw '[Component.Package] selected cooked inventory differs from the APK.'}
        foreach($name in $expected) {
            $entry=$archive.GetEntry($name);$stream=$entry.Open();$sha=[Security.Cryptography.SHA256]::Create()
            try{$hash=([BitConverter]::ToString($sha.ComputeHash($stream))).Replace('-','')}finally{$stream.Dispose();$sha.Dispose()}
            $source=Join-Path $CookedRoot $name.Substring('assets/Cooked/'.Length)
            if((Get-FileHash -LiteralPath $source).Hash -cne $hash){throw '[Component.Package] selected cooked bytes differ from the APK.'}
        }
    } finally {$archive.Dispose()}
}

# Synthetic controls never open a game or contact ADB. Their result is fixture
# coverage of this assessor, not a production/device acceptance receipt.
function New-ComponentEvidenceFixture([string]$Project='Sandbox') {
    $stage=if($Project -eq 'Sandbox'){'Sandbox.ComponentProbe'}else{'Validation.ComponentProbe'}
    $lines=[Collections.Generic.List[string]]::new()
    $emit={param([string]$Message,[string]$Stage=$stage)
        $lines.Add('JetEngineGameDiagnostic '+(@{schema=1;stage=$Stage;message=$Message;sessionGeneration=1;worldGeneration=1;surfaceGeneration=1}|ConvertTo-Json -Compress))
    }
    $census={param([string]$Name,[int]$Count,[int]$Pending=0)
        & $emit "event=$Name;c=$Count;p=$Pending;e=0;r=0;q=$Pending"
        & $emit 'event=resources;t=0;m=0;c=0;held=0;gpu=0;ret=0'
        & $emit 'event=assets;materials=0;textures=0;scopes=3;demands=0;requests=1'
        & $emit ('event=memory;native='+$(if($Name -eq 'final'){100}else{1000})+';plan=0;metadata=20000')
    }
    & $emit ('event=Ready;domain=9;session=1;world=4:1;objects=3;prepare=3;start=3;nativeBytes=1000;metadataBytes=20000') 'Play.Census'
    & $emit 'event=owner;i=0;id=9:10:1'; & $emit 'event=owner;i=1;id=9:11:1'
    & $census rig_pending 13 5
    & $emit 'event=surface;g=1;d=1;cycles=0'
    & $emit 'event=camera_selected;which=first;ready_parts=4'
    & $emit 'items=4;rendered=4;loading=0;batches=1' 'Render.Content'
    for($n=0;$n -lt 100;++$n) {
        foreach($state in @('Pending','Ready','Ending','Expired')){& $emit "event=state;n=$n;s=$state;id=9:200:$($n+1)"}
        $h=$n+1;& $emit "event=hooks;n=$h;p=$h;s=$h;t=$h;r=$h"
    }
    & $emit 'event=camera_added;selection=unchanged'; & $emit 'event=camera_selected;which=second'
    & $emit 'event=camera_removed;expected_view=empty'
    & $emit 'items=0;rendered=0;loading=0;batches=0' 'Render.Content'
    & $emit 'event=camera_selected;which=first'; & $emit 'event=stream_load'; & $emit 'event=stream_member;id=9:900:1'
    & $census stream_ready 16; & $census stream_gone 13
    & $emit 'event=surface;g=2;d=1;cycles=100'
    & $census surface_survived 13; & $emit 'event=owners_closing'; & $emit 'event=drain_target;submitted=300'; & $census final 4
    & $emit 'event=fences;submitted=300;completed=300'; & $emit 'event=done;cycles=100;surface=1'
    $lines.Add('JetEngineGpuLifetimeProbe outcome=Success;epoch=1;nativePending=1;retained=1;discardResolved=1')
    $lines.Add('JetEngineGpuUploadProbe outcome=Success;epoch=1;partialPending=1;finalResident=1')
    $lines.Add('JetEngineResources profile='+('A'*64)+';cpuAllocated=64;gpuAllocated=64;gpuResident=64;gpuUploading=0;gpuRetiring=0;gpuPeak=64;uploadFrame=0;pendingUploads=0;demands=0;cacheHits=1;cpuAssetPeak=64;cpuIoPeak=64;cpuUploadPeak=0;gpuRetiringPeak=0;submitted=300;completed=300;ioPending=0;ioPeak=1;assetPending=0')
    $text=($lines -join "`n")+"`n"
    $critical=@();$sequence=0
    foreach($event in @(Get-ComponentLogEvents $text)) {
        if($event.Stage -ceq $stage) {$critical+=@{sequence=++$sequence;stage=$event.Stage;message=$event.Message;sessionGeneration=1;worldGeneration=1;surfaceGeneration=1;outcome=0}}
        elseif($event.Stage -eq 'Play.Census') {
            $payload='stage=Play.Census;message='+$event.Message;$count=[int][Math]::Ceiling($payload.Length/48.0)
            for($i=0;$i -lt $count;++$i){$part=$payload.Substring($i*48,[Math]::Min(48,$payload.Length-$i*48))
                $critical+=@{sequence=++$sequence;stage='Probe.ContextPart';message="g=9:1;p=$i/$count;$part";sessionGeneration=1;worldGeneration=1;surfaceGeneration=1;outcome=0}
            }
        }
    }
    @{Text=$text;Export=@{diagnosticsInconclusive=$false;criticalDropped=0;coreRetention=@{criticalDropped=0;criticalTruncated=0};coreCritical=$critical}}
}
function Test-ComponentEvidence {
    $lifecycle='JetEngineLifecycle {"stage":"session.init","outcome":"success","sessionGeneration":1}'+"`n"+
        'JetEngineLifecycle {"stage":"session.shutdown","outcome":"success","sessionGeneration":1}'
    $certificate=@{events=@(@{stage='Initialize';outcome='Success';sessionGeneration=1},@{stage='FinalizeShutdown';outcome='Success';sessionGeneration=1})}
    Assert-ComponentShutdown $lifecycle
    Assert-ComponentShutdown $lifecycle $certificate
    foreach($control in @('HostMissing','HostForeign','NativeMissing','NativeForeign','NativeFailure')) {
        $text=$lifecycle;$native=ConvertTo-JetHashtable ($certificate|ConvertTo-Json -Depth 6|ConvertFrom-Json)
        switch($control) {
            HostMissing {$text=$text.Replace('session.shutdown','session.pending')}
            HostForeign {$text=$text.Replace('"stage":"session.shutdown","outcome":"success","sessionGeneration":1','"stage":"session.shutdown","outcome":"success","sessionGeneration":2')}
            NativeMissing {$native.events=@($native.events|Select-Object -First 1)}
            NativeForeign {$native.events[1].sessionGeneration=2}
            NativeFailure {$native.events[1].outcome='Failure'}
        }
        $rejected=$false;try{Assert-ComponentShutdown $text $native}catch{$rejected=$_.Exception.Message -like '[[]Component.Shutdown]*'}
        if(!$rejected){throw "[Component.SelfTest] accepted uncertified shutdown $control."}
    }
    $failureEvent=@(Get-ComponentLogEvents 'JetEngineInputConsumer event=Frame;stage=Sandbox.ComponentProbe;message=failed;stage=Play.Failure')
    if($failureEvent.Count -ne 1 -or $failureEvent[0].Stage -cne 'Play.Failure'){throw '[Component.SelfTest] nested failure stage masked the actual sink stage.'}
    foreach($project in @('Sandbox','ContentValidation')) {
        $fixture=New-ComponentEvidenceFixture $project
        foreach($platform in @('Windows','Android')) {
            $result=Assert-ComponentProduction $fixture.Text $project $platform ('A'*64) $fixture.Export
            if($result.Status -ne 'Passed' -or $result.Cycles -ne 100){throw '[Component.SelfTest] positive fixture failed.'}
            $persisted=$result|ConvertTo-Json -Depth 24|ConvertFrom-Json
            if($persisted.Owners.'0' -cne '9:10:1' -or $persisted.Owners.'1' -cne '9:11:1'){
                throw '[Component.SelfTest] successful production observation cannot round-trip its owner identities.'
            }
        }
        $desktop=[regex]::Replace($fixture.Text,'JetEngineGameDiagnostic (\{[^\r\n]+\})',{
            param($match)
            $event=$match.Groups[1].Value|ConvertFrom-Json
            'JetEngineInputConsumer '+$event.message+';stage='+$event.stage
        })
        if((Assert-ComponentProduction $desktop $project Windows ('A'*64) $fixture.Export).Status -ne 'Passed'){throw '[Component.SelfTest] desktop text-channel fixture failed.'}
    }
    $fixture=New-ComponentEvidenceFixture
    # Frames continue to submit after the recorded close watermark. Completion
    # may pass that watermark without ever catching the newest submission.
    $ahead=$fixture.Text.Replace('event=fences;submitted=300;completed=300','event=fences;submitted=300;completed=301')
    if((Assert-ComponentProduction $ahead Sandbox Android ('A'*64)).Status -ne 'Passed'){throw '[Component.SelfTest] completed close watermark rejected.'}
    $badTexts=@{
        DuplicateHooks=$fixture.Text.Replace('event=hooks;n=1;p=1;s=1;t=1;r=1','event=hooks;n=1;p=2;s=1;t=1;r=1')
        IncompleteCycles=$fixture.Text.Replace('event=state;n=99;s=Expired','event=state;n=98;s=Expired')
        IdentityRebinding=$fixture.Text.Replace('id=9:200:2','id=9:200:1')
        CrossDomain=$fixture.Text.Replace('id=9:200:2','id=8:200:2')
        FinalCensus=$fixture.Text.Replace('event=final;c=4','event=final;c=5')
        ProfileDrift=$fixture.Text.Replace(('profile='+('A'*64)),('profile='+('B'*64)))
        CounterOverflow=$fixture.Text.Replace('submitted=300;completed=300','submitted=18446744073709551616;completed=300')
        OutstandingFence=$fixture.Text.Replace('event=fences;submitted=300;completed=300','event=fences;submitted=300;completed=299')
        ChangedDrainTarget=$fixture.Text.Replace('event=drain_target;submitted=300','event=drain_target;submitted=299')
        MissingDrainTarget=$fixture.Text.Replace('event=drain_target;submitted=300','event=drain_target;submitted=0')
        Loss=$fixture.Text+"`nJetEngine diagnostics export Inconclusive: sink failure."
        DuplicateMarker=$fixture.Text+"`n"+(@($fixture.Text -split "`n"|Where-Object {$_ -match 'event=hooks;n=1;'})[0])
    }
    foreach($name in $badTexts.Keys) {
        $rejected=$false;try{[void](Assert-ComponentProduction $badTexts[$name] Sandbox Android ('A'*64))}catch{$rejected=$_.Exception.Message -match '^\[(?:Component|Content)\.'}
        if(!$rejected){throw "[Component.SelfTest] accepted $name."}
    }
    foreach($name in @('CriticalDrop','Truncation','ExportLoss','MissingCritical','ContextMismatch')) {
        $export=ConvertTo-JetHashtable ($fixture.Export|ConvertTo-Json -Depth 12|ConvertFrom-Json)
        switch($name) {
            CriticalDrop {$export.coreRetention.criticalDropped=1}
            Truncation {$export.coreRetention.criticalTruncated=1}
            ExportLoss {$export.diagnosticsInconclusive=$true}
            MissingCritical {$export.coreCritical=@($export.coreCritical|Select-Object -SkipLast 1)}
            ContextMismatch {$export.coreCritical[0].message=$export.coreCritical[0].message.Replace('domain=9','domain=8')}
        }
        $rejected=$false;try{[void](Assert-ComponentProduction $fixture.Text Sandbox Windows ('A'*64) $export)}catch{$rejected=$true}
        if(!$rejected){throw "[Component.SelfTest] accepted $name."}
    }
    foreach($missing in @('JetEngineGpuLifetimeProbe','JetEngineGpuUploadProbe','items=0;rendered=0;loading=0;batches=0')) {
        $result=Assert-ComponentProduction ($fixture.Text.Replace($missing,'Unavailable')) Sandbox Android ('A'*64)
        if($result.Status -ne 'Inconclusive'){throw '[Component.SelfTest] missing native observation became Passed.'}
    }
    # Real envelope shape, including UTF-8 byte lengths and delimiter-bearing detail.
    $key='health';$type='Fixture';$stage='Update';$message='caf'+[char]0xe9+';detail'
    $payload='v=1;s=7;c=1;r=0;k=6;t=7;l=6;m='+[Text.Encoding]::UTF8.GetByteCount($message)+';owner=9:a:1;component=9:b:1;'+$key+$type+$stage+$message
    $parts=@();$chunks=@();$chunk=''
    foreach($character in $payload.ToCharArray()){if([Text.Encoding]::UTF8.GetByteCount($chunk+[string]$character) -gt 48){$chunks+=,$chunk;$chunk=''};$chunk+=$character};$chunks+=,$chunk
    for($i=0;$i -lt $chunks.Count;++$i){$parts+=@{Stage='Component.Part';Message="g=9:1;p=$i/$($chunks.Count);$($chunks[$i])";Sequence=$i+1;Session=1;World=1;Surface=1}}
    if(@(Assert-ComponentDiagnosticGroups $parts).Count -ne 1){throw '[Component.SelfTest] valid failure group rejected.'}
    if(@(Assert-ComponentDiagnosticGroups (@($parts)+@($parts))).Count -ne 1){throw '[Component.SelfTest] identical native re-export was not deduplicated.'}
    $otherPayload=$payload.Replace('owner=9:','owner=a:').Replace('component=9:','component=a:');$offset=0;$other=@()
    for($i=0;$i -lt $chunks.Count;++$i){$next=$parts[$i].Clone();$next.Session=2;$length=$chunks[$i].Length
        $next.Message="g=a:1;p=$i/$($chunks.Count);"+$otherPayload.Substring($offset,$length);$offset+=$length;$other+=,$next}
    if(@(Assert-ComponentDiagnosticGroups (@($parts)+$other)).Count -ne 2){throw '[Component.SelfTest] distinct registry domains shared a failure-serial namespace.'}
    foreach($name in @('Missing','Duplicate','Conflict','CrossDomain','CrossSerial','WorldMix','SerialReuse','Exhausted','Loss','Bytes','Count','InvalidUtf8')) {
        $bad=ConvertTo-JetHashtable ($parts|ConvertTo-Json -Depth 8|ConvertFrom-Json)
        switch($name) {
            Missing {$bad=@($bad|Select-Object -SkipLast 1)}
            Duplicate {$copy=$bad[0].Clone();$copy.Sequence=999;$bad+=,$copy}
            Conflict {$copy=$bad[0].Clone();$copy.Message+='x';$bad+=,$copy}
            CrossDomain {$bad[1].Message=$bad[1].Message.Replace('g=9:1','g=a:1')}
            CrossSerial {$bad[1].Message=$bad[1].Message.Replace('g=9:1','g=9:2')}
            WorldMix {$bad[1].World=2}
            SerialReuse {$copy=@($bad|ForEach-Object {$next=$_.Clone();$next.World=2;$next.Sequence+=100;$next});$bad+=$copy}
            Exhausted {$bad[0].Message=$bad[0].Message.Replace('g=9:1','g=9:ffffffffffffffff')}
            Loss {$bad+=@{Stage='Component.Loss';Message='serial exhausted'}}
            Bytes {$bad[0].Message+='x'*49}
            Count {$bad[1].Message=$bad[1].Message.Replace('/'+$chunks.Count+';','/16;')}
            InvalidUtf8 {$bad[0].Message+=[char]0xd800}
        }
        $rejected=$false;try{[void](Assert-ComponentDiagnosticGroups $bad)}catch{$rejected=$true}
        if(!$rejected){throw "[Component.SelfTest] accepted diagnostic $name."}
    }
    Write-Host '[PASS] Component evidence fixtures: two consumers, 100 cycles, census, native observations, critical export and diagnostic group rejection controls; synthetic only.'
}
function Test-ComponentRunnerControls([string]$Root) {
    $output=New-ComponentOutput $Root '' 'production-runner-fixtures'
    $rejected=$false;try{[void](New-ComponentOutput $Root $output 'unused')}catch{$rejected=$true};if(!$rejected){throw '[Component.SelfTest] reused output accepted.'}
    $variable='JETENGINE_COMPONENT_PROBE';$original=[Environment]::GetEnvironmentVariable($variable,'Process')
    try {
        [Environment]::SetEnvironmentVariable($variable,'fixture-original','Process')
        try{Invoke-ComponentEnvironment @{$variable='1'} {throw 'fixture failure'}}catch{if($_.Exception.Message -ne 'fixture failure'){throw}}
        if([Environment]::GetEnvironmentVariable($variable,'Process') -cne 'fixture-original'){throw '[Component.SelfTest] environment was not restored.'}
    } finally {[Environment]::SetEnvironmentVariable($variable,$original,'Process')}
    $properties=@{'debug.jetengine.component_probe'='old';'debug.jetengine.lifecycle_action'=''};$calls=[Collections.Generic.List[string]]::new()
    $fixtureAdb={param([string[]]$Arguments)
        $calls.Add($Arguments -join ' ')
        if($Arguments[1] -eq 'getprop'){return $properties[$Arguments[2]]}
        if($Arguments[1] -match "^setprop ([a-z._]+) '([A-Za-z0-9_.:-]*)'$" -and $properties.ContainsKey($Matches[1])){$properties[$Matches[1]]=$Matches[2];return}
        throw '[Component.SelfTest] unexpected device mutation.'
    }
    try{Invoke-ComponentProperties $fixtureAdb @{'debug.jetengine.component_probe'='1';'debug.jetengine.lifecycle_action'='surface:fixture'} {throw 'fixture failure'}}catch{if($_.Exception.Message -ne 'fixture failure'){throw}}
    if($properties['debug.jetengine.component_probe'] -cne 'old' -or $properties['debug.jetengine.lifecycle_action'] -cne '' -or $calls.Count -ne 6){throw '[Component.SelfTest] device properties were not restored.'}
    $partial=@{Fail=$true}
    $failingAdb={param([string[]]$Arguments)
        if($partial.Fail -and $Arguments[1] -match '^setprop '){$partial.Fail=$false;throw 'fixture property set failure'}
        & $fixtureAdb $Arguments
    }
    try{Invoke-ComponentProperties $failingAdb @{'debug.jetengine.component_probe'='1';'debug.jetengine.lifecycle_action'='surface:fixture'} {throw '[Component.SelfTest] action ran after failed property setup.'}}catch{if($_.Exception.Message -ne 'fixture property set failure'){throw}}
    if($properties['debug.jetengine.component_probe'] -cne 'old' -or $properties['debug.jetengine.lifecycle_action'] -cne ''){throw '[Component.SelfTest] partial property setup was not restored.'}
    foreach($selection in @(@('','MuMu',5061),@('serial','',5061),@('serial','MuMu',0),@('serial;inject','MuMu',5061))) {
        $rejected=$false;try{Assert-ComponentDeviceSelection $selection[0] $selection[1] $selection[2]}catch{$rejected=$true};if(!$rejected){throw '[Component.SelfTest] implicit/invalid device selection accepted.'}
    }
    if((Get-ComponentFailureStatus '[Component.Evidence.Loss] missing detail') -ne 'Inconclusive' -or
        (Get-ComponentFailureStatus '[Component.Binding] hash changed') -ne 'Failed'){throw '[Component.SelfTest] loss/drift outcome meaning changed.'}
    Assert-ComponentDeviceSelection serial MuMu 5061 @{Abis='x86_64,arm64-v8a';Api='32';Kernel='x86_64';NativeBridge='libhoudini.so'}
    $rejected=$false;try{Assert-ComponentDeviceSelection serial NativeArm64 5061 @{Abis='x86_64,arm64-v8a';Api='32';Kernel='x86_64';NativeBridge='libhoudini.so'}}catch{$rejected=$true}
    if(!$rejected){throw '[Component.SelfTest] bridge execution accepted as physical ARM64.'}
    $profile=Join-Path $output 'profile.txt';$artifact=Join-Path $output 'artifact.bin'
    [IO.File]::WriteAllText($profile,'fixture profile');[IO.File]::WriteAllText($artifact,'fixture artifact')
    $source=@{Revision='fixture';BuildFingerprint='B'*64;DirtyFingerprint='D'*64}
    $binding=@{Source=$source;Platform='Windows';Project='Sandbox';Composition=@{Profile='LevelStreaming';Project='Sandbox'};
        ProfileHash=(Get-FileHash $profile).Hash;Artifact=@{Path=$artifact;Hash=(Get-FileHash $artifact).Hash};Files=@(@{Path=$artifact;Hash=(Get-FileHash $artifact).Hash})}
    Assert-ComponentBinding $binding $source $profile
    foreach($mutation in @('Source','Profile','Artifact','Composition')) {
        $bad=ConvertTo-JetHashtable ($binding|ConvertTo-Json -Depth 8|ConvertFrom-Json)
        switch($mutation){Source {$bad.Source.Revision='other'} Profile {$bad.ProfileHash='F'*64} Artifact {$bad.Files[0].Hash='F'*64} Composition {$bad.Composition.Profile='Legacy'}}
        $rejected=$false;try{Assert-ComponentBinding $bad $source $profile}catch{$rejected=$true};if(!$rejected){throw "[Component.SelfTest] accepted $mutation drift."}
    }
    # The published runtime inventory differs deliberately from cooker outputs.
    $selectedManifest=Join-Path $output 'selected.json'
    [IO.File]::WriteAllText($selectedManifest,'{"SchemaVersion":2,"Assets":[]}')
    $published=Join-Path $output 'published';[void](New-Item -ItemType Directory -Path (Join-Path $published 'Catalogs'))
    $catalog=Join-Path $published 'Catalogs/Sandbox.json';Copy-Item -LiteralPath $selectedManifest -Destination $catalog
    $runtimeManifest=Join-Path $published 'manifest.json'
    [IO.File]::WriteAllText($runtimeManifest,"{`n  `"SchemaVersion`": 2,`n  `"Assets`": []`n}")
    Assert-ComponentPackagedCatalog $selectedManifest $published Sandbox
    foreach($control in @('Catalog','Manifest','MissingCatalog')) {
        Copy-Item -LiteralPath $selectedManifest -Destination $catalog -Force
        Copy-Item -LiteralPath $selectedManifest -Destination $runtimeManifest -Force
        if($control -eq 'Catalog'){[IO.File]::WriteAllText($catalog,'{"SchemaVersion":1,"Assets":[]}')}
        if($control -eq 'Manifest'){[IO.File]::WriteAllText($runtimeManifest,'{"SchemaVersion":2,"Assets":[1]}')}
        if($control -eq 'MissingCatalog'){Remove-Item -LiteralPath $catalog}
        $rejected=$false;try{Assert-ComponentPackagedCatalog $selectedManifest $published Sandbox}catch{$rejected=$true}
        if(!$rejected){throw "[Component.SelfTest] accepted staged catalog drift $control."}
    }
    # APK selection is verified against exact published bytes, not just asset IDs.
    $cooked=Join-Path $output 'cooked';[void](New-Item -ItemType Directory -Path $cooked)
    [IO.File]::WriteAllText((Join-Path $cooked 'manifest.json'),'fixture manifest')
    [IO.File]::WriteAllText((Join-Path $cooked 'part.jec'),'fixture cooked bytes')
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    foreach($mutation in @('Valid','MissingAbi','EmptyAbi','WrongAbi','Extra','Corrupt','Duplicate')) {
        $apk=Join-Path $output ($mutation+'.apk')
        $archive=[IO.Compression.ZipFile]::Open($apk,[IO.Compression.ZipArchiveMode]::Create)
        try {
            $native=if($mutation -eq 'WrongAbi'){'lib/x86_64/libForgeGame.so'}else{'lib/arm64-v8a/libForgeGame.so'}
            $entries=@{'assets/Cooked/manifest.json'='fixture manifest';'assets/Cooked/part.jec'='fixture cooked bytes'}
            if($mutation -ne 'MissingAbi'){$entries[$native]='fixture native'}
            if($mutation -eq 'EmptyAbi'){$entries[$native]=''}
            if($mutation -eq 'Extra'){$entries['assets/Cooked/extra.jec']='extra'}
            if($mutation -eq 'Corrupt'){$entries['assets/Cooked/part.jec']='changed'}
            foreach($name in $entries.Keys){$writer=[IO.StreamWriter]::new($archive.CreateEntry($name).Open());try{$writer.Write($entries[$name])}finally{$writer.Dispose()}}
            if($mutation -eq 'Duplicate'){[void]$archive.CreateEntry('assets/Cooked/part.jec')}
        } finally {$archive.Dispose()}
        $rejected=$false;try{Assert-ComponentApkContent $apk $cooked}catch{$rejected=$true}
        if(($mutation -eq 'Valid' -and $rejected) -or ($mutation -ne 'Valid' -and !$rejected)){throw "[Component.SelfTest] package $mutation mismatch."}
    }
    $catalog=Import-PowerShellDataFile -LiteralPath (Join-Path $Root 'Scripts/Build/JetEngineModules.psd1')
    $allSources=@($catalog.Targets|ForEach-Object {$_.Common.Sources})
    foreach($project in @('Sandbox','ContentValidation')) {
        foreach($source in @("Projects/$project/Source/$project/Private/${project}ComponentProbe.cpp", "Projects/$project/Source/$project/Tests/${project}ComponentTests.cpp", "Projects/$project/Source/$project/Tests/${project}ComponentProbeTests.cpp")) {
            if(@($allSources|Where-Object {$_ -ceq $source}).Count -ne 1){throw '[Component.SelfTest] component production/consumer sources must have one catalog owner.'}
        }
    }
    # Exercise the real entry points' early failure/report paths. These modes
    # must finish before a build, native launch, package install or ADB call.
    foreach($name in @('WindowsRelease','AndroidMissingSelection')) {
        $directory=Join-Path $output $name
        $script=if($name -eq 'WindowsRelease'){'component-production-windows.ps1'}else{'component-production-android.ps1'}
        $arguments=@('-NoProfile','-ExecutionPolicy','Bypass','-File',(Join-Path $PSScriptRoot $script),'-OutputDirectory',$directory)
        if($name -eq 'WindowsRelease'){$arguments+=@('-Configuration','Release')}
        $rejected=$false;try{[void](Invoke-PlayCommand 'powershell.exe' $arguments 30)}catch{$rejected=$true}
        $result=Read-JetJson (Join-Path $directory 'report.json')
        $expected=if($name -eq 'WindowsRelease'){'Inconclusive'}else{'Failed'}
        if(!$rejected -or $result.Status -cne $expected -or !$result.Error){throw '[Component.SelfTest] early runner failure did not preserve its actual outcome.'}
    }
    Write-Host '[PASS] Component runner fixtures: immutable output, failure-path environment/property restoration, explicit device/bridge selection and source/profile/artifact binding; no process/device run.'
}
