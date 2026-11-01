[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$DeviceSerial,[ValidateSet('MuMu','NativeArm64')][string]$DeviceKind='MuMu',[int]$AdbServerPort=5061)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$directory=Join-Path $root ('Saved/Validation/gpu-production-android-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $directory|Out-Null
$adb=Join-Path $env:ANDROID_SDK_ROOT 'platform-tools/adb.exe'
function Adb([string[]]$Arguments){
    $oldError=$ErrorActionPreference;$ErrorActionPreference='Continue'
    try{$output=(& $adb -P $AdbServerPort -s $DeviceSerial @Arguments 2>&1|Out-String);$code=$LASTEXITCODE}finally{$ErrorActionPreference=$oldError}
    if($code){throw "[GpuProduction.Adb] $output"};$output.Trim()
}
$graph=& (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android
$apk=Join-Path $root $graph.Outputs.Apks.Debug
$package=$graph.Identity.ApplicationId+$graph.Identity.DebugApplicationIdSuffix
$facts=@{Kind=$DeviceKind;Serial=$DeviceSerial;Abis=Adb @('shell','getprop','ro.product.cpu.abilist');Api=Adb @('shell','getprop','ro.build.version.sdk');NativeBridge=Adb @('shell','getprop','ro.dalvik.vm.native.bridge')}
if($facts.Abis -notmatch 'arm64-v8a' -or ($DeviceKind -eq 'NativeArm64' -and $facts.Abis -notmatch '^arm64-v8a')){throw '[GpuProduction.Device] Selected native ABI unavailable.'}
$oldProbe=Adb @('shell','getprop','debug.jetengine.gpu_probe');$oldPresent=Adb @('shell','getprop','debug.jetengine.present_mode')
try{
    [void](Adb @('install','-r',$apk));[void](Adb @('shell','am','force-stop',$package))
    [void](Adb @('shell','setprop','debug.jetengine.gpu_probe','1'))
    [void](Adb @('shell',"setprop debug.jetengine.present_mode ''"))
    [void](Adb @('shell','am','start','-W','-n',($package+'/'+$graph.Identity.ActivityClass)))
    $timer=[Diagnostics.Stopwatch]::StartNew();$text=''
    do{
        $nativeProcess=Adb @('shell','pidof',$package)
        if($nativeProcess -notmatch '^\d+$'){throw '[GpuProduction.Process] Native app exited before its witness.'}
        $text=Adb @('logcat','-d','--pid',$nativeProcess)
        if($text -match 'JetEngineGpuUploadProbe'){break}
        Start-Sleep -Milliseconds 100
    }while($timer.Elapsed.TotalSeconds -lt 15)
    $log=Join-Path $directory 'native.log';[IO.File]::WriteAllText($log,$text)
    $match=[regex]::Match($text,'JetEngineGpuLifetimeProbe outcome=Success;epoch=(\d+);allocationBytes=(\d+);submitted=(\d+);completed=(\d+);nativePending=1;retained=1;discardResolved=1')
    if(!$match.Success -or [uint64]$match.Groups[2].Value -eq 0 -or $match.Groups[3].Value -ne $match.Groups[4].Value){throw '[GpuProduction.Proof] Actual pending-fence retention/discard/reclaim witness missing.'}
    $transfer=[regex]::Match($text,'JetEngineGpuUploadProbe outcome=Success;epoch=(\d+);bufferBytes=(\d+);peakFrameBytes=(\d+);frameAllowance=(\d+);frames=2;partialPending=1;finalResident=1')
    if(!$transfer.Success -or [uint64]$transfer.Groups[2].Value -le [uint64]$transfer.Groups[4].Value -or [uint64]$transfer.Groups[3].Value -gt [uint64]$transfer.Groups[4].Value){throw '[GpuProduction.Upload] Real split upload/final-fence witness missing.'}
}finally{
    [void](Adb @('shell','am','force-stop',$package))
    foreach($entry in @(@('debug.jetengine.gpu_probe',$oldProbe),@('debug.jetengine.present_mode',$oldPresent))){
        if($entry[1]){[void](Adb @('shell','setprop',$entry[0],$entry[1]))}else{[void](Adb @('shell',("setprop "+$entry[0]+" ''")))}
    }
}
. (Join-Path $root 'Tests/Validation/ValidationEvidence.ps1')
@{Status='Passed';Source=Get-JetSourceIdentity $root;Configuration='Debug';Api='Vulkan';Device=$facts;ArtifactHash=(Get-FileHash $apk).Hash;
    ProfileHash=(Get-FileHash (Join-Path $root 'specs/010-architecture-remediation/p1-resource-budgets.md')).Hash;Witness=$match.Value;UploadWitness=$transfer.Value;Log=$log;LogHash=(Get-FileHash $log).Hash}|
    ConvertTo-Json -Depth 6|Set-Content -Encoding UTF8 (Join-Path $directory 'report.json')
Write-Host "Actual native Vulkan pending-fence retention and acquired-image discard passed: $directory"
