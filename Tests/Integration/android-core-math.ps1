[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateNotNullOrEmpty()]
    [string]$DeviceSerial,
    [Parameter(Mandatory = $true)]
    [ValidateSet('Debug','Release')]
    [string]$Configuration,
    [string]$RepositoryRoot,
    [string]$AndroidSdkRoot,
    [string]$NdkRoot,
    [string]$AdbPath
)

$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
} else {
    $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot)
}
$manifest = & (Join-Path $RepositoryRoot 'Scripts/Build/ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform Android

if (-not $AndroidSdkRoot) {
    $AndroidSdkRoot = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { $env:ANDROID_HOME }
}
if (-not $AndroidSdkRoot) {
    throw '[MathDevice.Prerequisite] Android SDK is required through -AndroidSdkRoot, ANDROID_SDK_ROOT, or ANDROID_HOME.'
}
$AndroidSdkRoot = [IO.Path]::GetFullPath($AndroidSdkRoot)
if (-not $AdbPath) { $AdbPath = Join-Path $AndroidSdkRoot 'platform-tools\adb.exe' }
if (-not $NdkRoot) { $NdkRoot = Join-Path $AndroidSdkRoot "ndk\$($manifest.Target.NdkRevision)" }
$AdbPath = [IO.Path]::GetFullPath($AdbPath)
$NdkRoot = [IO.Path]::GetFullPath($NdkRoot)

$binary = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot `
    ([string]$manifest.Outputs.CoreMathTests[$Configuration])))
$runtime = Join-Path $NdkRoot 'sources\cxx-stl\llvm-libc++\libs\arm64-v8a\libc++_shared.so'
foreach ($required in @($AdbPath, $binary, $runtime)) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "[MathDevice.Prerequisite] required file is missing: $required"
    }
}

function Invoke-Adb([string[]]$Arguments, [string]$Stage, [switch]$AllowFailure) {
    # adb writes ordinary progress ("1 file pushed") to stderr. Under
    # $ErrorActionPreference = 'Stop', Windows PowerShell wraps each stderr
    # line from a native command in an ErrorRecord and terminates the script,
    # so the preference is relaxed for the duration of the call and the real
    # outcome is taken from the exit code instead.
    $savedPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $output = (& $AdbPath @Arguments 2>&1 | Out-String).Trim()
        $exitCode = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $savedPreference
    }
    if (-not $AllowFailure -and $exitCode -ne 0) {
        throw "[$Stage] adb failed with exit code ${exitCode}: $output"
    }
    return [pscustomobject]@{ Output = $output; ExitCode = $exitCode }
}

$devices = Invoke-Adb @('devices') 'MathDevice.Selection'
$authorized = @($devices.Output -split "`r?`n" | ForEach-Object {
    if ($_ -match '^(?<serial>\S+)\s+device\s*$') { $Matches.serial }
})
if ($DeviceSerial -notin $authorized) {
    throw "[MathDevice.Selection] requested serial '$DeviceSerial' is not in adb's authorized device list: $($authorized -join ', ')."
}

$apiResult = Invoke-Adb @('-s',$DeviceSerial,'shell','getprop','ro.build.version.sdk') 'MathDevice.API'
$api = 0
if (-not [int]::TryParse($apiResult.Output.Trim(), [ref]$api) -or $api -lt 31) {
    throw "[MathDevice.API] serial '$DeviceSerial' must be API 31 or newer; observed='$($apiResult.Output)'."
}
$abiResult = Invoke-Adb @('-s',$DeviceSerial,'shell','getprop','ro.product.cpu.abilist') 'MathDevice.ABI'
if ($abiResult.Output -notmatch '(^|,)arm64-v8a(,|$)') {
    throw "[MathDevice.ABI] serial '$DeviceSerial' must support arm64-v8a; observed='$($abiResult.Output)'."
}

$safeSerial = $DeviceSerial -replace '[^A-Za-z0-9._-]', '_'
$remoteDirectory = "/data/local/tmp/jetengine-core-math-$safeSerial-$([guid]::NewGuid().ToString('N'))"
if ($remoteDirectory -notmatch '^/data/local/tmp/jetengine-core-math-[A-Za-z0-9._-]+-[a-f0-9]{32}$') {
    throw "[MathDevice.Staging] refused unexpected remote directory: $remoteDirectory"
}
$remoteBinary = "$remoteDirectory/JetEngineCoreMathTests"
$remoteRuntime = "$remoteDirectory/libc++_shared.so"
$created = $false

try {
    Invoke-Adb @('-s',$DeviceSerial,'shell','mkdir','-p',$remoteDirectory) 'MathDevice.Staging' | Out-Null
    $created = $true
    Invoke-Adb @('-s',$DeviceSerial,'push',$binary,$remoteBinary) 'MathDevice.PushBinary' | Out-Null
    Invoke-Adb @('-s',$DeviceSerial,'push',$runtime,$remoteRuntime) 'MathDevice.PushRuntime' | Out-Null
    Invoke-Adb @('-s',$DeviceSerial,'shell','chmod','755',$remoteBinary) 'MathDevice.Chmod' | Out-Null

    $command = "cd $remoteDirectory && LD_LIBRARY_PATH=$remoteDirectory ./JetEngineCoreMathTests"
    $execution = Invoke-Adb @('-s',$DeviceSerial,'shell',$command) 'MathDevice.Execute' -AllowFailure
    Write-Host $execution.Output

    $expectedCases = @(
        'Forge Math Convention - Identity',
        'Forge Math Convention - Translation',
        'Forge Math Convention - Quaternion Rotation',
        'Forge Math Convention - TRS',
        'Forge Math Convention - Inverse',
        'Forge Math Convention - Parent Child'
    )
    foreach ($case in $expectedCases) {
        if ($execution.Output -notmatch ('(?m)^\[PASS\]\s+' + [regex]::Escape($case) + '\s*$')) {
            throw "[MathDevice.Results] missing passing named case '$case'. Process exit code=$($execution.ExitCode)."
        }
    }
    if ($execution.ExitCode -ne 0) {
        throw "[MathDevice.Execute] test process failed with exit code $($execution.ExitCode)."
    }

    [pscustomobject]@{
        Status = 'Passed'
        DeviceSerial = $DeviceSerial
        Configuration = $Configuration
        Api = $api
        Abi = 'arm64-v8a'
        NamedConventionCases = $expectedCases.Count
        ProcessExitCode = $execution.ExitCode
    } | Format-List
    Write-Host 'Android Core math convention validation passed.' -ForegroundColor Green
} finally {
    if ($created) {
        $cleanup = Invoke-Adb @('-s',$DeviceSerial,'shell','rm','-rf','--',$remoteDirectory) `
            'MathDevice.Cleanup' -AllowFailure
        if ($cleanup.ExitCode -ne 0) {
            throw "[MathDevice.Cleanup] failed to remove $remoteDirectory with exit code $($cleanup.ExitCode): $($cleanup.Output)"
        }
    }
}
