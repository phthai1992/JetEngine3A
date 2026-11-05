[CmdletBinding()]
param([string]$DeviceSerial,[ValidateSet('MuMu','NativeArm64')][string]$DeviceKind='MuMu',[int]$AdbServerPort=5061,[ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',[string]$OutputDirectory,[switch]$RunSelfTests)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'LevelStreamingEvidence.ps1')
. (Join-Path $PSScriptRoot 'PlayObjectEvidence.ps1')
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
if($RunSelfTests){Test-LevelStreamingEvidence;return}
if(!$DeviceSerial -or $DeviceSerial -notmatch '^[A-Za-z0-9_.:-]+$'){throw '[LevelProduction.Device] explicit selected serial required.'}
if(!$OutputDirectory){$OutputDirectory=Join-Path $root ('Saved/Validation/level-production-android-'+$Project+'-'+[guid]::NewGuid().ToString('N'))}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path -LiteralPath (Join-Path $OutputDirectory 'report.json')){throw '[LevelProduction.Output] existing receipt is immutable.'}
New-Item -ItemType Directory -Force $OutputDirectory|Out-Null
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android -Project $Project -CompositionProfile LevelStreaming
$receipt=Assert-JetBuildReceipt $root Android Debug $graph
$sdk=if($env:ANDROID_SDK_ROOT){$env:ANDROID_SDK_ROOT}else{Join-Path $env:LOCALAPPDATA 'JetEngineToolchains/AndroidSdk'}
$adb=Join-Path $sdk 'platform-tools/adb.exe'
function Adb([string[]]$Arguments){Invoke-PlayCommand $adb (@('-P',[string]$AdbServerPort,'-s',$DeviceSerial)+$Arguments)}
$facts=@{Kind=$DeviceKind;Serial=$DeviceSerial;AdbPort=$AdbServerPort;Abis=Adb @('shell','getprop','ro.product.cpu.abilist');Api=Adb @('shell','getprop','ro.build.version.sdk');NativeBridge=Adb @('shell','getprop','ro.dalvik.vm.native.bridge');Kernel=Adb @('shell','uname','-m');Model=Adb @('shell','getprop','ro.product.model')}
if($facts.Abis -notmatch 'arm64-v8a' -or [int]$facts.Api -lt 31){throw '[LevelProduction.Device] required ABI/API unavailable.'}
$package=$graph.Identity.ApplicationId+$graph.Identity.DebugApplicationIdSuffix
$component=$package+'/'+$graph.Identity.ActivityClass
$previous=@{}
foreach($name in @('debug.jetengine.level_probe','debug.jetengine.gpu_probe','debug.jetengine.input_trace','debug.jetengine.input_drop','debug.jetengine.lifecycle_action')){$previous[$name]=Adb @('shell','getprop',$name);if($previous[$name] -notmatch '^[A-Za-z0-9_.:-]*$'){throw '[LevelProduction.Property] unexpected previous property.'}}
$profile=(Get-FileHash -LiteralPath (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash
$log=Join-Path $OutputDirectory ($Project+'.log');$logcat=$null;$observed=$null;$commands=0;$duringPreparing=$false
try{
    [void](Adb @('install','-r',$receipt.ProductionArtifact.Path))
    foreach($name in @('debug.jetengine.level_probe','debug.jetengine.gpu_probe','debug.jetengine.input_trace')){[void](Adb @('shell','setprop',$name,'1'))}
    [void](Adb @('shell','setprop','debug.jetengine.input_drop','0'))
    [void](Adb @('shell','am','force-stop',$package))
    $start=@('shell','am','start','-W','-n',$component);if($DeviceKind -eq 'MuMu'){$start+=@('--display','0')};[void](Adb $start)
    $nativeProcess=Adb @('shell','pidof',$package)
    if($nativeProcess -notmatch '^\d+$'){throw '[LevelProduction.Process] one live native process required.'}
    $logcat=Start-Process -FilePath $adb -ArgumentList @('-P',[string]$AdbServerPort,'-s',$DeviceSerial,'logcat','--pid',$nativeProcess,'-v','brief') -WindowStyle Hidden -PassThru -RedirectStandardOutput $log -RedirectStandardError (Join-Path $OutputDirectory 'logcat.stderr.log')
    $timer=[Diagnostics.Stopwatch]::StartNew()
    do{
        $text=Read-LevelStreamingLog $log
        if($commands -eq 0 -and $text -match 'event=preparing;pending=[1-9]'){$duringPreparing=$true;[void](Adb @('shell','setprop','debug.jetengine.lifecycle_action',('surface:'+([guid]::NewGuid().ToString('N')))));++$commands}
        if($commands -lt 2 -and $text -match 'event=cycle;n=2;'){[void](Adb @('shell','setprop','debug.jetengine.lifecycle_action',('surface:'+([guid]::NewGuid().ToString('N')))));$commands=2}
        $surfaceCount=@([regex]::Matches($text,'state=Ready;surface=(\d+);device=\d+;common=')|ForEach-Object {$_.Groups[1].Value}|Sort-Object -Unique).Count
        if($text -match 'event=final;cycles=120;' -and $commands -ge 1 -and $surfaceCount -ge 2){break}
        if($text -match 'Fatal signal|FATAL EXCEPTION'){throw '[LevelProduction.Native] native failure.'}
        Start-Sleep -Milliseconds 100
    }while($timer.Elapsed.TotalSeconds -lt 180)
    $observed=Assert-LevelStreamingEvidence $text $Project Android $profile
    if(@($observed.SurfaceGenerations).Count -lt 2){throw '[LevelProduction.Surface] no requalified display generation observed.'}
}finally{
    if($logcat -and !$logcat.HasExited){$logcat.Kill();$logcat.WaitForExit()}
    [void](Adb @('shell','am','force-stop',$package))
    foreach($name in $previous.Keys){[void](Adb @('shell',("setprop "+$name+" '"+$previous[$name]+"'")))}
}
$receipt|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $OutputDirectory 'build-receipt.json') -Encoding UTF8
@{Status=$observed.Status;Source=Get-JetSourceIdentity $root;Project=$Project;Device=$facts;Artifact=$receipt.ProductionArtifact;Observed=$observed;Log=$log;LogHash=(Get-FileHash -LiteralPath $log).Hash;Surface=@{Commands=$commands;PreparingObserved=$duringPreparing;Mechanism='Foundation RenderTargetChange: real unload/load, native swapchain retirement and requalified display generations';OsWindowLoss='Open';PhysicalDevice=$(if($DeviceKind -eq 'MuMu'){'Open'}else{'Selected native device'})}}|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $OutputDirectory 'report.json') -Encoding UTF8
Write-Host "Android Level streaming production: $($observed.Status); $OutputDirectory"
