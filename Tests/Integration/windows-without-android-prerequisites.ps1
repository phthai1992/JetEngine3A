[CmdletBinding()]
param(
    [ValidateRange(30, 600)][int]$TimeoutSeconds = 180,
    [switch]$RunSelfTests
)

$ErrorActionPreference = 'Stop'
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$intermediateRoot = [IO.Path]::GetFullPath((Join-Path $repoRoot 'Intermediate'))
$isolationRoot = [IO.Path]::GetFullPath((Join-Path $intermediateRoot 'WindowsIsolation'))
if (-not $isolationRoot.StartsWith($intermediateRoot + [IO.Path]::DirectorySeparatorChar,
        [StringComparison]::OrdinalIgnoreCase)) {
    throw "[WindowsIsolation.Setup] invalid generated root: $isolationRoot"
}
if (Test-Path -LiteralPath $isolationRoot) {
    Remove-Item -LiteralPath $isolationRoot -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $isolationRoot | Out-Null

$sentinelLog = Join-Path $isolationRoot 'android-tool-invocations.log'
$sentinelNames = @(
    'java', 'javac',
    'gradle', 'gradlew',
    'cmake', 'ctest', 'ninja',
    'adb', 'aapt', 'sdkmanager',
    'ndk-build', 'clang', 'clang++'
)
$wrapperText = @'
@echo off
echo %~n0 %*>>"%JETENGINE_ANDROID_SENTINEL_LOG%"
echo JetEngine Windows isolation blocked Android tool: %~n0 1>&2
exit /b 197
'@
foreach ($name in $sentinelNames) {
    [IO.File]::WriteAllText((Join-Path $isolationRoot "$name.cmd"), $wrapperText,
                            [Text.ASCIIEncoding]::new())
}

$savedPath = $env:PATH
$savedSentinelLog = $env:JETENGINE_ANDROID_SENTINEL_LOG
$removedNames = @(
    'JAVA_HOME', 'JDK_HOME',
    'ANDROID_HOME', 'ANDROID_SDK_HOME', 'ANDROID_SDK_ROOT', 'ANDROID_USER_HOME',
    'ANDROID_AVD_HOME', 'ANDROID_EMULATOR_HOME',
    'ANDROID_NDK_HOME', 'ANDROID_NDK_ROOT', 'ANDROID_NDK', 'NDK_HOME', 'NDK_ROOT',
    'VS_NdkRoot',
    'ANDROID_CMAKE_ROOT', 'CMAKE_HOME', 'CMAKE_ROOT', 'CMAKE_PREFIX_PATH',
    'CMAKE_GENERATOR', 'CMAKE_MAKE_PROGRAM',
    'NINJA_HOME', 'NINJA_PATH',
    'GRADLE_HOME', 'GRADLE_USER_HOME'
)
$savedEnvironment = @{}
foreach ($name in $removedNames) {
    $savedEnvironment[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
}

try {
    foreach ($name in $removedNames) {
        [Environment]::SetEnvironmentVariable($name, $null, 'Process')
    }
    $env:JETENGINE_ANDROID_SENTINEL_LOG = $sentinelLog
    $pathParts = @($savedPath -split [regex]::Escape([string][IO.Path]::PathSeparator) |
        Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Container) })
    $sentinelExecutables = @($sentinelNames | ForEach-Object { "$_.exe" })
    $sanitizedParts = @($pathParts | Where-Object {
        $pathPart = $_
        -not ($sentinelExecutables | Where-Object {
                    Test-Path -LiteralPath (Join-Path $pathPart $_) -PathType Leaf
                } | Select-Object -First 1)
    })
    $env:PATH = (@($isolationRoot) + $sanitizedParts) -join [IO.Path]::PathSeparator

    $savedErrorPreference = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        & cmd.exe /d /c (Join-Path $isolationRoot 'java.cmd') '--sentinel-self-test' 2>$null
        $sentinelExit = $LASTEXITCODE
    } finally { $ErrorActionPreference = $savedErrorPreference }
    if ($sentinelExit -ne 197 -or -not (Test-Path -LiteralPath $sentinelLog -PathType Leaf)) {
        throw '[WindowsIsolation.Setup] fail-fast Android tool sentinel did not execute as expected.'
    }
    $sentinelSelfTest = Get-Content -Raw -LiteralPath $sentinelLog
    if ($sentinelSelfTest -notmatch 'java --sentinel-self-test') {
        throw '[WindowsIsolation.Setup] sentinel invocation evidence is incomplete.'
    }
    Remove-Item -LiteralPath $sentinelLog -Force

    if ($RunSelfTests) {
        Write-Host 'Windows Android-tool isolation sentinel self-tests passed.' -ForegroundColor Green
        return
    }

    & powershell.exe -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $PSScriptRoot 'run-entry-lifecycle-validation.ps1') `
        -TimeoutSeconds $TimeoutSeconds
    $matrixExit = $LASTEXITCODE

    if (Test-Path -LiteralPath $sentinelLog -PathType Leaf) {
        $invocations = Get-Content -Raw -LiteralPath $sentinelLog
        throw "[WindowsIsolation.AndroidToolInvoked] Windows workflow invoked an Android/JDK/NDK/CMake/Ninja/Gradle tool:`n$invocations"
    }
    if ($matrixExit -ne 0) {
        throw "[WindowsIsolation.Matrix] Windows lifecycle matrix failed with exit code $matrixExit."
    }
} finally {
    $env:PATH = $savedPath
    if ($null -eq $savedSentinelLog) {
        Remove-Item Env:JETENGINE_ANDROID_SENTINEL_LOG -ErrorAction SilentlyContinue
    } else { $env:JETENGINE_ANDROID_SENTINEL_LOG = $savedSentinelLog }
    foreach ($name in $removedNames) {
        [Environment]::SetEnvironmentVariable($name, $savedEnvironment[$name], 'Process')
    }
}

Write-Host 'Complete Windows validation passed without Android/JDK/NDK/CMake/Ninja/Gradle prerequisites.' -ForegroundColor Green
