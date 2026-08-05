[CmdletBinding()]
param(
    [string]$DeviceSerial,
    [string]$ApkPath,
    [string]$AdbPath,
    [ValidateRange(1, 3)][int]$AttemptCount = 3,
    [ValidateRange(1, 60)][int]$StartupTimeoutSeconds = 8,
    [switch]$RunSelfTests
)

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$applicationId = 'com.jetengine.sandbox.debug'
$activity = 'com.forge.unittest.ForgeBaseActivity'
$component = "$applicationId/$activity"
$script:AdbFixtureResponses = $null

function Stop-DeviceValidation([string]$Stage, [string]$Message) {
    throw "[$Stage] $Message"
}

function Resolve-AdbExecutable([string]$Requested) {
    if ($Requested) {
        $resolved = [IO.Path]::GetFullPath($Requested)
        if (-not (Test-Path -LiteralPath $resolved -PathType Leaf)) {
            Stop-DeviceValidation 'Device.Connection' "adb does not exist: $resolved"
        }
        return $resolved
    }
    $command = Get-Command adb.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    $sdkRoot = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { $env:ANDROID_HOME }
    if ($sdkRoot) {
        $candidate = Join-Path $sdkRoot 'platform-tools\adb.exe'
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            return [IO.Path]::GetFullPath($candidate)
        }
    }
    Stop-DeviceValidation 'Device.Connection' `
        'adb.exe was not found; install Android platform-tools or pass -AdbPath.'
}

function Invoke-AdbCommand([string[]]$Arguments) {
    $key = $Arguments -join ' '
    if ($null -ne $script:AdbFixtureResponses) {
        if (-not $script:AdbFixtureResponses.ContainsKey($key)) {
            Stop-DeviceValidation 'Device.SelfTest' "unexpected adb command: $key"
        }
        $queue = $script:AdbFixtureResponses[$key]
        if ($queue.Count -eq 0) {
            Stop-DeviceValidation 'Device.SelfTest' "no fixture response remains for: $key"
        }
        return $queue.Dequeue()
    }

    $timer = [Diagnostics.Stopwatch]::StartNew()
    try {
        $output = (& $script:ResolvedAdb @Arguments 2>&1 | Out-String).Trim()
        $exitCode = $LASTEXITCODE
    } catch {
        $timer.Stop()
        Stop-DeviceValidation 'Device.Connection' `
            "adb invocation failed for '$key': $($_.Exception.Message)"
    }
    $timer.Stop()
    return [pscustomobject]@{
        Output = $output
        ExitCode = $exitCode
        ElapsedMs = [int]$timer.ElapsedMilliseconds
    }
}

function Invoke-DeviceAdb([string]$Serial, [string[]]$Arguments) {
    return Invoke-AdbCommand (@('-s', $Serial) + $Arguments)
}

function Get-DeviceFailureStage([string]$Output, [string]$DefaultStage) {
    if ($Output -match '(?i)INSTALL_FAILED_INSUFFICIENT_STORAGE|not enough space|insufficient storage') {
        return 'Device.Storage'
    }
    if ($Output -match '(?i)device (?:offline|unauthorized|not found)|no devices|disconnected|closed|transport error') {
        return 'Device.Connection'
    }
    return $DefaultStage
}

function Assert-AdbSuccess($Result, [string]$DefaultStage, [string]$Action) {
    if ($Result.ExitCode -ne 0) {
        $stage = Get-DeviceFailureStage $Result.Output $DefaultStage
        Stop-DeviceValidation $stage "$Action failed: $($Result.Output)"
    }
}

function Assert-ProcessQueryConnection($Result) {
    if ($Result.ExitCode -eq 0) { return }
    $stage = Get-DeviceFailureStage $Result.Output 'Device.Launch'
    if ($stage -eq 'Device.Connection') {
        Stop-DeviceValidation $stage "reading Sandbox process id failed: $($Result.Output)"
    }
    # `pidof` returns a non-zero exit code when the app process has already died.
    # Continue to logcat so a launch fatal is classified and preserved correctly.
}

function ConvertFrom-AdbDeviceList([string]$Text) {
    $devices = @()
    foreach ($line in ($Text -split "`r?`n")) {
        if ($line -match '^\s*List of devices attached' -or -not $line.Trim()) { continue }
        if ($line -match '^([^\s]+)\s+([^\s]+)(?:\s+(.*))?$') {
            $devices += [pscustomobject]@{
                Serial = $matches[1]
                State = $matches[2]
                Details = $matches[3]
            }
        }
    }
    return $devices
}

function Select-AndroidDevice([object[]]$Devices, [string]$RequestedSerial) {
    if ($RequestedSerial) {
        $matches = @($Devices | Where-Object { $_.Serial -eq $RequestedSerial })
        if ($matches.Count -eq 0) {
            Stop-DeviceValidation 'Device.Connection' `
                "selected serial '$RequestedSerial' is disconnected or not listed by adb."
        }
        $selected = $matches[0]
    } else {
        if ($Devices.Count -eq 0) {
            Stop-DeviceValidation 'Device.Selection' `
                'no Android device is listed; connect one device or pass -DeviceSerial.'
        }
        if ($Devices.Count -gt 1) {
            Stop-DeviceValidation 'Device.Selection' `
                "multiple devices are listed ($($Devices.Serial -join ', ')); pass -DeviceSerial."
        }
        $selected = $Devices[0]
    }
    if ($selected.State -ne 'device') {
        Stop-DeviceValidation 'Device.Connection' `
            "device '$($selected.Serial)' state is '$($selected.State)'; authorize/reconnect it."
    }
    return $selected
}

function ConvertFrom-PackedVulkanVersion([string]$FeatureText) {
    $match = [regex]::Match($FeatureText,
        'android\.hardware\.vulkan\.version\s*[=:]\s*(\d+)',
        [Text.RegularExpressions.RegexOptions]::IgnoreCase)
    if (-not $match.Success) {
        return [pscustomobject]@{
            State = 'Unknown'; Packed = $null; Major = $null; Minor = $null; Patch = $null
        }
    }
    [uint64]$packed = 0
    if (-not [uint64]::TryParse($match.Groups[1].Value, [ref]$packed)) {
        return [pscustomobject]@{
            State = 'Unknown'; Packed = $null; Major = $null; Minor = $null; Patch = $null
        }
    }
    return [pscustomobject]@{
        State = 'Known'
        Packed = $packed
        Major = [int](($packed -shr 22) -band 0x3ff)
        Minor = [int](($packed -shr 12) -band 0x3ff)
        Patch = [int]($packed -band 0xfff)
    }
}

function Assert-DeviceCapabilityText([string]$ApiText, [string]$AbiText,
                                     [string]$FeatureText, [string]$ModelText) {
    [int]$api = 0
    if (-not [int]::TryParse($ApiText.Trim(), [ref]$api)) {
        Stop-DeviceValidation 'Device.Capability' "unreadable Android API value: $ApiText"
    }
    if ($api -lt 31) {
        Stop-DeviceValidation 'Device.Capability' "Android API $api is below required API 31."
    }
    $abis = @($AbiText.Trim() -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
    if ($abis -notcontains 'arm64-v8a') {
        Stop-DeviceValidation 'Device.Capability' `
            "device ABI list does not include arm64-v8a: $($abis -join ',')"
    }
    $vulkan = ConvertFrom-PackedVulkanVersion $FeatureText
    if ($vulkan.State -eq 'Known' -and
        ($vulkan.Major -lt 1 -or ($vulkan.Major -eq 1 -and $vulkan.Minor -lt 1))) {
        Stop-DeviceValidation 'Device.Capability' `
            "known Vulkan version $($vulkan.Major).$($vulkan.Minor).$($vulkan.Patch) is below 1.1."
    }
    return [pscustomobject]@{
        Api = $api
        Abis = $abis
        Model = $ModelText.Trim()
        Vulkan = $vulkan
    }
}

function Get-DeviceCapabilities([string]$Serial) {
    $api = Invoke-DeviceAdb $Serial @('shell','getprop','ro.build.version.sdk')
    Assert-AdbSuccess $api 'Device.Connection' 'reading Android API'
    $abis = Invoke-DeviceAdb $Serial @('shell','getprop','ro.product.cpu.abilist')
    Assert-AdbSuccess $abis 'Device.Connection' 'reading ABI list'
    $model = Invoke-DeviceAdb $Serial @('shell','getprop','ro.product.model')
    Assert-AdbSuccess $model 'Device.Connection' 'reading device model'
    $features = Invoke-DeviceAdb $Serial @('shell','pm','list','features')
    Assert-AdbSuccess $features 'Device.Connection' 'reading device features'
    return Assert-DeviceCapabilityText $api.Output $abis.Output $features.Output $model.Output
}

function Save-DeviceFailureLog([string]$Serial, [string]$Content, [string]$Label) {
    $root = Join-Path $repoRoot 'Saved\AndroidValidation'
    New-Item -ItemType Directory -Force -Path $root | Out-Null
    $safeSerial = $Serial -replace '[^A-Za-z0-9_.-]', '_'
    $stamp = [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff')
    $path = Join-Path $root "$Label-$safeSerial-$stamp.log"
    [IO.File]::WriteAllText($path, $Content, [Text.UTF8Encoding]::new($false))
    return $path
}

function Assert-HealthyLaunchLog([string]$Serial, [string]$LogText,
                                 [bool]$RequireVulkanFallbackEvidence) {
    $fatalPattern = '(?im)FATAL EXCEPTION|AndroidRuntime.*FATAL|Fatal signal|SIGSEGV|ANR in|JetEngineLifecycle .*"outcome":"failure"'
    if ($LogText -match $fatalPattern) {
        $saved = Save-DeviceFailureLog $Serial $LogText 'device-smoke-fatal'
        Stop-DeviceValidation 'Device.Launch' "fatal log detected; preserved log: $saved"
    }
    $presentation = $LogText -match 'JetEngineLifecycle \{[^\r\n]*"stage":"presentation\.first"[^\r\n]*"outcome":"success"'
    if (-not $presentation) {
        $saved = Save-DeviceFailureLog $Serial $LogText 'device-smoke-no-presentation'
        Stop-DeviceValidation 'Device.Launch' `
            "no successful first-presentation lifecycle record; preserved log: $saved"
    }
    if ($RequireVulkanFallbackEvidence -and
        $LogText -notmatch 'JetEngineLifecycle \{[^\r\n]*"stage":"session\.init"[^\r\n]*"outcome":"success"') {
        $saved = Save-DeviceFailureLog $Serial $LogText 'device-smoke-vulkan-unknown'
        Stop-DeviceValidation 'Device.Capability' `
            "Vulkan feature is Unknown and renderer/session initialization evidence is absent; preserved log: $saved"
    }
}

function Test-FirstPresentation([string]$LogText) {
    return $LogText -match `
        'JetEngineLifecycle \{[^\r\n]*"stage":"presentation\.first"[^\r\n]*"outcome":"success"'
}

function Assert-NoFatalLaunchLog([string]$Serial, [string]$LogText) {
    $fatalPattern = '(?im)FATAL EXCEPTION|AndroidRuntime.*FATAL|Fatal signal|SIGSEGV|ANR in|JetEngineLifecycle .*"outcome":"failure"'
    if ($LogText -match $fatalPattern) {
        $saved = Save-DeviceFailureLog $Serial $LogText 'device-smoke-fatal'
        Stop-DeviceValidation 'Device.Launch' "fatal log detected; preserved log: $saved"
    }
}

function Invoke-CleanLaunchAttempt([string]$Serial, [string]$ResolvedApk,
                                   [int]$Attempt, [int]$TimeoutSeconds,
                                   [bool]$RequireVulkanFallbackEvidence) {
    $uninstall = Invoke-DeviceAdb $Serial @('uninstall', $applicationId)
    if ($uninstall.ExitCode -ne 0 -and
        $uninstall.Output -notmatch '(?i)Unknown package|not installed') {
        $stage = Get-DeviceFailureStage $uninstall.Output 'Device.Install'
        Stop-DeviceValidation $stage "clean uninstall attempt $Attempt failed: $($uninstall.Output)"
    }

    $install = Invoke-DeviceAdb $Serial @('install', $ResolvedApk)
    Assert-AdbSuccess $install 'Device.Install' "clean install attempt $Attempt"
    $clear = Invoke-DeviceAdb $Serial @('logcat','-c')
    Assert-AdbSuccess $clear 'Device.Connection' 'clearing logcat'
    $stop = Invoke-DeviceAdb $Serial @('shell','am','force-stop',$applicationId)
    Assert-AdbSuccess $stop 'Device.Connection' 'force-stopping Sandbox'
    $startupTimer = [Diagnostics.Stopwatch]::StartNew()
    $launch = Invoke-DeviceAdb $Serial @('shell','am','start','-W','-n',$component)
    Assert-AdbSuccess $launch 'Device.Launch' "launch attempt $Attempt"
    if ($launch.Output -match '(?im)^Status:\s*(?!ok)\S+') {
        Stop-DeviceValidation 'Device.Launch' `
            "attempt $Attempt did not start successfully: output=$($launch.Output)"
    }

    $processResult = $null
    $logs = $null
    do {
        $processResult = Invoke-DeviceAdb $Serial @('shell','pidof',$applicationId)
        Assert-ProcessQueryConnection $processResult
        $logs = Invoke-DeviceAdb $Serial @('logcat','-d','-v','threadtime')
        Assert-AdbSuccess $logs 'Device.Connection' 'collecting launch logcat'
        Assert-NoFatalLaunchLog $Serial $logs.Output
        $processReady = $processResult.Output.Trim() -match '^\d+(?:\s+\d+)*$'
        $presentationReady = Test-FirstPresentation $logs.Output
        if ($processReady -and $presentationReady) { break }
        if ($startupTimer.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
            Start-Sleep -Milliseconds 200
        }
    } while ($startupTimer.Elapsed.TotalSeconds -lt $TimeoutSeconds)
    $startupTimer.Stop()

    if (-not $processReady) {
        $saved = Save-DeviceFailureLog $Serial $logs.Output 'device-smoke-no-process'
        Stop-DeviceValidation 'Device.Launch' `
            "Sandbox process is not running after attempt ${Attempt}: $($processResult.Output); preserved log: $saved"
    }
    if (-not $presentationReady) {
        $saved = Save-DeviceFailureLog $Serial $logs.Output 'device-smoke-no-presentation'
        Stop-DeviceValidation 'Device.Launch' `
            "attempt $Attempt did not present within $TimeoutSeconds seconds; preserved log: $saved"
    }
    Assert-HealthyLaunchLog $Serial $logs.Output $RequireVulkanFallbackEvidence
    return [pscustomobject]@{
        Attempt = $Attempt
        Pid = $processResult.Output.Trim()
        StartupMilliseconds = [int]$startupTimer.ElapsedMilliseconds
        AutomatedLaunchEvidence = $true
        ManualTriangleConfirmationRequired = $true
    }
}

function Invoke-AndroidDeviceSmoke([string]$RequestedSerial, [string]$RequestedApk,
                                   [int]$Attempts, [int]$TimeoutSeconds) {
    if (-not $RequestedApk) {
        $RequestedApk = Join-Path $repoRoot 'Binaries\Android\arm64-v8a\Debug\JetEngineSandbox.apk'
    }
    $resolvedApk = [IO.Path]::GetFullPath($RequestedApk)
    if (-not (Test-Path -LiteralPath $resolvedApk -PathType Leaf)) {
        Stop-DeviceValidation 'Device.Install' "APK does not exist: $resolvedApk"
    }
    if ($null -eq $script:AdbFixtureResponses) {
        $script:ResolvedAdb = Resolve-AdbExecutable $AdbPath
    }
    $list = Invoke-AdbCommand @('devices','-l')
    Assert-AdbSuccess $list 'Device.Connection' 'enumerating devices'
    $selected = Select-AndroidDevice @(ConvertFrom-AdbDeviceList $list.Output) $RequestedSerial
    $capability = Get-DeviceCapabilities $selected.Serial
    $results = @()
    for ($attempt = 1; $attempt -le $Attempts; ++$attempt) {
        $results += Invoke-CleanLaunchAttempt $selected.Serial $resolvedApk $attempt `
            $TimeoutSeconds ($capability.Vulkan.State -eq 'Unknown')
    }
    return [pscustomobject]@{
        Serial = $selected.Serial
        Model = $capability.Model
        Api = $capability.Api
        Abis = $capability.Abis -join ','
        VulkanState = $capability.Vulkan.State
        VulkanVersion = if ($capability.Vulkan.State -eq 'Known') {
            "$($capability.Vulkan.Major).$($capability.Vulkan.Minor).$($capability.Vulkan.Patch)"
        } else { 'Unknown' }
        Attempts = $results
        ManualTriangleConfirmationRequired = $true
    }
}

function New-FixtureResponse([string]$Output = '', [int]$ExitCode = 0,
                             [int]$ElapsedMs = 1) {
    return [pscustomobject]@{ Output=$Output; ExitCode=$ExitCode; ElapsedMs=$ElapsedMs }
}

function Add-FixtureResponses([hashtable]$Table, [string]$Key, [object[]]$Responses) {
    $queue = [Collections.Queue]::new()
    foreach ($response in $Responses) { $queue.Enqueue($response) }
    $Table[$Key] = $queue
}

function Assert-ExpectedFailure([scriptblock]$Action, [string]$Stage) {
    $failed = $false
    try { & $Action | Out-Null }
    catch { $failed = $_.Exception.Message -match ('^\[' + [regex]::Escape($Stage) + '\]') }
    if (-not $failed) { throw "Expected failure stage was not observed: $Stage" }
}

function Invoke-SelfTests {
    $listed = @(ConvertFrom-AdbDeviceList "List of devices attached`nSERIAL1 device model:Phone")
    if ((Select-AndroidDevice $listed '').Serial -ne 'SERIAL1') { throw 'single-device selection failed.' }
    Assert-ExpectedFailure { Select-AndroidDevice @(
        [pscustomobject]@{Serial='A';State='device'},
        [pscustomobject]@{Serial='B';State='device'}) '' } 'Device.Selection'
    Assert-ExpectedFailure { Select-AndroidDevice @(
        [pscustomobject]@{Serial='A';State='offline'}) 'A' } 'Device.Connection'
    Assert-ExpectedFailure { Select-AndroidDevice @(
        [pscustomobject]@{Serial='A';State='unauthorized'}) 'A' } 'Device.Connection'
    Assert-ExpectedFailure { Select-AndroidDevice $listed 'MISSING' } 'Device.Connection'

    $vulkan11 = ConvertFrom-PackedVulkanVersion 'feature:android.hardware.vulkan.version=4198400'
    if ($vulkan11.State -ne 'Known' -or $vulkan11.Major -ne 1 -or $vulkan11.Minor -ne 1) {
        throw 'Vulkan 1.1 packed decoding failed.'
    }
    if ((ConvertFrom-PackedVulkanVersion 'feature:android.hardware.vulkan.level=1').State -ne 'Unknown') {
        throw 'Unknown Vulkan fallback failed.'
    }
    Assert-ExpectedFailure { Assert-DeviceCapabilityText '30' 'arm64-v8a' `
        'feature:android.hardware.vulkan.version=4198400' 'old' } 'Device.Capability'
    Assert-ExpectedFailure { Assert-DeviceCapabilityText '31' 'x86_64' `
        'feature:android.hardware.vulkan.version=4198400' 'x86' } 'Device.Capability'
    Assert-ExpectedFailure { Assert-DeviceCapabilityText '31' 'arm64-v8a' `
        'feature:android.hardware.vulkan.version=4194304' 'vulkan10' } 'Device.Capability'
    if ((Get-DeviceFailureStage 'INSTALL_FAILED_INSUFFICIENT_STORAGE' 'Device.Install') -ne 'Device.Storage') {
        throw 'out-of-storage classification failed.'
    }
    if ((Get-DeviceFailureStage 'error: device offline' 'Device.Install') -ne 'Device.Connection') {
        throw 'disconnect classification failed.'
    }
    if ((Get-DeviceFailureStage 'INSTALL_FAILED_INVALID_APK' 'Device.Install') -ne 'Device.Install') {
        throw 'install failure classification failed.'
    }
    Assert-ProcessQueryConnection (New-FixtureResponse '' 1)
    Assert-ExpectedFailure {
        Assert-ProcessQueryConnection (New-FixtureResponse 'error: device offline' 1)
    } 'Device.Connection'

    $temp = Join-Path ([IO.Path]::GetTempPath()) ('JetEngine device smoke ' + [Guid]::NewGuid())
    New-Item -ItemType Directory -Force -Path $temp | Out-Null
    $fixtureApk = Join-Path $temp 'JetEngine Sandbox.apk'
    [IO.File]::WriteAllBytes($fixtureApk, [byte[]](1,2,3))
    try {
        $table = @{}
        Add-FixtureResponses $table 'devices -l' @(
            (New-FixtureResponse "List of devices attached`nSERIAL1 device model:Fixture"))
        Add-FixtureResponses $table '-s SERIAL1 shell getprop ro.build.version.sdk' @(
            (New-FixtureResponse '31'))
        Add-FixtureResponses $table '-s SERIAL1 shell getprop ro.product.cpu.abilist' @(
            (New-FixtureResponse 'arm64-v8a,armeabi-v7a'))
        Add-FixtureResponses $table '-s SERIAL1 shell getprop ro.product.model' @(
            (New-FixtureResponse 'Fixture Phone'))
        Add-FixtureResponses $table '-s SERIAL1 shell pm list features' @(
            (New-FixtureResponse 'feature:android.hardware.vulkan.version=4198400'))
        $healthyLog = 'I/JetEngine JetEngineLifecycle {"schema":1,"stage":"session.init","reason":"","outcome":"success","sessionGeneration":1,"surfaceGeneration":0,"worldId":9}' + "`n" +
            'I/JetEngine JetEngineLifecycle {"schema":1,"stage":"presentation.first","reason":"InitialLoad","outcome":"success","sessionGeneration":1,"surfaceGeneration":1,"worldId":9}'
        $startingLog = 'I/JetEngine JetEngineLifecycle {"schema":1,"stage":"session.init","reason":"","outcome":"success","sessionGeneration":1,"surfaceGeneration":0,"worldId":9}'
        Add-FixtureResponses $table '-s SERIAL1 uninstall com.jetengine.sandbox.debug' @(
            (New-FixtureResponse 'Success'), (New-FixtureResponse 'Success'), (New-FixtureResponse 'Success'))
        Add-FixtureResponses $table ("-s SERIAL1 install " + $fixtureApk) @(
            (New-FixtureResponse 'Success'), (New-FixtureResponse 'Success'), (New-FixtureResponse 'Success'))
        Add-FixtureResponses $table '-s SERIAL1 logcat -c' @(
            (New-FixtureResponse), (New-FixtureResponse), (New-FixtureResponse))
        Add-FixtureResponses $table '-s SERIAL1 shell am force-stop com.jetengine.sandbox.debug' @(
            (New-FixtureResponse), (New-FixtureResponse), (New-FixtureResponse))
        Add-FixtureResponses $table '-s SERIAL1 shell am start -W -n com.jetengine.sandbox.debug/com.forge.unittest.ForgeBaseActivity' @(
            (New-FixtureResponse 'Status: ok' 0 100),
            (New-FixtureResponse 'Status: ok' 0 110),
            (New-FixtureResponse 'Status: ok' 0 120))
        Add-FixtureResponses $table '-s SERIAL1 shell pidof com.jetengine.sandbox.debug' @(
            (New-FixtureResponse ''), (New-FixtureResponse '101'),
            (New-FixtureResponse '102'), (New-FixtureResponse '103'))
        Add-FixtureResponses $table '-s SERIAL1 logcat -d -v threadtime' @(
            (New-FixtureResponse $startingLog),
            (New-FixtureResponse $healthyLog),
            (New-FixtureResponse $healthyLog),
            (New-FixtureResponse $healthyLog))
        $script:AdbFixtureResponses = $table
        $result = Invoke-AndroidDeviceSmoke 'SERIAL1' $fixtureApk 3 8
        if ($result.Attempts.Count -ne 3 -or -not $result.ManualTriangleConfirmationRequired) {
            throw 'three-attempt smoke fixture failed.'
        }

        $storageTable = @{}
        Add-FixtureResponses $storageTable '-s SERIAL1 install fixture.apk' @(
            (New-FixtureResponse 'Failure [INSTALL_FAILED_INSUFFICIENT_STORAGE]' 1))
        $script:AdbFixtureResponses = $storageTable
        Assert-ExpectedFailure {
            Assert-AdbSuccess (Invoke-DeviceAdb 'SERIAL1' @('install','fixture.apk')) `
                'Device.Install' 'fixture install'
        } 'Device.Storage'
    } finally {
        $script:AdbFixtureResponses = $null
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
    }
    Write-Host 'Android device smoke positive/negative self-tests passed.' -ForegroundColor Green
}

if ($RunSelfTests) {
    Invoke-SelfTests
    return
}

$result = Invoke-AndroidDeviceSmoke $DeviceSerial $ApkPath $AttemptCount $StartupTimeoutSeconds
$result | Format-List Serial,Model,Api,Abis,VulkanState,VulkanVersion,ManualTriangleConfirmationRequired
$result.Attempts | Format-Table Attempt,Pid,StartupMilliseconds,AutomatedLaunchEvidence
Write-Host 'Android device smoke automation passed; manual triangle confirmation remains required.' -ForegroundColor Green
