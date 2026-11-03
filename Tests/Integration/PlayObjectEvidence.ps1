# Generic managed observations; project rules stay in their own game modules.
function Get-PlayEvents([string]$Text) {
    $events=@()
    $json=@([regex]::Matches($Text,'JetEngineGameDiagnostic (\{[^\r\n]+\})'))
    if($json.Count){foreach($match in $json){$event=$match.Groups[1].Value|ConvertFrom-Json;$events+=@{Stage=$event.stage;Message=$event.message}}}
    else{foreach($match in [regex]::Matches($Text,'JetEngineInputConsumer ([^\r\n]*);stage=([^;\r\n]+)')){$events+=@{Stage=$match.Groups[2].Value;Message=$match.Groups[1].Value}}}
    foreach($event in $events){
        if($event.Message.Length -gt 511){throw '[Play.Evidence] unbounded observation.'}
        $fields=@{}
        foreach($part in $event.Message.Split(';')){if($part -match '^([A-Za-z]+)=(.*)$'){
            if($fields.ContainsKey($Matches[1])){throw '[Play.Evidence] duplicate field.'};$fields[$Matches[1]]=$Matches[2]
        }}
        $event.Fields=$fields
        $event
    }
}
function Assert-PlayProduction([string]$Text,[string]$Project,[bool]$Drop=$false,[bool]$RequireClosed=$true,[int]$MinimumWorlds=1,[int]$MinimumSessions=1,[int]$SurfaceCycles=0) {
    $count=if($Project -eq 'Sandbox'){194}elseif($Project -eq 'ContentValidation'){132}else{throw '[Play.Evidence] unknown project.'}
    $events=@(Get-PlayEvents $Text)
    if(@($events|Where-Object Stage -eq 'Play.Failure').Count){throw '[Play.Evidence] managed callback failed.'}
    $ready=@($events|Where-Object {$_.Stage -eq 'Play.Census' -and $_.Fields.event -eq 'Ready'})
    if(!$ready.Count){throw '[Play.Evidence] missing ready census.'}
    foreach($event in $ready){$f=$event.Fields
        if($f.world -notmatch '^[1-9][0-9]*:[1-9][0-9]*$' -or [uint64]$f.domain -eq 0 -or [uint64]$f.session -eq 0 -or [int]$f.objects -ne $count+1 -or [int]$f.prepare -ne $count+1 -or $f.start -ne $f.prepare -or [uint64]$f.nativeBytes -eq 0 -or [uint64]$f.nativeBytes -gt 8MB -or [uint64]$f.metadataBytes -gt 4MB){throw '[Play.Evidence] invalid ready census/cap.'}
    }
    $worlds=@($ready|ForEach-Object {$_.Fields.domain+':'+$_.Fields.world}|Select-Object -Unique)
    $sessions=@($ready|ForEach-Object {$_.Fields.session}|Select-Object -Unique)
    if($worlds.Count -lt $MinimumWorlds -or $sessions.Count -lt $MinimumSessions){throw '[Play.Evidence] replacement/reset scope missing.'}
    $closed=@($events|Where-Object {$_.Stage -eq 'Play.Census' -and $_.Fields.event -eq 'Closed'})
    if($RequireClosed -and $closed.Count -lt $ready.Count){throw '[Play.Evidence] missing checked close census.'}
    foreach($event in $closed){$f=$event.Fields
        if([int]$f.objects -ne 0 -or [uint64]$f.nativeBytes -ne 0 -or $f.prepare -ne $f.release -or $f.start -ne $f.stop -or [uint64]$f.prepare -lt $count+1){throw '[Play.Evidence] incomplete hook/native retirement.'}
    }
    $managers=@($events|Where-Object {$_.Stage -eq 'Play.Manager' -and $_.Fields.project -eq $Project})
    foreach($state in @('Pending','Removed','Expired')){if(!@($managers|Where-Object {$_.Fields.result -eq $state}).Count){throw "[Play.Evidence] manager $state missing."}}
    if($MinimumWorlds -gt $MinimumSessions -and !@($managers|Where-Object {$_.Fields.result -eq 'ScopeExpired'}).Count){throw '[Play.Evidence] retained World did not report expiry.'}
    $motion=@($events|Where-Object {$_.Stage -eq 'Play.Motion' -and $_.Fields.project -eq $Project})
    $input=@($motion|Where-Object {$_.Fields.role -eq 'input'})
    $time=@($motion|Where-Object {$_.Fields.role -eq 'time' -and [uint64]$_.Fields.updates -gt 0})
    if(!$input.Count -or !$time.Count){throw '[Play.Evidence] project behaviors missing.'}
    foreach($event in @($motion)+@($managers|Where-Object {$_.Fields.obj})){
        $f=$event.Fields
        if($f.obj -notmatch '^([1-9][0-9]*):[0-9]+:[1-9][0-9]*$' -or ($Matches[1]+':'+$f.world) -notin $worlds){throw '[Play.Evidence] object identity is outside observed scopes.'}
    }
    $effects=@($input|Where-Object {[uint64]$_.Fields.effects -gt 0 -and $_.Fields.moved -eq '1'})
    if(($Drop -and $effects.Count) -or (!$Drop -and !$effects.Count)){throw '[Play.Evidence] input/drop effect mismatch.'}
    if(!$Drop){
        $committed=@([regex]::Matches($Text,'JetEngineInputFrame phase=committed;sample=(\d+);epoch=(\d+);events=([1-9][0-9]*)'))
        $correlated=$false
        foreach($effect in $effects){foreach($frame in $committed){if($effect.Fields.input -eq $frame.Groups[1].Value -and $effect.Fields.epoch -eq $frame.Groups[2].Value){$correlated=$true}}}
        if(!$correlated){throw '[Play.Evidence] input effect lacks committed sample/epoch.'}
    }
    $visual=@($events|Where-Object {$_.Stage -eq 'Play.Visual' -and $_.Fields.state -eq 'Ready'})
    if(!$visual.Count){throw '[Play.Evidence] no qualified visual Ready observation.'}
    foreach($event in $visual){$f=$event.Fields
        if([uint64]$f.device -eq 0 -or [uint64]$f.surface -eq 0 -or [uint64]$f.frame -eq 0 -or $f.mesh -notmatch '^[a-f0-9]{32}$' -or $f.material -notmatch '^[a-f0-9]{32}$' -or $f.code -ne '0'){throw '[Play.Evidence] unqualified visual Ready.'}
    }
    $surfaces=@($visual|ForEach-Object {$_.Fields.device+':'+$_.Fields.surface}|Select-Object -Unique)
    if($surfaces.Count -lt $SurfaceCycles+1){throw '[Play.Evidence] missing surface recreation stamps.'}
    $complete=@($events|Where-Object {$_.Stage -eq 'Render.Content' -and [int]$_.Fields.items -eq $count -and [int]$_.Fields.rendered -eq $count -and $_.Fields.loading -eq '0' -and [int]$_.Fields.batches -ge 2})
    if(!$complete.Count){throw '[Play.Evidence] incomplete submitted population.'}
    @{Status='Passed';Project=$Project;DrawableCount=$count;Worlds=$worlds;Sessions=$sessions;SurfaceStamps=$surfaces;ReadyCount=$ready.Count;ClosedCount=$closed.Count;InputEffects=$effects.Count;VisualReady=$visual.Count;CompleteSubmissions=$complete.Count;VisualStatus='Pending inspection'}
}
function Invoke-PlayCommand([string]$Executable,[string[]]$Arguments,[int]$TimeoutSeconds=15) {
    $info=[Diagnostics.ProcessStartInfo]::new();$info.FileName=$Executable;$info.UseShellExecute=$false;$info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true;$info.RedirectStandardError=$true
    $info.Arguments=(@($Arguments|ForEach-Object {$value=[regex]::Replace($_,'(\\*)"','$1$1\"');$value=[regex]::Replace($value,'(\\+)$','$1$1');'"'+$value+'"'}) -join ' ')
    $process=[Diagnostics.Process]::new();$process.StartInfo=$info
    try{[void]$process.Start();$stdout=$process.StandardOutput.ReadToEndAsync();$stderr=$process.StandardError.ReadToEndAsync()
        if(!$process.WaitForExit($TimeoutSeconds*1000)){$process.Kill();$process.WaitForExit();throw '[Play.Command] bounded command timeout.'}
        $output=$stdout.Result+$stderr.Result;if($process.ExitCode){throw "[Play.Command] exit=$($process.ExitCode): $output"};$output.Trim()
    }finally{$process.Dispose()}
}
function Test-PlayEvidence {
    $lines=@(
        'event=Ready;domain=9;session=1;world=4:1;objects=195;prepare=195;start=195;update=0;stop=0;release=0;nativeBytes=10000;metadataBytes=20000|Play.Census',
        'project=Sandbox;role=manager;obj=9:8:1;world=4:1;result=Pending|Play.Manager',
        'project=Sandbox;role=manager;obj=9:8:1;world=4:1;result=Removed|Play.Manager',
        'project=Sandbox;role=manager;obj=9:8:1;world=4:1;result=Expired|Play.Manager',
        'project=Sandbox;role=input;obj=9:1:1;world=4:1;input=2;epoch=3;effects=1;moved=1;updates=2|Play.Motion',
        'project=Sandbox;role=time;obj=9:2:1;world=4:1;updates=2|Play.Motion',
        'obj=9:1:1;session=1;world=4:1;mesh=11111111111111111111111111111111;material=22222222222222222222222222222222;state=Ready;code=0;frame=2;device=1;surface=1|Play.Visual',
        'items=194;rendered=194;loading=0;batches=2|Render.Content',
        'event=Closed;domain=9;session=1;world=4:1;objects=0;prepare=196;start=196;update=20;stop=196;release=196;nativeBytes=0;metadataBytes=20000|Play.Census')
    $text=(@($lines|ForEach-Object {$parts=$_.Split('|');'JetEngineInputConsumer '+$parts[0]+';stage='+$parts[1]}) -join "`n")+"`nJetEngineInputFrame phase=committed;sample=2;epoch=3;events=1"
    [void](Assert-PlayProduction $text Sandbox)
    foreach($mutation in @('Ready','Native','Scene','Manager','Scope','Input','Correlation','Visual','Stamp','Bound')){
        $bad=switch($mutation){
            Ready {$text.Replace('event=Ready','event=Other')};Native {$text.Replace('nativeBytes=0','nativeBytes=100')};Scene {$text.Replace('rendered=194','rendered=193')}
            Manager {$text.Replace('result=Removed','result=Other')};Scope {$text.Replace('obj=9:1:1','obj=7:1:1')};Input {$text.Replace('effects=1;moved=1','effects=0;moved=0')}
            Correlation {$text.Replace('sample=2','sample=99')};Visual {$text.Replace('state=Ready','state=Loading')};Stamp {$text.Replace('device=1','device=0')}
            Bound {$text.Replace('role=input','extra='+('x'*512)+';role=input')}
        }
        $rejected=$false;try{[void](Assert-PlayProduction $bad Sandbox)}catch{$rejected=$_.Exception.Message -match '^\[Play\.Evidence\]'}
        if(!$rejected){throw "Managed evidence negative control failed: $mutation"}
    }
    $drop=$text.Replace('effects=1;moved=1','effects=0;moved=0');[void](Assert-PlayProduction $drop Sandbox $true)
    $rejected=$false;try{[void](Assert-PlayProduction $text Sandbox $true)}catch{$rejected=$true};if(!$rejected){throw 'Drop control accepted movement.'}
    $json=(@($lines|ForEach-Object {$parts=$_.Split('|');'JetEngineGameDiagnostic '+(@{stage=$parts[1];message=$parts[0]}|ConvertTo-Json -Compress)}) -join "`n")+"`nJetEngineInputFrame phase=committed;sample=2;epoch=3;events=1"
    [void](Assert-PlayProduction $json Sandbox)
    Write-Host '[PASS] managed evidence parser: desktop/Android, caps, scope, input correlation, Ready, complete scene, checked close and negative controls'
}
