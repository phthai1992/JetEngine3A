[CmdletBinding()]
param(
    [string]$DeviceSerial,
    [ValidateSet('MuMu','NativeArm64')][string]$DeviceKind,
    [ValidateRange(0,65535)][int]$AdbServerPort=0,
    [ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',
    [ValidateSet('Debug','Release')][string]$Configuration='Debug',
    [ValidateRange(5,600)][int]$TimeoutSeconds=180,
    [string]$AdbPath,
    [string]$OutputDirectory,
    [switch]$RunSelfTests
)
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'ComponentEvidence.ps1')
if($RunSelfTests){Test-ComponentEvidence;Test-ComponentRunnerControls $root;return}
$OutputDirectory=New-ComponentOutput $root $OutputDirectory ('component-production-android-'+$Project)
$report=@{SchemaVersion=1;Kind='ComponentProduction';Platform='Android';Project=$Project;Configuration=$Configuration;Status='Failed';
    Device=@{Serial=$DeviceSerial;Kind=$DeviceKind;AdbServerPort=$AdbServerPort};VisualStatus='Pending inspection';
    Limits=@('Device kind is explicitly declared and checked against observed ABI/kernel/bridge; emulation never proves physical ARM64.',
        'Host RenderTargetChange is separate from OS TERM/INIT. Android has no host Core export; this run assesses the complete PID-scoped observer stream.',
        'No FPS, thermal/battery or universal device claim.')}
$failure=$null;$logcat=$null;$binding=$null
try {
    # Validation precedes even the first ADB call. Self-tests never require a
    # device; production never takes the first connected target implicitly.
    Assert-ComponentDeviceSelection $DeviceSerial $DeviceKind $AdbServerPort
    $report.Source=Get-JetSourceIdentity $root
    if($Configuration -ne 'Debug') {
        $report.Status='Inconclusive'
        throw '[Component.Production.Configuration] Release disables native component probe selection/observations; use Debug for this production journey.'
    }
    $binding=Get-ComponentBinding $root Android $Configuration $Project
    $graph=$binding.Graph;$binding.Remove('Graph')
    Write-ComponentJson (Join-Path $OutputDirectory 'binding.json') $binding
    # Archive the exact selected package so later shared-output relinks do not
    # destroy the package provenance of this attempt.
    $apk=Join-Path $OutputDirectory 'selected.apk'
    Copy-Item -LiteralPath $binding.Artifact.Path -Destination $apk
    if((Get-FileHash -LiteralPath $apk).Hash -cne $binding.Artifact.Hash){throw '[Component.Package] package copy changed.'}
    Assert-ComponentApkContent $apk (Split-Path -Parent $binding.Manifest)
    $inspection=Invoke-PlayCommand 'powershell.exe' @('-NoProfile','-ExecutionPolicy','Bypass','-File',
        (Join-Path $PSScriptRoot 'android-package-validation.ps1'),'-ApkPath',$apk,'-Configuration',$Configuration,'-Project',$Project,'-CompositionProfile','LevelStreaming') 120
    [IO.File]::WriteAllText((Join-Path $OutputDirectory 'package-inspection.log'),$inspection)
    if(!$AdbPath) {
        $sdk=if($env:ANDROID_SDK_ROOT){$env:ANDROID_SDK_ROOT}elseif($env:ANDROID_HOME){$env:ANDROID_HOME}else{Join-Path $env:LOCALAPPDATA 'JetEngineToolchains/AndroidSdk'}
        $AdbPath=Join-Path $sdk 'platform-tools/adb.exe'
    }
    $AdbPath=[IO.Path]::GetFullPath($AdbPath)
    if(!(Test-Path -LiteralPath $AdbPath -PathType Leaf)){throw '[Component.Device] adb executable unavailable.'}
    $report.Adb=@{Path=$AdbPath;Hash=(Get-FileHash -LiteralPath $AdbPath).Hash}
    $adb={param([string[]]$Arguments)
        Invoke-PlayCommand $AdbPath (@('-P',[string]$AdbServerPort,'-s',$DeviceSerial)+$Arguments) $(if($Arguments[0] -eq 'install'){120}else{15})
    }
    if((& $adb @('get-state')) -cne 'device'){throw '[Component.Device] explicitly selected device is not connected/authorized.'}
    $facts=@{Serial=$DeviceSerial;Kind=$DeviceKind;AdbServerPort=$AdbServerPort;
        Abis=(& $adb @('shell','getprop','ro.product.cpu.abilist'));Api=(& $adb @('shell','getprop','ro.build.version.sdk'));
        NativeBridge=(& $adb @('shell','getprop','ro.dalvik.vm.native.bridge'));Kernel=(& $adb @('shell','uname','-m'));
        Model=(& $adb @('shell','getprop','ro.product.model'));Emulator=(& $adb @('shell','getprop','ro.kernel.qemu'))}
    Assert-ComponentDeviceSelection $DeviceSerial $DeviceKind $AdbServerPort $facts
    if($DeviceKind -eq 'NativeArm64' -and $facts.Emulator -eq '1'){throw '[Component.Device] emulator cannot certify a physical NativeArm64 selection.'}
    $report.Device=$facts
    $package=$graph.Identity.ApplicationId+$graph.Identity.DebugApplicationIdSuffix
    $component=$package+'/'+$graph.Identity.ActivityClass
    $report.Package=@{Id=$package;Activity=$graph.Identity.ActivityClass;Abi='arm64-v8a';ArchivedArtifact=$apk;Hash=$binding.Artifact.Hash}
    $properties=@{'debug.jetengine.component_probe'='1';'debug.jetengine.level_probe'='0';'debug.jetengine.level_lifecycle'='0';
        'debug.jetengine.gpu_probe'='1';'debug.jetengine.input_trace'='1';'debug.jetengine.input_drop'='0';'debug.jetengine.lifecycle_action'=''}
    Invoke-ComponentProperties $adb $properties {
        $log=Join-Path $OutputDirectory 'logcat.log';$stderr=Join-Path $OutputDirectory 'logcat.stderr.log'
        try {
            [IO.File]::WriteAllText((Join-Path $OutputDirectory 'install.log'),(& $adb @('install','-r',$apk)))
            [void](& $adb @('shell','am','force-stop',$package))
            # The capture includes startup records already in the selected PID's
            # buffer and then streams continuously. No global logcat clear.
            $since=& $adb @('shell',"date '+%m-%d %H:%M:%S.000'")
            if($since -cnotmatch '^\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.000$'){throw '[Component.Device] device log timestamp unavailable.'}
            $start=@('shell','am','start','-W','-n',$component)
            if($DeviceKind -eq 'MuMu'){$start+=@('--display','0')}
            $launch=& $adb $start
            [IO.File]::WriteAllText((Join-Path $OutputDirectory 'launch.log'),$launch)
            if($launch -match '(?im)^\s*(?:Error|Exception)' -or $launch -notmatch 'Status:\s*ok\b'){throw '[Component.Process] selected Android activity did not launch successfully.'}
            $nativeProcess=& $adb @('shell','pidof',$package)
            if($nativeProcess -cnotmatch '^[1-9][0-9]*$'){throw '[Component.Process] one live selected package process is required.'}
            $report.ProcessId=[int]$nativeProcess;$report.LogSince=$since
            # Start-Process needs explicit quoting for the space-bearing -T value.
            $logArguments=@('-P',[string]$AdbServerPort,'-s',$DeviceSerial,'logcat','--pid',$nativeProcess,'-T',('"'+$since+'"'),'-v','threadtime')
            $logcat=Start-Process -FilePath $AdbPath -ArgumentList $logArguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $log -RedirectStandardError $stderr
            $null=$logcat.Handle
            $timer=[Diagnostics.Stopwatch]::StartNew();$done=$false;$surfaceRequested=$false
            do {
                if($logcat.HasExited){throw '[Component.Transport] selected PID logcat stream ended prematurely.'}
                $text=Read-ComponentLog $log
                if($text -match 'Fatal signal|FATAL EXCEPTION|"stage":"Play.Failure"'){throw '[Component.Process] managed/native failure.'}
                if(!$surfaceRequested -and $text -match 'event=stream_gone;') {
                    [void](& $adb @('shell','setprop','debug.jetengine.lifecycle_action',('surface:'+([guid]::NewGuid().ToString('N')))))
                    $surfaceRequested=$true;$report.SurfaceRequested=$true
                }
                if($text -match 'event=done;cycles=100;surface=1'){$done=$true;break}
                Start-Sleep -Milliseconds 100
            } while($timer.Elapsed.TotalSeconds -lt $TimeoutSeconds)
            if(!$done -or !$surfaceRequested){throw '[Component.Timeout] complete real component/surface journey was not observed.'}
            [void](& $adb @('shell','setprop','debug.jetengine.lifecycle_action',('quit:'+([guid]::NewGuid().ToString('N')))))
            $drain=[Diagnostics.Stopwatch]::StartNew();$closed=$false
            do {
                $text=Read-ComponentLog $log
                if($text -match '"stage":"session.shutdown"[^\r\n]*"outcome":"success"'){$closed=$true;break}
                if($logcat.HasExited){throw '[Component.Transport] capture ended before native shutdown.'}
                Start-Sleep -Milliseconds 100
            } while($drain.Elapsed.TotalSeconds -lt 30)
            if(!$closed){throw '[Component.Shutdown] selected application did not certify native shutdown.'}
            $factsAfter=@{Abis=(& $adb @('shell','getprop','ro.product.cpu.abilist'));Api=(& $adb @('shell','getprop','ro.build.version.sdk'));
                NativeBridge=(& $adb @('shell','getprop','ro.dalvik.vm.native.bridge'));Kernel=(& $adb @('shell','uname','-m'))}
            foreach($key in $factsAfter.Keys){if($factsAfter[$key] -cne $facts[$key]){throw '[Component.Device] device/ABI/bridge changed during execution.'}}
        } finally {
            if($logcat){if(!$logcat.HasExited){$logcat.Kill();$logcat.WaitForExit()};$logcat.Dispose()}
            [void](& $adb @('shell','am','force-stop',$package))
        }
    }
    $text=Read-ComponentLog (Join-Path $OutputDirectory 'logcat.log')
    $stderrText=Read-ComponentLog (Join-Path $OutputDirectory 'logcat.stderr.log')
    if($stderrText.Trim()){throw '[Component.Transport] logcat reported transport/export errors; original stderr is preserved.'}
    Assert-ComponentShutdown $text
    Assert-ComponentBinding $binding (Get-JetSourceIdentity $root) (Join-Path $root 'Docs/Validation/resource-budgets.md')
    if((Get-FileHash -LiteralPath $apk).Hash -cne $binding.Artifact.Hash){throw '[Component.Package] archived package changed during execution.'}
    $report.Observed=Assert-ComponentProduction $text $Project Android $binding.ProfileHash
    $report.Status=$report.Observed.Status
    $report.SourceAfter=Get-JetSourceIdentity $root;$report.SourceFrozen=$true
    $report.SurfaceMechanism='Selected device/package host property: actual RenderTargetChange unload/load and requalified generations'
} catch {$failure=$_;$report.Error=$_.Exception.Message;if($report.Status -ne 'Inconclusive'){$report.Status=Get-ComponentFailureStatus $report.Error}}
finally {
    $report.Files=Get-ComponentFileRecords $OutputDirectory
    Write-ComponentJson (Join-Path $OutputDirectory 'report.json') $report
}
Write-Host "Android component production: $($report.Status); $OutputDirectory"
if($failure){throw $failure}
if($report.Status -ne 'Passed'){throw "[Component.Production.$($report.Status)] inspect the preserved report and original logs."}
