[CmdletBinding()]
param([string]$DeviceSerial,[ValidateSet('MuMu','NativeArm64')][string]$DeviceKind='MuMu',
    [ValidateRange(1,65535)][int]$AdbServerPort=5061,[ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',
    [ValidateSet('Debug','Release')][string]$Configuration='Debug',
    [ValidateRange(1,30)][int]$SurfaceCycles=1,[string]$OutputDirectory,[switch]$RunSelfTests)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'PlayObjectEvidence.ps1')
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
if($RunSelfTests){Test-PlayEvidence;return}
if(!$DeviceSerial -or $DeviceSerial -notmatch '^[A-Za-z0-9_.:-]+$'){throw '[Play.Device] explicit authorized serial required.'}
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android -Project $Project -CompositionProfile PlayObjects
$receipt=Assert-JetBuildReceipt $root Android $Configuration $graph
$adb=Join-Path $env:ANDROID_SDK_ROOT 'platform-tools/adb.exe'
function Adb([string[]]$Arguments){Invoke-PlayCommand $adb (@('-P',[string]$AdbServerPort,'-s',$DeviceSerial)+$Arguments)}
$devices=Invoke-PlayCommand $adb @('-P',[string]$AdbServerPort,'devices')
if($devices -notmatch ('(?m)^'+[regex]::Escape($DeviceSerial)+'\s+device\s*$')){throw '[Play.Device] selected serial is not connected/authorized.'}
$facts=@{Kind=$DeviceKind;Serial=$DeviceSerial;AdbPort=$AdbServerPort;Abis=Adb @('shell','getprop','ro.product.cpu.abilist');Api=Adb @('shell','getprop','ro.build.version.sdk');NativeBridge=Adb @('shell','getprop','ro.dalvik.vm.native.bridge');Kernel=Adb @('shell','uname','-m');Model=Adb @('shell','getprop','ro.product.model')}
if($facts.Abis -notmatch 'arm64-v8a' -or [int]$facts.Api -lt 31 -or ($DeviceKind -eq 'NativeArm64' -and ($facts.Abis -notmatch '^arm64-v8a' -or $facts.Kernel -ne 'aarch64'))){throw '[Play.Device] selected ABI/API capability unavailable.'}
if(!$OutputDirectory){$OutputDirectory=Join-Path $root ('Saved/Validation/011-managed-consumers/android-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path (Join-Path $OutputDirectory 'report.json')){throw '[Play.Output] immutable report already exists.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$receipt|ConvertTo-Json -Depth 12|Set-Content (Join-Path $OutputDirectory 'build-receipt.json')
$package=$graph.Identity.ApplicationId+$(if($Configuration -eq 'Debug'){$graph.Identity.DebugApplicationIdSuffix}else{''})
$component=$package+'/'+$graph.Identity.ActivityClass
$start=@('shell','am','start','-W','-n',$component);if($DeviceKind -eq 'MuMu'){$start+=@('--display','0')}
$previous=@{};foreach($name in @('debug.jetengine.input_trace','debug.jetengine.input_drop','debug.jetengine.lifecycle_action','debug.jetengine.present_mode','debug.jetengine.gpu_probe')){$previous[$name]=Adb @('shell','getprop',$name);if($previous[$name] -notmatch '^[A-Za-z0-9_.:-]*$'){throw '[Play.Device] unexpected prior debug property value.'}}
function Read-PlayAndroidLog {
    $nativeProcess=Adb @('shell','pidof',$package)
    if($nativeProcess -notmatch '^\d+$'){throw '[Play.Process] expected one native game process.'}
    @{Pid=$nativeProcess;Text=(Adb @('logcat','-d','--pid',$nativeProcess))}
}
function Wait-PlayAndroid([int]$Worlds=1,[int]$Sessions=1,[int]$Surfaces=1) {
    $timer=[Diagnostics.Stopwatch]::StartNew()
    do{
        $observed=Read-PlayAndroidLog;$events=@(Get-PlayEvents $observed.Text)
        $ready=@($events|Where-Object {$_.Stage -eq 'Play.Census' -and $_.Fields.event -eq 'Ready'})
        $worldsSeen=@($ready|ForEach-Object {$_.Fields.domain+':'+$_.Fields.world}|Select-Object -Unique)
        $sessionsSeen=@($ready|ForEach-Object {$_.Fields.session}|Select-Object -Unique)
        $surfacesSeen=@($events|Where-Object {$_.Stage -eq 'Play.Visual' -and $_.Fields.state -eq 'Ready'}|ForEach-Object {$_.Fields.device+':'+$_.Fields.surface}|Select-Object -Unique)
        $lastReady=-1;for($i=0;$i -lt $events.Count;++$i){if($events[$i].Stage -eq 'Play.Census' -and $events[$i].Fields.event -eq 'Ready'){$lastReady=$i}}
        $currentVisual=@();$complete=@()
        if($lastReady -ge 0){
            $current=$events[$lastReady].Fields
            $after=@($events|Select-Object -Skip ($lastReady+1))
            $currentVisual=@($after|Where-Object {$_.Stage -eq 'Play.Visual' -and $_.Fields.state -eq 'Ready' -and $_.Fields.world -eq $current.world -and $_.Fields.session -eq $current.session})
            $complete=@($after|Where-Object {$_.Stage -eq 'Render.Content' -and $_.Fields.items -eq $_.Fields.rendered -and $_.Fields.loading -eq '0' -and [int]$_.Fields.items -gt 128})
        }
        if($Configuration -eq 'Release'){Start-Sleep -Milliseconds 700;return $observed}
        if($worldsSeen.Count -ge $Worlds -and $sessionsSeen.Count -ge $Sessions -and $surfacesSeen.Count -ge $Surfaces -and $currentVisual.Count -and $complete.Count -ge 3){return $observed}
        if($observed.Text -match 'Fatal signal|FATAL EXCEPTION|stage":"Play.Failure'){throw '[Play.Native] managed/native failure.'}
        Start-Sleep -Milliseconds 100
    }while($timer.Elapsed.TotalSeconds -lt 25)
    [IO.File]::WriteAllText((Join-Path $OutputDirectory 'readiness-failure.log'),$observed.Text)
    throw '[Play.Readiness] complete resident scope/surface witness missing.'
}
function Capture-PlayAndroid([string]$Mode){
    $stacks=Adb @('shell','am','stack','list')
    $task=[regex]::Match($stacks,'(?s)RootTask id=(\d+)[^\r\n]*displayId=(\d+)[^\r\n]*\r?\n(?:(?!RootTask id=).)*'+[regex]::Escape($component))
    if(!$task.Success){throw '[Play.Capture] app task/display missing.'}
    $logical=$task.Groups[2].Value;$mapping=Adb @('shell','dumpsys','display')
    $physical=[regex]::Match($mapping,'(?ms)^  Display '+$logical+':\r?\n(?:(?!^  Display \d+:).)*?uniqueId "local:(\d+)"')
    if(!$physical.Success){throw '[Play.Capture] physical display mapping missing.'}
    $remote='/data/local/tmp/jetengine-play-'+[guid]::NewGuid().ToString('N')+'.png';$capture=Join-Path $OutputDirectory ($Mode+'.png')
    try{[void](Adb @('shell','screencap','-p','-d',$physical.Groups[1].Value,$remote));[void](Adb @('pull',$remote,$capture))}
    finally{if($remote -notmatch '^/data/local/tmp/jetengine-play-[a-f0-9]{32}\.png$'){throw 'Unexpected capture path.'};[void](Adb @('shell','rm',$remote))}
    @{Path=$capture;Hash=(Get-FileHash $capture).Hash;LogicalDisplay=$logical;PhysicalDisplay=$physical.Groups[1].Value;VisualStatus='Pending inspection'}
}
$cases=@();$failure=$null
try{
    [void](Adb @('install','-r',$receipt.ProductionArtifact.Path))
    [void](Adb @('shell','setprop','debug.jetengine.input_trace','1'));[void](Adb @('shell','setprop','debug.jetengine.gpu_probe','1'))
    [void](Adb @('shell',"setprop debug.jetengine.present_mode ''"))
    foreach($mode in @('positive','drop')){
        [void](Adb @('shell','am','force-stop',$package));[void](Adb @('logcat','-c'))
        [void](Adb @('shell',"setprop debug.jetengine.lifecycle_action ''"))
        [void](Adb @('shell','setprop','debug.jetengine.input_drop',$(if($mode -eq 'drop'){'1'}else{'0'})))
        [void](Adb $start);$initial=Wait-PlayAndroid;$nativeProcess=$initial.Pid
        $windows=Adb @('shell','dumpsys','window','windows')
        $block=[regex]::Match($windows,'(?s)Window #\d+ Window\{[^\r\n]*'+[regex]::Escape($component)+'.*?(?=\r?\n  Window #|\z)').Value
        if($block -notmatch 'mDisplayId=(\d+)'){throw '[Play.Input] actual app input display unavailable.'};$inputDisplay=$Matches[1]
        [void](Adb @('shell','input','touchscreen','-d',$inputDisplay,'swipe','350','300','430','330','500'))
        Start-Sleep -Milliseconds 500
        $cycles=if($mode -eq 'positive'){$SurfaceCycles}else{0}
        for($cycle=0;$cycle -lt $cycles;++$cycle){
            if($Configuration -eq 'Debug'){
                # MuMu may launch Settings on another concurrently resumed
                # virtual display. Request Foundation's actual render-target
                # unload/load instead and require new native surface stamps.
                [void](Adb @('shell','setprop','debug.jetengine.lifecycle_action',('surface:'+([guid]::NewGuid().ToString('N')))))
            }else{
                [void](Adb @('shell','am','start','-W','-a','android.settings.SETTINGS','--display',$inputDisplay))
                Start-Sleep -Milliseconds 2000;[void](Adb $start)
            }
            [void](Wait-PlayAndroid 1 1 ($cycle+2))
        }
        $captures=@(Capture-PlayAndroid $mode)
        $worlds=1;$sessions=1
        if($mode -eq 'positive'){
            [void](Adb @('shell','setprop','debug.jetengine.lifecycle_action',('world:'+([guid]::NewGuid().ToString('N')))))
            $replacement=Wait-PlayAndroid 2 1 ($cycles+1);if($replacement.Pid -ne $nativeProcess){throw '[Play.World] replacement changed process.'}
            $captures+=Capture-PlayAndroid 'replacement'
            [void](Adb @('shell','setprop','debug.jetengine.lifecycle_action',('reset:'+([guid]::NewGuid().ToString('N')))))
            $reset=Wait-PlayAndroid 3 2 ($cycles+1);if($reset.Pid -ne $nativeProcess){throw '[Play.Reset] reset changed process.'}
            $captures+=Capture-PlayAndroid 'reset';$worlds=3;$sessions=2
        }
        Start-Sleep -Milliseconds 500;$final=Read-PlayAndroidLog;$log=Join-Path $OutputDirectory ($mode+'.log');[IO.File]::WriteAllText($log,$final.Text)
        if($Configuration -eq 'Debug'){
            $observed=Assert-PlayProduction $final.Text $Project ($mode -eq 'drop') $false $worlds $sessions $cycles
            if($mode -eq 'positive' -and @((Get-PlayEvents $final.Text)|Where-Object {$_.Stage -eq 'Play.Census' -and $_.Fields.event -eq 'Closed'}).Count -lt 2){throw '[Play.Close] actual replacement/reset close witnesses missing.'}
            if($final.Text -notmatch 'JetEngineGpuLifetimeProbe outcome=Success;' -or $final.Text -notmatch 'JetEngineGpuUploadProbe outcome=Success;'){throw '[Play.Gpu] native fence/upload probes missing.'}
        }else{$observed=@{Status='Passed';Observability='Release omits debug diagnostics; native Release suites certify behavior. This leg certifies launch, OS actions and capture only.';InputControlStatus='Unavailable';ScopeCounters='Unavailable'}}
        $cases+=@{Mode=$mode;Status='Passed';Process=$nativeProcess;Observed=$observed;SurfaceCommands=$cycles
            SurfaceMechanism=$(if($Configuration -eq 'Debug'){'Foundation RenderTargetChange: actual unload/load, native swapchain retirement and new surface stamps. OS background suspension is not certified on per-app MuMu displays.'}else{'OS Settings/resume commands only; Release native surface counters are unavailable.'})
            Captures=$captures;Log=$log;Termination='Force-stop after observation; final root teardown is covered by native checked-close tests.'}
    }
}catch{$failure=$_.Exception.Message}
finally{
    [void](Adb @('shell','am','force-stop',$package))
    foreach($name in $previous.Keys){if($previous[$name]){[void](Adb @('shell','setprop',$name,$previous[$name]))}else{[void](Adb @('shell',('setprop '+$name+" ''")))}}
}
@{Status=$(if($failure){'Failed'}else{'Passed'});Reason=$failure;Platform='Android';Configuration=$Configuration;Project=$Project;CompositionProfile='PlayObjects';Source=(Get-JetSourceIdentity $root);Composition=$receipt.Composition;Artifact=$receipt.ProductionArtifact;Device=$facts;Cases=$cases;VisualStatus='Pending inspection'}|ConvertTo-Json -Depth 14|Set-Content (Join-Path $OutputDirectory 'report.json')
if($failure){throw $failure};Write-Host "Managed Android production passed: $OutputDirectory"
