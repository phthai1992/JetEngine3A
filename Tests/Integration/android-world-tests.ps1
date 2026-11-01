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
    [string]$AdbPath,
    # The suite must not silently shrink: a target that stops compiling half
    # its cases would otherwise still report "all passed".
    [ValidateRange(1, 1000)]
    [int]$MinimumTestCount = 30,
    [ValidateRange(1, 1000)]
    [int]$MinimumRenderCoreTestCount = 8
)

# Runs the World entity, transform, and hierarchy suite on a device. This is
# the measurement behind SC-002: ToWorldMatrix and the hierarchy composition
# are new math over SIMD types whose layout and operation order differ between
# SSE and NEON, so the same six sources the Windows WorldTests target compiles
# are compiled for arm64 and executed here rather than assumed equivalent.
# Modelled on Tests/Integration/android-core-math.ps1.
#
# The RenderCore suite runs alongside it for the same reason (feature 006):
# MakeViewFromWorld and MakePerspective are new math over the same SIMD types,
# and the snapshot builder's capacity behaviour must hold on both instruction
# sets. Same sources as the Windows RenderCoreTests target.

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
    throw '[WorldDevice.Prerequisite] Android SDK is required through -AndroidSdkRoot, ANDROID_SDK_ROOT, or ANDROID_HOME.'
}
$AndroidSdkRoot = [IO.Path]::GetFullPath($AndroidSdkRoot)
if (-not $AdbPath) { $AdbPath = Join-Path $AndroidSdkRoot 'platform-tools\adb.exe' }
if (-not $NdkRoot) { $NdkRoot = Join-Path $AndroidSdkRoot "ndk\$($manifest.Target.NdkRevision)" }
$AdbPath = [IO.Path]::GetFullPath($AdbPath)
$NdkRoot = [IO.Path]::GetFullPath($NdkRoot)

$binary = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot `
    ([string]$manifest.Outputs.WorldTests[$Configuration])))
$renderCoreBinary = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot `
    ([string]$manifest.Outputs.RenderCoreTests[$Configuration])))
$runtime = Join-Path $NdkRoot 'sources\cxx-stl\llvm-libc++\libs\arm64-v8a\libc++_shared.so'
foreach ($required in @($AdbPath, $binary, $renderCoreBinary, $runtime)) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "[WorldDevice.Prerequisite] required file is missing: $required"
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

$devices = Invoke-Adb @('devices') 'WorldDevice.Selection'
$authorized = @($devices.Output -split "`r?`n" | ForEach-Object {
    if ($_ -match '^(?<serial>\S+)\s+device\s*$') { $Matches.serial }
})
if ($DeviceSerial -notin $authorized) {
    throw "[WorldDevice.Selection] requested serial '$DeviceSerial' is not in adb's authorized device list: $($authorized -join ', ')."
}

$apiResult = Invoke-Adb @('-s',$DeviceSerial,'shell','getprop','ro.build.version.sdk') 'WorldDevice.API'
$api = 0
if (-not [int]::TryParse($apiResult.Output.Trim(), [ref]$api) -or $api -lt 31) {
    throw "[WorldDevice.API] serial '$DeviceSerial' must be API 31 or newer; observed='$($apiResult.Output)'."
}
$abiResult = Invoke-Adb @('-s',$DeviceSerial,'shell','getprop','ro.product.cpu.abilist') 'WorldDevice.ABI'
if ($abiResult.Output -notmatch '(^|,)arm64-v8a(,|$)') {
    throw "[WorldDevice.ABI] serial '$DeviceSerial' must support arm64-v8a; observed='$($abiResult.Output)'."
}
# SC-002 is a claim about NEON, so a device whose *primary* ABI is not arm64
# executes this binary through a translation layer. The run still exercises the
# arm64/NEON code the NDK emitted, but it is not the target silicon -- say so
# rather than letting the result read as a native-hardware measurement.
$primaryAbiResult = Invoke-Adb @('-s',$DeviceSerial,'shell','getprop','ro.product.cpu.abi') 'WorldDevice.ABI'
$primaryAbi = $primaryAbiResult.Output.Trim()
$isNativeArm64 = ($primaryAbi -eq 'arm64-v8a')
if (-not $isNativeArm64) {
    Write-Warning ("Device '$DeviceSerial' reports primary ABI '$primaryAbi'; arm64-v8a is provided by a " +
                   'translation layer. The arm64/NEON binary is genuinely executed, but this is not ' +
                   'native ARM silicon and does not by itself close SC-002.')
}

$safeSerial = $DeviceSerial -replace '[^A-Za-z0-9._-]', '_'
$remoteDirectory = "/data/local/tmp/jetengine-world-$safeSerial-$([guid]::NewGuid().ToString('N'))"
if ($remoteDirectory -notmatch '^/data/local/tmp/jetengine-world-[A-Za-z0-9._-]+-[a-f0-9]{32}$') {
    throw "[WorldDevice.Staging] refused unexpected remote directory: $remoteDirectory"
}
$remoteBinary = "$remoteDirectory/JetEngineWorldTests"
$remoteRenderCoreBinary = "$remoteDirectory/RenderCoreTests"
$remoteRuntime = "$remoteDirectory/libc++_shared.so"
$created = $false

try {
    Invoke-Adb @('-s',$DeviceSerial,'shell','mkdir','-p',$remoteDirectory) 'WorldDevice.Staging' | Out-Null
    $created = $true
    Invoke-Adb @('-s',$DeviceSerial,'push',$binary,$remoteBinary) 'WorldDevice.PushBinary' | Out-Null
    Invoke-Adb @('-s',$DeviceSerial,'push',$renderCoreBinary,$remoteRenderCoreBinary) 'WorldDevice.PushRenderCore' | Out-Null
    Invoke-Adb @('-s',$DeviceSerial,'push',$runtime,$remoteRuntime) 'WorldDevice.PushRuntime' | Out-Null
    Invoke-Adb @('-s',$DeviceSerial,'shell','chmod','755',$remoteBinary) 'WorldDevice.Chmod' | Out-Null
    Invoke-Adb @('-s',$DeviceSerial,'shell','chmod','755',$remoteRenderCoreBinary) 'WorldDevice.Chmod' | Out-Null

    # The framework's own exit code can be lost through some shells, so the
    # process status is echoed and parsed explicitly as well.
    $command = "cd $remoteDirectory && LD_LIBRARY_PATH=$remoteDirectory ./JetEngineWorldTests; echo JETENGINE_EXIT=`$?"
    $execution = Invoke-Adb @('-s',$DeviceSerial,'shell',$command) 'WorldDevice.Execute' -AllowFailure
    Write-Host $execution.Output

    $reportedExit = -1
    if ($execution.Output -match '(?m)^JETENGINE_EXIT=(?<code>\d+)\s*$') {
        $reportedExit = [int]$Matches.code
    } else {
        throw '[WorldDevice.Execute] the test process did not report an exit status.'
    }

    # Named cases that carry the cross-platform claim: the pinned TRS
    # convention and the hierarchy composition built on top of it. If NEON and
    # SSE disagreed about layout or operation order, these are what would move.
    $expectedCases = @(
        'ToWorldMatrix convention - Identity',
        'ToWorldMatrix convention - Translation',
        'ToWorldMatrix convention - Quaternion Rotation',
        'ToWorldMatrix convention - TRS composition order',
        'A new entity''s local and world placements are both the identity',
        'A non-identity local placement round-trips within tolerance',
        'A root entity''s world placement is its local placement alone',
        'A three-level chain composes each level''s world placement from its parent''s',
        "A parent's placement change recomputes descendants and spares independent entities",
        'Reparenting dirties the moved subtree',
        'Releasing a parent detaches its surviving children to roots keeping their placement'
    )
    foreach ($case in $expectedCases) {
        if ($execution.Output -notmatch ('(?m)^\[PASS\]\s+' + [regex]::Escape($case) + '\s*$')) {
            throw "[WorldDevice.Results] missing passing named case '$case'. Process exit code=$reportedExit."
        }
    }

    if ($execution.Output -notmatch '(?m)^(?<passed>\d+)/(?<total>\d+) tests passed\s*$') {
        throw '[WorldDevice.Results] the run produced no test summary line.'
    }
    $passed = [int]$Matches.passed
    $total = [int]$Matches.total
    if ($passed -ne $total) {
        throw "[WorldDevice.Results] $($total - $passed) of $total device tests failed."
    }
    if ($total -lt $MinimumTestCount) {
        throw ("[WorldDevice.Results] only $total tests ran; at least $MinimumTestCount are expected. " +
               'The device suite must compile the same sources as the Windows WorldTests target.')
    }
    if ($reportedExit -ne 0) {
        throw "[WorldDevice.Execute] test process failed with exit code $reportedExit."
    }

    # --- RenderCore suite (feature 006): same device, same session ---------
    $renderCoreCommand = "cd $remoteDirectory && LD_LIBRARY_PATH=$remoteDirectory ./RenderCoreTests; echo JETENGINE_EXIT=`$?"
    $renderCoreExecution = Invoke-Adb @('-s',$DeviceSerial,'shell',$renderCoreCommand) 'RenderCoreDevice.Execute' -AllowFailure
    Write-Host $renderCoreExecution.Output

    $renderCoreExit = -1
    if ($renderCoreExecution.Output -match '(?m)^JETENGINE_EXIT=(?<code>\d+)\s*$') {
        $renderCoreExit = [int]$Matches.code
    } else {
        throw '[RenderCoreDevice.Execute] the test process did not report an exit status.'
    }

    # The cases that carry the view-maths convention across instruction sets.
    $expectedRenderCoreCases = @(
        'MakeViewFromWorld round-trips translation, rotation, and non-uniform scale',
        'MakePerspective matches the hand-computed left-handed matrix',
        'A zero-sized view extent returns identity in every form a minimized window produces',
        'Item storage capacity is unchanged from the second Begin onward across 1,000 cycles'
    )
    foreach ($case in $expectedRenderCoreCases) {
        if ($renderCoreExecution.Output -notmatch ('(?m)^\[PASS\]\s+' + [regex]::Escape($case) + '\s*$')) {
            throw "[RenderCoreDevice.Results] missing passing named case '$case'. Process exit code=$renderCoreExit."
        }
    }

    if ($renderCoreExecution.Output -notmatch '(?m)^(?<passed>\d+)/(?<total>\d+) tests passed\s*$') {
        throw '[RenderCoreDevice.Results] the run produced no test summary line.'
    }
    $renderCorePassed = [int]$Matches.passed
    $renderCoreTotal = [int]$Matches.total
    if ($renderCorePassed -ne $renderCoreTotal) {
        throw "[RenderCoreDevice.Results] $($renderCoreTotal - $renderCorePassed) of $renderCoreTotal device tests failed."
    }
    if ($renderCoreTotal -lt $MinimumRenderCoreTestCount) {
        throw ("[RenderCoreDevice.Results] only $renderCoreTotal tests ran; at least $MinimumRenderCoreTestCount are expected. " +
               'The device suite must compile the same sources as the Windows RenderCoreTests target.')
    }
    if ($renderCoreExit -ne 0) {
        throw "[RenderCoreDevice.Execute] test process failed with exit code $renderCoreExit."
    }

    [pscustomobject]@{
        Status = 'Passed'
        DeviceSerial = $DeviceSerial
        Configuration = $Configuration
        Api = $api
        Abi = 'arm64-v8a'
        PrimaryAbi = $primaryAbi
        NativeArm64Silicon = $isNativeArm64
        NamedCases = $expectedCases.Count
        TestsPassed = $passed
        TestsTotal = $total
        ProcessExitCode = $reportedExit
        RenderCoreNamedCases = $expectedRenderCoreCases.Count
        RenderCoreTestsPassed = $renderCorePassed
        RenderCoreTestsTotal = $renderCoreTotal
        RenderCoreProcessExitCode = $renderCoreExit
    } | Format-List
    if ($isNativeArm64) {
        Write-Host 'Android World and RenderCore validation passed on arm64-v8a.' -ForegroundColor Green
    } else {
        Write-Host ("Android World and RenderCore validation passed under ABI translation on '$primaryAbi'; " +
                    'a native arm64 device run is still required to close SC-002 and the 006 parity check.') -ForegroundColor Yellow
    }
} finally {
    if ($created) {
        $cleanup = Invoke-Adb @('-s',$DeviceSerial,'shell','rm','-rf','--',$remoteDirectory) `
            'WorldDevice.Cleanup' -AllowFailure
        if ($cleanup.ExitCode -ne 0) {
            throw "[WorldDevice.Cleanup] failed to remove $remoteDirectory with exit code $($cleanup.ExitCode): $($cleanup.Output)"
        }
    }
}
