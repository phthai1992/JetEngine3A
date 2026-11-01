[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$DeviceSerial,[ValidateSet('MuMu','NativeArm64')][string]$DeviceKind='MuMu',[int]$AdbServerPort=5061)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory=Join-Path $root ('Saved/Validation/input-production-android-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $directory|Out-Null
$adb=Join-Path $env:ANDROID_SDK_ROOT 'platform-tools/adb.exe'
function Adb([string[]]$Arguments){
    $previous=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$text=(& $adb -P $AdbServerPort -s $DeviceSerial @Arguments 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$previous}
    if($code -ne 0){throw "[InputProduction.Adb] exit=$code $text"};return $text.Trim()
}
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android
$apk=Join-Path $root $graph.Outputs.Apks.Debug
$package=$graph.Identity.ApplicationId+$graph.Identity.DebugApplicationIdSuffix
$component=$package+'/'+$graph.Identity.ActivityClass
$facts=@{Kind=$DeviceKind;Serial=$DeviceSerial;Abis=Adb @('shell','getprop','ro.product.cpu.abilist');Api=Adb @('shell','getprop','ro.build.version.sdk');NativeBridge=Adb @('shell','getprop','ro.dalvik.vm.native.bridge')}
if($facts.Abis -notmatch 'arm64-v8a' -or ($DeviceKind -eq 'NativeArm64' -and $facts.Abis -notmatch '^arm64-v8a')){throw '[InputProduction.Capability] selected native ABI is unavailable.'}
$foundationTests=Join-Path $root 'Tests/Integration/NativeInput'
& (Join-Path $foundationTests 'BuildInjector.ps1')
if($LASTEXITCODE -ne 0){throw '[InputProduction.Injector] OS injector build failed.'}
$injector=Join-Path $foundationTests '../../../Intermediate/Tests/NativeInput/injector/injector.jar'
$remote='/data/local/tmp/jetengine-input-'+[guid]::NewGuid().ToString('N')+'.jar'
if($remote -notmatch '^/data/local/tmp/jetengine-input-[a-f0-9]{32}\.jar$'){throw 'Invalid OS injector path.'}
$oldTrace=Adb @('shell','getprop','debug.jetengine.input_trace')
$oldDrop=Adb @('shell','getprop','debug.jetengine.input_drop')
$oldPresent=Adb @('shell','getprop','debug.jetengine.present_mode')
$cases=@()
try{
    [void](Adb @('install','-r',$apk))
    [void](Adb @('push',$injector,$remote))
    [void](Adb @('shell','setprop','debug.jetengine.present_mode','raw'))
    [void](Adb @('shell','setprop','debug.jetengine.input_trace','1'))
    foreach($drop in @($false,$true)){
        $label=if($drop){'negative'}else{'positive'}
        [void](Adb @('shell','setprop','debug.jetengine.input_drop',$(if($drop){'1'}else{'0'})))
        [void](Adb @('shell','am','force-stop',$package))
        [void](Adb @('shell','am','start','-W','-n',$component))
        $timer=[Diagnostics.Stopwatch]::StartNew();$text=''
        do{
            $nativeProcess=(Adb @('shell','pidof',$package)).Trim()
            if($nativeProcess -notmatch '^\d+$'){throw '[InputProduction.Process] expected one real game process.'}
            $text=Adb @('logcat','-d','--pid',$nativeProcess)
            if($text -match 'JetEngineInputReady' -and $text -match 'presentation.first'){break}
            Start-Sleep -Milliseconds 100
        }while($timer.Elapsed.TotalSeconds -lt 15)
        if($text -notmatch 'JetEngineInputReady' -or $text -notmatch 'presentation.first'){throw '[InputProduction.Readiness] actual host source/presentation not ready.'}
        $windows=Adb @('shell','dumpsys','window','windows')
        $block=[regex]::Match($windows,'(?s)Window #\d+ Window\{[^\r\n]*'+[regex]::Escape($component)+'.*?(?=\r?\n  Window #|\z)').Value
        if($block -notmatch 'mDisplayId=(\d+)'){throw '[InputProduction.Display] actual game window display missing.'}
        $display=$Matches[1]
        [void](Adb @('shell','input','touchscreen','-d',$display,'swipe','350','300','500','400','300'))
        [void](Adb @('shell',"CLASSPATH=$remote app_process /system/bin AndroidInputInjector $display"))
        [void](Adb @('shell','input','keyboard','-d',$display,'keyevent','KEYCODE_W'))
        Start-Sleep -Milliseconds 1000
        $text=Adb @('logcat','-d','--pid',$nativeProcess)
        $log=Join-Path $directory ($label+'.log');[IO.File]::WriteAllText($log,$text)
        foreach($kind in @(4,5,6,7)){if($text -notmatch ('JetEngineInputSource .*kind='+$kind+';')){throw "[InputProduction.Source] missing real native touch kind=$kind"}}
        $frames=@([regex]::Matches($text,'JetEngineInputFrame phase=committed;sample=(\d+);epoch=(\d+);events=(\d+)'))
        $consumers=@([regex]::Matches($text,'JetEngineInputConsumer sample=(\d+);epoch=(\d+);events=(\d+);writes=(\d+)'))
        if(!$frames.Count -or !$consumers.Count){throw '[InputProduction.Correlation] no actual commitment/consumer observations.'}
        if($drop){
            if(@($frames|Where-Object {[int]$_.Groups[3].Value -ne 0}).Count -or @($consumers|Where-Object {[uint64]$_.Groups[4].Value -ne 0}).Count){throw '[InputProduction.Negative] disconnected input reached the real game.'}
        }else{
            $correlated=$false
            foreach($frame in $frames){foreach($consumer in $consumers){if($frame.Groups[1].Value -eq $consumer.Groups[1].Value -and $frame.Groups[2].Value -eq $consumer.Groups[2].Value -and [int]$frame.Groups[3].Value -gt 0 -and [uint64]$consumer.Groups[4].Value -gt 0){$correlated=$true}}}
            if(!$correlated){throw '[InputProduction.Consumer] actual translated/committed input did not affect the game.'}
        }
        $cases+=@{Case=$label;Status='Passed';Device=$facts;Display=$display;Process=$nativeProcess;Log=$log}
    }
}finally{
    [void](Adb @('shell','am','force-stop',$package))
    foreach($entry in @(@('debug.jetengine.input_trace',$oldTrace),@('debug.jetengine.input_drop',$oldDrop),@('debug.jetengine.present_mode',$oldPresent))){
        if($entry[1]){[void](Adb @('shell','setprop',$entry[0],$entry[1]))}
        else{[void](Adb @('shell',("setprop "+$entry[0]+" ''")))}
    }
    if($remote -notmatch '^/data/local/tmp/jetengine-input-[a-f0-9]{32}\.jar$'){throw 'Invalid injector cleanup path.'}
    [void](Adb @('shell','rm',$remote))
}
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
@{Status='Passed';Configuration='Debug';PresentMode='raw diagnostic';Source=Get-JetSourceIdentity $root;ApkHash=(Get-FileHash $apk).Hash;InjectorHash=(Get-FileHash $injector).Hash;ProfileHash=(Get-FileHash (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash;Cases=$cases}|
    ConvertTo-Json -Depth 10|Set-Content -Encoding UTF8 (Join-Path $directory 'report.json')
Write-Host "Actual Android production source/translation/commitment/consumer and disconnected control passed: $directory"
