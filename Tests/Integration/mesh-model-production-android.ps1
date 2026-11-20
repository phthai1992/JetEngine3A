[CmdletBinding()]
param(
    [string]$DeviceSerial,
    [ValidateSet('MuMu', 'NativeArm64')][string]$DeviceKind = 'MuMu',
    [ValidateRange(0, 65535)][int]$AdbServerPort = 0,
    [ValidateSet('Sandbox', 'ContentValidation')][string]$Project = 'Sandbox',
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
    [ValidateRange(5, 600)][int]$TimeoutSeconds = 180,
    [string]$AdbPath,
    [string]$OutputDirectory,
    [switch]$RunSelfTests
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
. (Join-Path $PSScriptRoot 'MeshModelEvidence.ps1')
if ($RunSelfTests) {
    Test-MeshModelEvidence
    # Verify explicit device/port validation never accepts missing serial or invalid port
    $badSerial = $false; try { Assert-MeshModelDeviceSelection '' 'MuMu' 5037 } catch { $badSerial = $true }
    $badPort = $false; try { Assert-MeshModelDeviceSelection '127.0.0.1:7555' 'MuMu' 0 } catch { $badPort = $true }
    $badEmu = $false; try { Assert-MeshModelDeviceSelection '127.0.0.1:7555' 'NativeArm64' 5037 @{ Abis = 'x86_64,arm64-v8a'; Api = '35'; Kernel = 'x86_64'; NativeBridge = '1' } } catch { $badEmu = $true }
    if (-not $badSerial -or -not $badPort -or -not $badEmu) {
        throw '[MeshModel.Android.SelfTest] device selection self-tests failed.'
    }
    Write-Host '[PASS] MeshModel Android runner self-tests passed (no ADB/device contact).'
    return
}

# Validate explicit target BEFORE any ADB call!
Assert-MeshModelDeviceSelection $DeviceSerial $DeviceKind $AdbServerPort
$OutputDirectory = New-MeshModelOutput $root $OutputDirectory ("mesh-model-production-android-$Project")
$report = @{
    SchemaVersion = 1
    Kind = 'MeshModelProduction'
    Platform = 'Android'
    Project = $Project
    Configuration = $Configuration
    Status = 'Failed'
    Device = @{ Serial = $DeviceSerial; Kind = $DeviceKind; AdbServerPort = $AdbServerPort }
    VisualStatus = 'Pending inspection'
    Limits = @(
        'Emulated MuMu ARM64 translation proves emulator compatibility only, never physical ARM64/thermal performance.',
        'Host RenderTargetChange reload is separate from OS TERM/INIT background kill; PID-scoped logcat stream inspected.',
        'Visual inspection of captured PNG remains separate from programmatic readiness.'
    )
}

$failure = $null; $logcat = $null
try {
    $report.Source = Get-JetSourceIdentity $root
    if ($Configuration -ne 'Debug') {
        $report.Status = 'Inconclusive'
        throw '[MeshModel.Production.Configuration] Release disables Debug-only mesh-model probe and logcat instrumentation.'
    }

    if (-not $AdbPath) {
        $sdk = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } elseif ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { Join-Path $env:LOCALAPPDATA 'JetEngineToolchains/AndroidSdk' }
        $AdbPath = Join-Path $sdk 'platform-tools/adb.exe'
    }
    $AdbPath = [IO.Path]::GetFullPath($AdbPath)
    if (-not (Test-Path -LiteralPath $AdbPath -PathType Leaf)) {
        throw "[MeshModel.Device] adb executable missing: $AdbPath"
    }
    $report.Adb = @{ Path = $AdbPath; Hash = (Get-FileHash -LiteralPath $AdbPath -Algorithm SHA256).Hash }

    function Invoke-SelectedAdb([string[]]$Arguments, [int]$WaitSec = 30) {
        $fullArgs = @('-P', [string]$AdbServerPort, '-s', $DeviceSerial) + $Arguments
        $oldEap = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
        try {
            $out = (& $AdbPath @fullArgs 2>&1 | Out-String)
            $code = $LASTEXITCODE
        } finally { $ErrorActionPreference = $oldEap }
        if ($code -ne 0) { throw "[MeshModel.ADB] adb $($Arguments -join ' ') failed (exit=$code): $out" }
        return $out.Trim()
    }

    # Build opt-in Android Debug APK with -IncludeOptInModels (includes pre-publish VerifyCodec check!)
    & (Join-Path $root 'Scripts/Build/Android/BuildJetEngineAndroid.ps1') -Configuration Debug -Project $Project -CompositionProfile LevelStreaming -IncludeOptInModels -SkipPrerequisites | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "[MeshModel.Build] BuildJetEngineAndroid failed for $Project." }

    $graph = & (Join-Path $root 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -Platform Android -Project $Project -CompositionProfile LevelStreaming
    $srcApk = [IO.Path]::GetFullPath((Join-Path $root $graph.Outputs.Apks.Debug))
    $archivedApk = Join-Path $OutputDirectory 'selected.apk'
    Copy-Item -LiteralPath $srcApk -Destination $archivedApk -Force
    $apkHash = (Get-FileHash -LiteralPath $archivedApk -Algorithm SHA256).Hash

    $manifestPath = Join-Path $root ($graph.Outputs.IntermediateRoot + "/ProjectSelection/$Project/cooked/manifest.json")
    $manifest = Get-Content -Raw $manifestPath | ConvertFrom-Json
    $reqRoots = if ($Project -eq 'Sandbox') {
        @('71b70d5a-30b8-49dc-bb48-97cc3c320401', '71b70d5a-30b8-49dc-bb48-97cc3c320402')
    } else {
        @('4f649258-f969-451e-96b9-e7b7f3120401', '4f649258-f969-451e-96b9-e7b7f3120402')
    }
    Assert-MeshModelManifest $manifest $Project 'Android' $reqRoots

    if ((Invoke-SelectedAdb @('get-state')) -cne 'device') {
        throw "[MeshModel.Device] selected device '$DeviceSerial' is not connected/authorized."
    }
    $facts = @{
        Serial = $DeviceSerial
        Kind = $DeviceKind
        AdbServerPort = $AdbServerPort
        Abis = Invoke-SelectedAdb @('shell', 'getprop', 'ro.product.cpu.abilist')
        Api = Invoke-SelectedAdb @('shell', 'getprop', 'ro.build.version.sdk')
        NativeBridge = Invoke-SelectedAdb @('shell', 'getprop', 'ro.dalvik.vm.native.bridge')
        Kernel = Invoke-SelectedAdb @('shell', 'uname', '-m')
        Model = Invoke-SelectedAdb @('shell', 'getprop', 'ro.product.model')
        Emulator = Invoke-SelectedAdb @('shell', 'getprop', 'ro.kernel.qemu')
    }
    Assert-MeshModelDeviceSelection $DeviceSerial $DeviceKind $AdbServerPort $facts
    if ($DeviceKind -eq 'NativeArm64' -and $facts.Emulator -eq '1') {
        throw '[MeshModel.Device] emulator cannot certify NativeArm64.'
    }
    $report.Device = $facts

    $package = $graph.Identity.ApplicationId + $graph.Identity.DebugApplicationIdSuffix
    $component = $package + '/' + $graph.Identity.ActivityClass
    $report.Package = @{ Id = $package; Activity = $graph.Identity.ActivityClass; Abi = 'arm64-v8a'; ArchivedArtifact = $archivedApk; Hash = $apkHash; ManifestHash = (Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash }

    $propNames = @(
        'debug.jetengine.mesh_model_probe', 'debug.jetengine.mesh_model_hold',
        'debug.jetengine.component_probe', 'debug.jetengine.level_probe', 'debug.jetengine.level_lifecycle',
        'debug.jetengine.gpu_probe', 'debug.jetengine.input_trace', 'debug.jetengine.input_drop',
        'debug.jetengine.lifecycle_action'
    )
    $prevProps = @{}
    foreach ($pn in $propNames) {
        $prevProps[$pn] = Invoke-SelectedAdb @('shell', 'getprop', $pn)
    }

    try {
        [IO.File]::WriteAllText((Join-Path $OutputDirectory 'install.log'), (Invoke-SelectedAdb @('install', '-r', $archivedApk) 120))
        [void](Invoke-SelectedAdb @('shell', 'am', 'force-stop', $package))
        [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.mesh_model_probe', '1'))
        [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.mesh_model_hold', '1'))
        [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.component_probe', '0'))
        [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.level_probe', '0'))
        [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.level_lifecycle', '0'))
        [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.gpu_probe', '1'))
        [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.input_trace', '1'))
        [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.input_drop', '0'))
        [void](Invoke-SelectedAdb @('shell', "setprop debug.jetengine.lifecycle_action ''"))

        $since = Invoke-SelectedAdb @('shell', "date '+%m-%d %H:%M:%S.000'")
        $startArgs = @('shell', 'am', 'start', '-W', '-n', $component)
        if ($DeviceKind -eq 'MuMu') { $startArgs += @('--display', '0') }
        $launch = Invoke-SelectedAdb $startArgs 30
        [IO.File]::WriteAllText((Join-Path $OutputDirectory 'launch.log'), $launch)
        if ($launch -notmatch 'Status:\s*ok\b') { throw "[MeshModel.Process] Android activity launch failed: $launch" }

        $nativePid = Invoke-SelectedAdb @('shell', 'pidof', $package)
        if ($nativePid -cnotmatch '^[1-9][0-9]*$') { throw "[MeshModel.Process] expected single PID; got '$nativePid'." }
        $report.ProcessId = [int]$nativePid

        $logPath = Join-Path $OutputDirectory 'logcat.log'
        $errPath = Join-Path $OutputDirectory 'logcat.stderr.log'
        $logcat = Start-Process -FilePath $AdbPath -ArgumentList @('-P', [string]$AdbServerPort, '-s', $DeviceSerial, 'logcat', '--pid', $nativePid, '-T', "`"$since`"", '-v', 'threadtime') -WindowStyle Hidden -PassThru -RedirectStandardOutput $logPath -RedirectStandardError $errPath
        $null = $logcat.Handle

        $timer = [Diagnostics.Stopwatch]::StartNew()
        $captured = $false; $surfReq = $false; $done = $false
        $destPng = Join-Path $OutputDirectory "$Project-android.png"
        do {
            if ($logcat.HasExited) { throw '[MeshModel.Transport] logcat exited prematurely.' }
            $text = Read-MeshModelLog $logPath
            if ($text -match 'Fatal signal|FATAL EXCEPTION|"stage":"Play\.Failure"') {
                throw '[MeshModel.Process] native failure detected in Android logcat.'
            }
            if (-not $captured -and $text -match 'event=visual_ready;cycle=0;instances=12;') {
                Start-Sleep -Milliseconds 400
                # Capture the app's physical Vulkan display to a device file and pull cleanly (avoids exec-out multi-display warning text in PNG stream)
                $stacks = Invoke-SelectedAdb @('shell', 'am', 'stack', 'list')
                $task = [regex]::Match($stacks, '(?s)RootTask id=(\d+)[^\r\n]*displayId=(\d+)[^\r\n]*\r?\n(?:(?!RootTask id=).)*' + [regex]::Escape($component))
                $captureDisplay = $null
                if ($task.Success) {
                    $displayMap = Invoke-SelectedAdb @('shell', 'dumpsys', 'display')
                    $logical = $task.Groups[2].Value
                    $display = [regex]::Match($displayMap, '(?ms)^  Display ' + $logical + ':\r?\n(?:(?!^  Display \d+:).)*?uniqueId "local:(\d+)"')
                    if ($display.Success) { $captureDisplay = $display.Groups[1].Value }
                }
                $remote = '/data/local/tmp/jetengine-meshmodel-' + [guid]::NewGuid().ToString('N') + '.png'
                try {
                    $scArgs = if ($captureDisplay) { @('shell', 'screencap', '-p', '-d', $captureDisplay, $remote) } else { @('shell', 'screencap', '-p', $remote) }
                    [void](Invoke-SelectedAdb $scArgs)
                    [void](Invoke-SelectedAdb @('pull', $remote, $destPng))
                } finally {
                    if ($remote -match '^/data/local/tmp/jetengine-meshmodel-[a-f0-9]{32}\.png$') {
                        try { [void](Invoke-SelectedAdb @('shell', 'rm', $remote)) } catch {}
                    }
                }
                [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.mesh_model_hold', '0'))
                $captured = $true
            }
            if (-not $surfReq -and $text -match 'event=need_surface;') {
                [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.lifecycle_action', ('surface:' + ([guid]::NewGuid().ToString('N')))))
                $surfReq = $true; $report.SurfaceRequested = $true
            }
            if ($text -match 'event=done;cycles=100;' -and $surfReq -and $captured) {
                $done = $true; break
            }
            Start-Sleep -Milliseconds 100
        } while ($timer.Elapsed.TotalSeconds -lt $TimeoutSeconds)

        if (-not $done -or -not $captured -or -not $surfReq) {
            throw "[MeshModel.Timeout] Android MeshModel probe incomplete (captured=$captured;surfReq=$surfReq;done=$done)."
        }

        [void](Invoke-SelectedAdb @('shell', 'setprop', 'debug.jetengine.lifecycle_action', ('quit:' + ([guid]::NewGuid().ToString('N')))))
        $drainTimer = [Diagnostics.Stopwatch]::StartNew(); $closed = $false
        do {
            $text = Read-MeshModelLog $logPath
            if ($text -match '"stage":"session\.shutdown"[^\r\n]*"outcome":"success"') { $closed = $true; break }
            Start-Sleep -Milliseconds 100
        } while ($drainTimer.Elapsed.TotalSeconds -lt 30)
        if (-not $closed) { throw '[MeshModel.Shutdown] certified session.shutdown missing in Android logcat.' }

        $capInfo = Assert-MeshModelCapture $destPng
        $finalLog = Read-MeshModelLog $logPath
        $errLog = Read-MeshModelLog $errPath
        if ($errLog.Trim()) { throw "[MeshModel.Transport] logcat stderr non-empty: $errLog" }
        $profileHash = (Get-FileHash -LiteralPath (Join-Path $root 'Docs/Validation/resource-budgets.md') -Algorithm SHA256).Hash
        $report.Observed = Assert-MeshModelEvidence $finalLog $Project 'Android' $profileHash $manifest $null 'Debug'
        $report.VisualCapture = $capInfo
        $report.VisualStatus = $capInfo.VisualStatus
        $report.Status = 'Passed'
        $report.SourceAfter = Get-JetSourceIdentity $root
        $report.SourceFrozen = $true
    } finally {
        if ($logcat -and -not $logcat.HasExited) { $logcat.Kill(); $logcat.WaitForExit() }
        [void](Invoke-SelectedAdb @('shell', 'am', 'force-stop', $package))
        foreach ($pn in $propNames) {
            try { [void](Invoke-SelectedAdb @('shell', "setprop $pn '$($prevProps[$pn])'")) } catch {}
        }
    }
} catch {
    $failure = $_
    $report.Error = $_.Exception.Message
    if ($report.Status -ne 'Inconclusive') {
        $report.Status = if ($report.Error -match '^\[MeshModel\.(?:Evidence\.Loss|Transport|Timeout)') { 'Inconclusive' } else { 'Failed' }
    }
} finally {
    Write-MeshModelJson (Join-Path $OutputDirectory 'report.json') $report
}

Write-Host "Android MeshModel production ($Project): $($report.Status); $OutputDirectory"
if ($failure) { throw $failure }
if ($report.Status -ne 'Passed') { throw "[MeshModel.Production.$($report.Status)] inspect $OutputDirectory/report.json" }
