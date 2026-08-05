[CmdletBinding()]
param(
    [string]$RepositoryRoot,
    [ValidateSet('Debug','Release')]
    [string]$Configuration = 'Debug',
    [string]$FoundationRoot,
    [string]$JavaHome,
    [string]$AndroidSdkRoot,
    [string]$NdkRoot,
    [string]$CMakeRoot,
    [string]$AdbPath,
    [switch]$SkipPrerequisites
)

$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
} else { $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot) }
$manifest = Import-PowerShellDataFile -LiteralPath `
    (Join-Path $RepositoryRoot 'Scripts\Build\Android\JetEngineAndroidBuild.psd1')
if ($Configuration -notin @($manifest.Target.Configurations) -or
    -not $manifest.Configurations.ContainsKey($Configuration)) {
    throw "[Build.Configuration] unsupported Android configuration '$Configuration'; expected Debug or Release."
}

if (-not $SkipPrerequisites) {
    $verifyArguments = @{ RepositoryRoot = $RepositoryRoot }
    foreach ($entry in @{
        FoundationRoot=$FoundationRoot; JavaHome=$JavaHome; AndroidSdkRoot=$AndroidSdkRoot;
        NdkRoot=$NdkRoot; CMakeRoot=$CMakeRoot; AdbPath=$AdbPath
    }.GetEnumerator()) {
        if ($entry.Value) { $verifyArguments[$entry.Key] = $entry.Value }
    }
    & (Join-Path $PSScriptRoot 'VerifyAndroidPrerequisites.ps1') @verifyArguments
}

if (-not $JavaHome) { $JavaHome = $env:JAVA_HOME }
if (-not $AndroidSdkRoot) {
    $AndroidSdkRoot = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { $env:ANDROID_HOME }
}
if (-not $JavaHome -or -not $AndroidSdkRoot) {
    throw '[Build.ExternalNativeBuild] JDK 17 and Android SDK roots must be selected by parameters or environment.'
}
$env:JAVA_HOME = [IO.Path]::GetFullPath($JavaHome)
$env:ANDROID_SDK_ROOT = [IO.Path]::GetFullPath($AndroidSdkRoot)
$env:ANDROID_HOME = $env:ANDROID_SDK_ROOT

& (Join-Path $PSScriptRoot 'GenerateJetEngineAndroidProject.ps1') `
    -RepositoryRoot $RepositoryRoot -SkipPrerequisites
if ($LASTEXITCODE -ne 0) { throw '[Generate.CMake] Android project generation failed.' }

$packagingRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.PackagingRoot))
$gradlew = Join-Path $packagingRoot 'gradlew.bat'
if (-not (Test-Path -LiteralPath $gradlew -PathType Leaf)) {
    throw "[Package.Gradle] generated Gradle wrapper is missing: $gradlew"
}
Push-Location $packagingRoot
try {
    $gradleTask = ":app:assemble$Configuration"
    & $gradlew --no-daemon $gradleTask
    $gradleExitCode = $LASTEXITCODE
} finally { Pop-Location }
if ($gradleExitCode -ne 0) {
    throw "[Build.ExternalNativeBuild] Gradle/CMake/Ninja $Configuration build failed with exit code $gradleExitCode."
}

$gradleBuildRoot = Join-Path ([IO.Path]::GetFullPath((Join-Path $RepositoryRoot `
    $manifest.Outputs.IntermediateRoot))) 'Gradle'
$configurationDirectory = $Configuration.ToLowerInvariant()
$gradleApk = Join-Path $gradleBuildRoot `
    "outputs\apk\$configurationDirectory\JetEngineSandbox.apk"
if (-not (Test-Path -LiteralPath $gradleApk -PathType Leaf)) {
    $candidates = @(Get-ChildItem -LiteralPath $gradleBuildRoot -Filter '*.apk' -File -Recurse `
        -ErrorAction SilentlyContinue | Where-Object { $_.Name -notmatch '(?i)androidTest' })
    if ($candidates.Count -ne 1) {
        throw "[Package.Gradle] expected one $Configuration APK beneath $gradleBuildRoot; found=$($candidates.Count)."
    }
    $gradleApk = $candidates[0].FullName
}
if ((Get-Item -LiteralPath $gradleApk).Length -eq 0) {
    throw "[Package.Gradle] generated APK is empty: $gradleApk"
}
$stableRelativeApk = [string]$manifest.Outputs.Apks[$Configuration]
if (-not $stableRelativeApk) {
    throw "[Package.Gradle] manifest has no stable APK path for $Configuration."
}
$stableApk = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $stableRelativeApk))
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $stableApk) | Out-Null
Copy-Item -LiteralPath $gradleApk -Destination $stableApk -Force

[pscustomobject]@{
    Configuration = $Configuration
    Abi = 'arm64-v8a'
    NativeTarget = 'ForgeGame'
    BuildSystem = 'GradleExternalNativeBuildCMake'
    Apk = $stableApk
    ApkBytes = (Get-Item -LiteralPath $stableApk).Length
} | Format-List
Write-Host "Android $Configuration APK build passed." -ForegroundColor Green
