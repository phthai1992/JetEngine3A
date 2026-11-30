[CmdletBinding()]
param(
    [string]$DeviceSerial,
    [string]$ApkPath,
    [string]$AdbPath,
    [ValidateRange(1, 3)][int]$AttemptCount = 3,
    [ValidateRange(1, 60)][int]$StartupTimeoutSeconds = 8
)

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$applicationId = 'com.jetengine.sandbox.debug'
$activity = 'android.app.NativeActivity'
$component = "$applicationId/$activity"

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
    $script:ResolvedAdb = Resolve-AdbExecutable $AdbPath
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

$result = Invoke-AndroidDeviceSmoke $DeviceSerial $ApkPath $AttemptCount $StartupTimeoutSeconds
$result | Format-List Serial,Model,Api,Abis,VulkanState,VulkanVersion,ManualTriangleConfirmationRequired
$result.Attempts | Format-Table Attempt,Pid,StartupMilliseconds,AutomatedLaunchEvidence
Write-Host 'Android device smoke automation passed; manual triangle confirmation remains required.' -ForegroundColor Green
