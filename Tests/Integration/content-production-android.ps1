[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$DeviceSerial,[ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',[ValidateSet('MuMu','NativeArm64')][string]$DeviceKind='MuMu',[int]$AdbServerPort=5061,[switch]$ExerciseLifecycle)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'));$directory=Join-Path $root ('Saved/Validation/content-production-android-'+$Project+'-'+[guid]::NewGuid().ToString('N'));New-Item -ItemType Directory -Force $directory|Out-Null
$adb=Join-Path $env:ANDROID_SDK_ROOT 'platform-tools/adb.exe'
function Adb([string[]]$Arguments){
    $info=[Diagnostics.ProcessStartInfo]::new();$info.FileName=$adb;$info.UseShellExecute=$false;$info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true;$info.RedirectStandardError=$true
    $values=@('-P',[string]$AdbServerPort,'-s',$DeviceSerial)+$Arguments
    $info.Arguments=(@($values|ForEach-Object {$value=[regex]::Replace($_,'(\\*)"','$1$1\"');$value=[regex]::Replace($value,'(\\+)$','$1$1');'"'+$value+'"'}) -join ' ')
    $process=[Diagnostics.Process]::new();$process.StartInfo=$info
    try{
        [void]$process.Start();$stdout=$process.StandardOutput.ReadToEndAsync();$stderr=$process.StandardError.ReadToEndAsync()
        if(!$process.WaitForExit(15000)){$process.Kill();$process.WaitForExit();throw '[Content.AdbTimeout] Command did not finish in15 seconds; no capture evidence is certified.'}
        $text=$stdout.Result+$stderr.Result;if($process.ExitCode){throw "[Content.Adb] $text"};$text.Trim()
    }finally{$process.Dispose()}
}
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android -Project $Project
$apk=Join-Path $root $graph.Outputs.Apks.Debug;$package=$graph.Identity.ApplicationId+$graph.Identity.DebugApplicationIdSuffix;$component=$package+'/'+$graph.Identity.ActivityClass
$facts=@{Kind=$DeviceKind;Serial=$DeviceSerial;Abis=Adb @('shell','getprop','ro.product.cpu.abilist');Api=Adb @('shell','getprop','ro.build.version.sdk');NativeBridge=Adb @('shell','getprop','ro.dalvik.vm.native.bridge')}
if($facts.Abis -notmatch 'arm64-v8a' -or ($DeviceKind -eq 'NativeArm64' -and $facts.Abis -notmatch '^arm64-v8a')){throw '[Content.Device] Native ABI unavailable.'}
$previous=@{};foreach($name in @('debug.jetengine.input_trace','debug.jetengine.lifecycle_action','debug.jetengine.present_mode')){$previous[$name]=Adb @('shell','getprop',$name)}
$witnesses=@();$capture=Join-Path $directory 'resident.png'
function Resident([int]$MinimumSession=1,[int]$MinimumWorld=1){
    $timer=[Diagnostics.Stopwatch]::StartNew()
    do{
        $nativeProcess=Adb @('shell','pidof',$package);if($nativeProcess -notmatch '^\d+$'){throw '[Content.Process] App exited.'}
        $text=Adb @('logcat','-d','--pid',$nativeProcess)
        $messages=[regex]::Matches($text,'JetEngineGameDiagnostic (\{[^\r\n]+\})')
        $good=@($messages|ForEach-Object {try{$_.Groups[1].Value|ConvertFrom-Json}catch{}}|Where-Object {$_.stage -eq 'Render.Content' -and $_.sessionGeneration -ge $MinimumSession -and $_.worldGeneration -ge $MinimumWorld -and $_.message -match 'items=(\d+);rendered=(\d+);loading=0;batches=(\d+)' -and [uint64]$Matches[1] -gt 128 -and $Matches[1] -eq $Matches[2] -and [uint64]$Matches[3] -ge 2})
        # Three tick-cadenced records span completed native frame-ring reuse;
        # the first CPU recording alone is too early for a capture witness.
        if($good.Count -ge 3){return @{Pid=$nativeProcess;Witness=$good[-1];Log=$text}}
        if($text -match 'Fatal signal|FATAL EXCEPTION'){throw '[Content.Native] Native crash.'}
        Start-Sleep -Milliseconds 100
    }while($timer.Elapsed.TotalSeconds -lt 20)
    [IO.File]::WriteAllText((Join-Path $directory 'failure.log'),$text);throw '[Content.Residency] Complete 129+ native population not observed.'
}
try{
    [void](Adb @('install','-r',$apk));[void](Adb @('shell','am','force-stop',$package));[void](Adb @('shell','setprop','debug.jetengine.input_trace','1'))
    [void](Adb @('shell',"setprop debug.jetengine.lifecycle_action ''"));[void](Adb @('shell',"setprop debug.jetengine.present_mode ''"))
    $start=@('shell','am','start','-W','-n',$component);if($DeviceKind -eq 'MuMu'){$start+=@('--display','0')}
    [void](Adb $start);$first=Resident;$witnesses+=$first.Witness;$nativeProcess=$first.Pid
    if($ExerciseLifecycle){
        [void](Adb @('logcat','-c'));[void](Adb @('shell','setprop','debug.jetengine.lifecycle_action',('world:'+([guid]::NewGuid().ToString('N')))))
        $timer=[Diagnostics.Stopwatch]::StartNew()
        do{$worldLog=Adb @('logcat','-d','--pid',$nativeProcess);if($worldLog -match '"stage":"world.open".*?"worldId":([2-9][0-9]*)'){break};Start-Sleep -Milliseconds 100}while($timer.Elapsed.TotalSeconds -lt 10)
        if($worldLog -notmatch '"stage":"world.open".*?"worldId":([2-9][0-9]*)'){throw '[Content.World] Actual World replacement was not observed.'}
        $replacementWorld=[uint64]$Matches[1];$world=Resident 1 $replacementWorld;$witnesses+=$world.Witness
        [void](Adb @('logcat','-c'));[void](Adb @('shell','setprop','debug.jetengine.lifecycle_action',('reset:'+([guid]::NewGuid().ToString('N')))))
        $reset=Resident 2;if($reset.Pid -ne $nativeProcess){throw '[Content.Reset] Reset replaced the process.'};$witnesses+=$reset.Witness
    }
    $stacks=Adb @('shell','am','stack','list');$task=[regex]::Match($stacks,'(?s)RootTask id=(\d+)[^\r\n]*displayId=(\d+)[^\r\n]*\r?\n(?:(?!RootTask id=).)*'+[regex]::Escape($component))
    if(!$task.Success){throw '[Content.Display] App task not found.'}
    # Capture the app's own physical display. Moving its task to display 0 can
    # cause MuMu to scale a portrait buffer into a landscape output.
    $displayMap=Adb @('shell','dumpsys','display');$logical=$task.Groups[2].Value
    $display=[regex]::Match($displayMap,'(?ms)^  Display '+$logical+':\r?\n(?:(?!^  Display \d+:).)*?uniqueId "local:(\d+)"')
    if(!$display.Success){throw '[Content.Display] Physical display mapping unavailable.'}
    $captureDisplay=$display.Groups[1].Value
    Start-Sleep -Milliseconds 300
    $remote='/data/local/tmp/jetengine-content-'+[guid]::NewGuid().ToString('N')+'.png'
    try{[void](Adb @('shell','screencap','-p','-d',$captureDisplay,$remote));[void](Adb @('pull',$remote,$capture))}finally{if($remote -notmatch '^/data/local/tmp/jetengine-content-[a-f0-9]{32}\.png$'){throw 'Invalid capture path'};[void](Adb @('shell','rm',$remote))}
    $final=Adb @('logcat','-d','--pid',$nativeProcess);[IO.File]::WriteAllText((Join-Path $directory 'native.log'),$final)
    $profile=(Get-FileHash (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash
    if($final -notmatch ('JetEngineResources profile='+$profile)){throw '[Content.Budget] Artifact-profile counters missing.'}
    . (Join-Path $PSScriptRoot 'ContentBudgetEvidence.ps1')
    $budget=Get-ContentBudgetEvidence $final Android $profile
}finally{
    [void](Adb @('shell','am','force-stop',$package))
    foreach($name in $previous.Keys){if($previous[$name]){[void](Adb @('shell','setprop',$name,$previous[$name]))}else{[void](Adb @('shell',("setprop "+$name+" ''")))}}
}
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
@{Status='Passed';Source=Get-JetSourceIdentity $root;Configuration='Debug';Project=$Project;Device=$facts;ApkHash=(Get-FileHash $apk).Hash;ProfileHash=$profile;Budget=$budget;Witnesses=$witnesses;Capture=$capture;CaptureHash=(Get-FileHash $capture).Hash;VisualStatus='Pending inspection'}|ConvertTo-Json -Depth 8|Set-Content -Encoding UTF8 (Join-Path $directory 'report.json')
Write-Host "Actual native content/lifecycle report: $directory"
