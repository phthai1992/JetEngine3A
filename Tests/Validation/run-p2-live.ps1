[CmdletBinding()]
param([ValidateSet('Windows','Android')][string]$Platform,[ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',[ValidateRange(20,7200)][int]$DurationSeconds=1800,[string]$DeviceSerial,[string]$OutputDirectory)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'ValidationEvidence.ps1')
$source=Get-JetSourceIdentity $root
if(!$OutputDirectory){$OutputDirectory=Join-Path $root ('Saved/Validation/p2-live-'+$Platform+'-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path (Join-Path $OutputDirectory 'report.json')){throw '[P2.Output] Existing report is immutable; choose a fresh evidence directory.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform $Platform -Project $Project
$windowsProcess=$null;$restore=@{};$samples=@();$frames=[Collections.Generic.HashSet[string]]::new();$gpuWindows=[Collections.Generic.HashSet[string]]::new();$witness=$false;$text='';$failure=$null
function Adb([string[]]$Arguments){
    $output=(& "$env:ANDROID_SDK_ROOT/platform-tools/adb.exe" -P 5061 -s $DeviceSerial @Arguments 2>&1|Out-String)
    if($LASTEXITCODE){throw "[P2.Adb] $output"};return $output
}
try{
 if($Platform -eq 'Android'){
    if($DeviceSerial -ne '127.0.0.1:16768'){throw '[P2.Device] this profile authorizes only MuMu12 serial127.0.0.1:16768.'}
    $artifact=Join-Path $root $graph.Outputs.Apks.Debug;$package=$graph.Identity.ApplicationId+$graph.Identity.DebugApplicationIdSuffix
    foreach($key in 'debug.jetengine.p2_profile','debug.jetengine.input_trace'){$restore[$key]=(Adb @('shell','getprop',$key)).Trim()}
    [void](Adb @('install','-r',$artifact));[void](Adb @('shell','am','force-stop',$package))
    foreach($key in $restore.Keys){[void](Adb @('shell','setprop',$key,'1'))}
    [void](Adb @('shell','am','start','-W','-n',($package+'/'+$graph.Identity.ActivityClass),'--display','0'))
    $nativePid=(Adb @('shell','pidof',$package)).Trim();if($nativePid -notmatch '^\d+$'){throw '[P2.Process] process identity unavailable.'}
 }else{
    $artifact=Join-Path $root "Binaries/Win64/Debug/JetEngine$Project.exe"
    foreach($key in 'JETENGINE_P2_PROFILE','JETENGINE_INPUT_TRACE'){$restore[$key]=[Environment]::GetEnvironmentVariable($key,'Process');[Environment]::SetEnvironmentVariable($key,'1','Process')}
    $stdout=Join-Path $OutputDirectory 'stdout.log';$stderr=Join-Path $OutputDirectory 'stderr.log'
    $windowsProcess=Start-Process $artifact -WorkingDirectory (Split-Path $artifact) -WindowStyle Normal -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $nativePid=$windowsProcess.Id
 }
 $hash=(Get-FileHash -LiteralPath $artifact).Hash
 Copy-Item -LiteralPath $artifact -Destination (Join-Path $OutputDirectory ([IO.Path]::GetFileName($artifact)))
 $timer=[Diagnostics.Stopwatch]::StartNew()
 while($timer.Elapsed.TotalSeconds -lt $DurationSeconds){
    if($Platform -eq 'Android'){
        if((Adb @('shell','pidof',$package)).Trim() -ne $nativePid){throw '[P2.Process] app process changed/exited during soak.'}
        $text=Adb @('logcat','-d','-v','epoch','--pid',$nativePid)
        $memory=Adb @('shell','dumpsys','meminfo',$nativePid)
        [IO.File]::WriteAllText((Join-Path $OutputDirectory 'last-meminfo.txt'),$memory)
        $match=[regex]::Match($memory,'TOTAL RSS:\s*(\d+)');if(!$match.Success){throw '[P2.Memory] TOTAL RSS counter missing.'};$rss=[uint64]$match.Groups[1].Value*1024
    }else{
        $windowsProcess.Refresh();if($windowsProcess.HasExited){throw '[P2.Process] app exited during soak.'};$rss=$windowsProcess.WorkingSet64
        $stream=[IO.File]::Open($stdout,'Open','Read','ReadWrite');$reader=[IO.StreamReader]::new($stream);try{$text=$reader.ReadToEnd()}finally{$reader.Dispose()}
    }
    if($text -match 'Fatal signal|FATAL EXCEPTION'){throw '[P2.Native] native crash observed.'}
    $lines=$text -split "`n"
    for($index=0;$index -lt $lines.Count;++$index){
        $line=$lines[$index].Trim()
        # Windows stdout has no timestamp; line position distinguishes identical
        # measurement windows. Android epoch log prefixes already identify them.
        $key=if($Platform -eq 'Windows'){"record=$index "+$line}else{$line}
        if($line -match 'JetEngineP2Frame '){[void]$frames.Add($key)}
        if($line -match 'JetEngineP2Gpu samples='){[void]$gpuWindows.Add($key)}
    }
    [IO.File]::WriteAllLines((Join-Path $OutputDirectory 'gpu-windows.log'),@($gpuWindows))
    if($text -match 'items=(\d+);rendered=(\d+);loading=0;batches=([2-9]\d*).*?(stage=Render.Content|"\})' -and $Matches[1] -eq $Matches[2] -and [int]$Matches[1] -gt 128){$witness=$true}
    $sample=@{ElapsedSeconds=$timer.Elapsed.TotalSeconds;RssBytes=$rss;Pid=$nativePid;TimingWindows=$frames.Count};$samples+=$sample
    $samples|ConvertTo-Json -Depth 5|Set-Content -Encoding UTF8 (Join-Path $OutputDirectory 'memory-samples.json')
    [IO.File]::WriteAllLines((Join-Path $OutputDirectory 'frame-windows.log'),@($frames))
    [IO.File]::WriteAllText((Join-Path $OutputDirectory 'last-native.log'),$text)
    Write-Host ("{0}: elapsed={1:N0}s rss={2:N1}MiB windows={3} resident129plus={4}" -f $Platform,$timer.Elapsed.TotalSeconds,($rss/1MB),$frames.Count,$witness)
    Start-Sleep -Seconds ([Math]::Min(10,[Math]::Max(1,$DurationSeconds-$timer.Elapsed.TotalSeconds)))
 }
 if(!$witness){throw '[P2.Oracle] complete resident129+ content was not observed.'}
 if($frames.Count -lt [Math]::Floor($DurationSeconds/10)-2){throw '[P2.Timing] missing ten-second timing windows.'}
 $limit=if($Platform -eq 'Android'){768MB}else{1024MB}
 if(@($samples|Where-Object {$_.RssBytes -gt $limit}).Count){throw '[P2.Memory] whole-process ceiling exceeded.'}
}catch{$failure=$_.Exception.Message}finally{
 if($Platform -eq 'Android' -and $package){[void](Adb @('shell','am','force-stop',$package));foreach($key in $restore.Keys){[void](Adb @('shell',("setprop "+$key+" '"+$restore[$key]+"'")))}}
 if($windowsProcess){
    if(!$windowsProcess.HasExited){[void]$windowsProcess.CloseMainWindow();if(!$windowsProcess.WaitForExit(10000)){$windowsProcess.Kill();$failure='[P2.Shutdown] graceful shutdown timed out.'}}
    if($windowsProcess.HasExited -and $windowsProcess.ExitCode -ne 0){$failure='[P2.Shutdown] nonzero application exit.'}
 }
 if($Platform -eq 'Windows'){foreach($key in $restore.Keys){[Environment]::SetEnvironmentVariable($key,$restore[$key],'Process')}}
}
$report=@{SchemaVersion=1;Source=$source;Platform=$Platform;Project=$Project;Configuration='Debug';Artifact=$artifact;ArtifactHash=$hash;DurationSeconds=$DurationSeconds;DeviceSerial=$DeviceSerial;Samples=$samples;FrameWindows=$frames.Count;Resident129Plus=$witness;Status=$(if($failure){'Failed'}else{'Inconclusive'});Reason=$(if($failure){$failure}else{'Raw cadence, callback-wall upper bounds, native GPU timestamps and memory captured; complete budget/race/workload assessment remains required.'});GpuTimestampStatus=$(if($gpuWindows.Count -ge [Math]::Floor($DurationSeconds/10)-2 -and $gpuWindows.Count -gt 0){'Observed'}else{'Inconclusive'});GpuWindows=$gpuWindows.Count;PhysicalThermalStatus='Unmeasured'}
$report|ConvertTo-Json -Depth 8|Set-Content -Encoding UTF8 (Join-Path $OutputDirectory 'report.json')
Write-Host "P2 live evidence: $OutputDirectory status=$($report.Status)";if($failure){throw $failure}
