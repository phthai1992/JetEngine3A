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
    [switch]$SkipPrerequisites,
    [ValidateSet('Sandbox','ContentValidation')][string]$Project='Sandbox',
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy',
    [switch]$IncludeOptInModels
)

$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
} else { $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot) }
$manifest = & (Join-Path $PSScriptRoot '../ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform Android -Project $Project -CompositionProfile $CompositionProfile
if ($Configuration -notin @($manifest.Target.Configurations) -or
    -not $manifest.Configurations.ContainsKey($Configuration)) {
    throw "[Build.Configuration] unsupported Android configuration '$Configuration'; expected Debug or Release."
}

if (-not $SkipPrerequisites) {
    $verifyArguments = @{ RepositoryRoot = $RepositoryRoot;SelectedProject=$Project }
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
$expectedNdkRevision = [string]$manifest.Target.NdkRevision
$expectedCMakeVersion = [string]$manifest.Target.CMakeVersion
if (-not $NdkRoot) { $NdkRoot = Join-Path $AndroidSdkRoot "ndk\$expectedNdkRevision" }
if (-not $CMakeRoot) { $CMakeRoot = Join-Path $AndroidSdkRoot "cmake\$expectedCMakeVersion" }
$NdkRoot = [IO.Path]::GetFullPath($NdkRoot)
$CMakeRoot = [IO.Path]::GetFullPath($CMakeRoot)
$cmakeExe = Join-Path $CMakeRoot 'bin\cmake.exe'
$ninjaExe = Join-Path $CMakeRoot 'bin\ninja.exe'
$toolchainFile = Join-Path $NdkRoot 'build\cmake\android.toolchain.cmake'
foreach ($requiredTool in @($cmakeExe, $ninjaExe, $toolchainFile)) {
    if (-not (Test-Path -LiteralPath $requiredTool -PathType Leaf)) {
        throw "[Build.CoreMathTests] required Android native build input is missing: $requiredTool"
    }
}
$env:JAVA_HOME = [IO.Path]::GetFullPath($JavaHome)
$env:ANDROID_SDK_ROOT = [IO.Path]::GetFullPath($AndroidSdkRoot)
$env:ANDROID_HOME = $env:ANDROID_SDK_ROOT

& (Join-Path $PSScriptRoot 'GenerateJetEngineAndroidProject.ps1') `
    -RepositoryRoot $RepositoryRoot -SkipPrerequisites -Project $Project -CompositionProfile $CompositionProfile -IncludeOptInModels:$IncludeOptInModels
if (-not $?) { throw '[Generate.CMake] Android project generation failed.' }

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
    "outputs\apk\$configurationDirectory\$($manifest.Outputs.ApkName)"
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

# Every NativeExecutable the manifest declares is configured once and built in
# the same CMake tree, so adding a suite is a manifest edit rather than another
# hand-written block here.
$nativeExecutables = @($manifest.Projects | Where-Object { $_.Type -eq 'NativeExecutable' })
if ($nativeExecutables.Count -eq 0) {
    throw '[Build.NativeTests] the manifest declares no NativeExecutable target.'
}
$nativeBuildRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot "$($manifest.Paths.AndroidIntermediateRoot)/NativeTests/$Configuration"))
New-Item -ItemType Directory -Force -Path $nativeBuildRoot | Out-Null
$cmakeSourceRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.BuildRoot))
$binaryRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.BinaryRoot))
# NDK r21e exposes native APIs through 30; 'latest' selects that pinned
# ceiling while the authored APK manifest retains its API-31 install floor.
& $cmakeExe -S $cmakeSourceRoot -B $nativeBuildRoot -G Ninja `
    "-DCMAKE_MAKE_PROGRAM=$ninjaExe" `
    "-DCMAKE_TOOLCHAIN_FILE=$toolchainFile" `
    "-DANDROID_ABI=$($manifest.Target.NativeAbi)" `
    "-DANDROID_PLATFORM=$($manifest.Target.NativePlatform)" `
    '-DANDROID_STL=c++_shared' `
    "-DCMAKE_BUILD_TYPE=$Configuration"
if ($LASTEXITCODE -ne 0) {
    throw "[Build.NativeTests] CMake configure failed for $Configuration with exit code $LASTEXITCODE."
}

$nativeTestOutputs = [ordered]@{}
foreach ($executable in $nativeExecutables) {
    $targetName = [string]$executable.Name
    $outputName = if ($executable.OutputName) { [string]$executable.OutputName } else { $targetName }
    $outputKey = [string]$executable.StableOutputKey
    if (-not $outputKey) {
        throw "[Build.NativeTests] NativeExecutable '$targetName' declares no StableOutputKey."
    }

    & $cmakeExe --build $nativeBuildRoot --target $targetName --parallel 4
    if ($LASTEXITCODE -ne 0) {
        throw "[Build.NativeTests] $targetName build failed for $Configuration with exit code $LASTEXITCODE."
    }
    $candidates = @(Get-ChildItem -LiteralPath $nativeBuildRoot -File -Recurse |
        Where-Object { $_.Name -eq $outputName })
    if ($candidates.Count -ne 1 -or $candidates[0].Length -eq 0) {
        throw "[Build.NativeTests] expected one non-empty $outputName output; found=$($candidates.Count)."
    }
    $stableRelative = [string]$manifest.Outputs[$outputKey][$Configuration]
    if (-not $stableRelative) {
        throw "[Build.NativeTests] manifest has no stable '$outputKey' path for $Configuration."
    }
    $stablePath = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $stableRelative))
    if (-not $stablePath.StartsWith($binaryRoot + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) {
        throw "[Build.NativeTests] stable output must remain below $binaryRoot; resolved=$stablePath"
    }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $stablePath) | Out-Null
    Copy-Item -LiteralPath $candidates[0].FullName -Destination $stablePath -Force
    $nativeTestOutputs[$outputKey] = $stablePath
}

$summary = [ordered]@{
    Configuration = $Configuration
    Abi = 'arm64-v8a'
    NativeTarget = 'ForgeGame'
    BuildSystem = 'GradleExternalNativeBuildCMake'
    Apk = $stableApk
    ApkBytes = (Get-Item -LiteralPath $stableApk).Length
}
foreach ($entry in $nativeTestOutputs.GetEnumerator()) {
    $summary[$entry.Key] = $entry.Value
    $summary["$($entry.Key)Bytes"] = (Get-Item -LiteralPath $entry.Value).Length
}
[pscustomobject]$summary | Format-List
Write-Host "Android $Configuration APK build passed." -ForegroundColor Green
