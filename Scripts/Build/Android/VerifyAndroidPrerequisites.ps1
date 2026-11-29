[CmdletBinding()]
param(
    [string]$RepositoryRoot,
    [string]$JavaHome,
    [string]$AndroidSdkRoot,
    [string]$NdkRoot,
    [string]$CMakeRoot,
    [string]$AdbPath,
    [string]$AaptPath,
    [ValidateSet('Sandbox','ContentValidation')][string]$SelectedProject = 'Sandbox'
)

$ErrorActionPreference = 'Stop'
$toolRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../..'))
$filamentPin = Import-PowerShellDataFile (Join-Path $toolRoot 'Engine/Foundation/Revisions/filament.psd1')
$expectedNdk = [string]$filamentPin.ExpectedNdkRevision
$expectedCMake = [string]$filamentPin.MinCMakeVersion

function Stop-Prerequisite {
    param([string]$Stage, [string]$Name, [string]$Expected,
          [string]$Observed, [string]$Remediation)
    throw "[$Stage] prerequisite=$Name; expected=$Expected; observed=$Observed; remediation=$Remediation"
}

function Resolve-FullPath([string]$Path, [string]$Base) {
    if (-not $Path) { return $null }
    if ([IO.Path]::IsPathRooted($Path)) { return [IO.Path]::GetFullPath($Path) }
    return [IO.Path]::GetFullPath((Join-Path $Base $Path))
}

function Require-File([string]$Path, [string]$Stage, [string]$Name,
                      [string]$Expected, [string]$Remediation) {
    if (-not $Path -or -not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        $observed = if ($Path) { "missing: $Path" } else { '<unset>' }
        Stop-Prerequisite $Stage $Name $Expected $observed $Remediation
    }
}

function Require-Directory([string]$Path, [string]$Stage, [string]$Name,
                           [string]$Expected, [string]$Remediation) {
    if (-not $Path -or -not (Test-Path -LiteralPath $Path -PathType Container)) {
        $observed = if ($Path) { "missing: $Path" } else { '<unset>' }
        Stop-Prerequisite $Stage $Name $Expected $observed $Remediation
    }
}

if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
} else { $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot) }
Require-Directory $RepositoryRoot 'Prerequisite.Repository' 'RepositoryRoot' `
    'a JetEngine repository root' 'Pass -RepositoryRoot pointing at the clean JetEngine checkout.'

$manifestPath = Join-Path $RepositoryRoot 'Scripts\Build\Android\JetEngineAndroidBuild.psd1'
Require-File $manifestPath 'Prerequisite.Repository' 'AndroidManifest' `
    'Scripts/Build/Android/JetEngineAndroidBuild.psd1' `
    'Restore the authored Android build manifest from source control.'
try { $manifest = & (Join-Path $PSScriptRoot '../ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform Android -ManifestPath $manifestPath -Project $SelectedProject }
catch {
    Stop-Prerequisite 'Prerequisite.Repository' 'AndroidManifest' 'valid PowerShell data' `
        $_.Exception.Message 'Fix the authored manifest syntax before generation.'
}

$targetConfigurations = @($manifest.Target.Configurations)
$targetObservation = "schema=$($manifest.SchemaVersion), configurations=$($targetConfigurations -join ','), " +
    "buildSystem=$($manifest.Target.BuildSystem), cmake=$($manifest.Target.CMakeVersion), " +
    "generator=$($manifest.Target.CMakeGenerator), abi=$($manifest.Target.NativeAbi), " +
    "compileApi=$($manifest.Target.CompileApi), targetApi=$($manifest.Target.TargetApi), " +
    "minimumApi=$($manifest.Target.MinimumApi), ndk=$($manifest.Target.NdkRevision), " +
    "renderer=$($manifest.Target.Renderer), java=$($manifest.Foundation.JavaMajorVersion), " +
    "gradle=$($manifest.Foundation.GradleWrapperVersion), agp=$($manifest.Foundation.AndroidGradlePluginVersion)"
$debugDefinitions = @($manifest.Configurations.Debug.Defines)
$releaseDefinitions = @($manifest.Configurations.Release.Defines)
if ([int]$manifest.SchemaVersion -ne 3 -or
    $targetConfigurations.Count -ne 2 -or
    $targetConfigurations[0] -ne 'Debug' -or
    $targetConfigurations[1] -ne 'Release' -or
    $manifest.Target.BuildSystem -ne 'GradleExternalNativeBuildCMake' -or
    $manifest.Target.CMakeVersion -ne $expectedCMake -or
    $manifest.Target.CMakeGenerator -ne 'Ninja' -or
    $manifest.Target.NativeAbi -ne 'arm64-v8a' -or
    [int]$manifest.Target.CompileApi -ne 31 -or
    [int]$manifest.Target.TargetApi -ne 31 -or
    [int]$manifest.Target.MinimumApi -ne 31 -or
    $manifest.Target.NdkRevision -ne $expectedNdk -or
    $manifest.Target.Renderer -ne 'Vulkan' -or
    [int]$manifest.Foundation.JavaMajorVersion -ne 17 -or
    $manifest.Foundation.GradleWrapperVersion -ne '7.4' -or
    $manifest.Foundation.AndroidGradlePluginVersion -ne '7.3.0' -or
    $manifest.Identity.ActivityClass -ne 'android.app.NativeActivity' -or
    $manifest.Identity.NativeLibraryName -ne 'JetEngine' -or
    $manifest.Identity.ApplicationId -ne $manifest.SelectedProject.ApplicationId -or
    $manifest.Identity.DebugApplicationIdSuffix -ne '.debug' -or
    'JETENGINE_DEBUG' -notin $debugDefinitions -or
    'JETENGINE_ENABLE_THREAD_VALIDATION=1' -notin $debugDefinitions -or
    'JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS=1' -notin $debugDefinitions -or
    'JETENGINE_RELEASE' -notin $releaseDefinitions -or
    'NDEBUG' -notin $releaseDefinitions -or
    'JETENGINE_ENABLE_THREAD_VALIDATION=0' -notin $releaseDefinitions -or
    'JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0' -notin $releaseDefinitions -or
    'JETENGINE_ENABLE_AUTOMATION=0' -notin $releaseDefinitions -or
    'JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS=0' -notin $releaseDefinitions) {
    Stop-Prerequisite 'Prerequisite.Repository' 'AndroidTargetManifest' `
        "schema 3, GradleExternalNativeBuildCMake, Debug+Release/arm64-v8a, NativeActivity/JetEngine, API 31, NDK $expectedNdk, CMake $expectedCMake/Ninja, Vulkan, JDK 17, Gradle 7.4, AGP 7.3.0" `
        $targetObservation 'Restore the canonical authored Android target manifest.'
}

if (-not $JavaHome) { $JavaHome = $env:JAVA_HOME }
if ($JavaHome) { $JavaHome = [IO.Path]::GetFullPath($JavaHome) }
Require-Directory $JavaHome 'Prerequisite.Java' 'JAVA_HOME' 'JDK 17 root' `
    'Install JDK 17 and set JAVA_HOME or pass -JavaHome.'
$javaExe = Join-Path $JavaHome 'bin\java.exe'
$javaRelease = Join-Path $JavaHome 'release'
Require-File $javaExe 'Prerequisite.Java' 'java.exe' 'JDK 17 bin/java.exe' `
    'Install a complete JDK 17 distribution.'
Require-File $javaRelease 'Prerequisite.Java' 'JDK release metadata' 'JAVA_VERSION beginning with 17' `
    'Install a complete JDK 17 distribution.'
$javaReleaseText = Get-Content -Raw -LiteralPath $javaRelease
if ($javaReleaseText -notmatch 'JAVA_VERSION\s*=\s*"17(?:\.|"|-)') {
    Stop-Prerequisite 'Prerequisite.Java' 'JDKVersion' 'major version 17' `
        $javaReleaseText.Trim() 'Select JDK 17 and update JAVA_HOME.'
}

if (-not $AndroidSdkRoot) {
    $AndroidSdkRoot = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { $env:ANDROID_HOME }
}
if ($AndroidSdkRoot) { $AndroidSdkRoot = [IO.Path]::GetFullPath($AndroidSdkRoot) }
Require-Directory $AndroidSdkRoot 'Prerequisite.AndroidSdk' 'AndroidSdkRoot' `
    'Android SDK containing platform/build tools 31 and platform-tools' `
    'Install Android SDK platform/build tools 31 and platform-tools, then set ANDROID_SDK_ROOT.'
Require-File (Join-Path $AndroidSdkRoot 'platforms\android-31\android.jar') `
    'Prerequisite.AndroidSdk' 'AndroidPlatform31' 'platforms/android-31/android.jar' `
    'Install Android SDK Platform 31.'
if (-not $AaptPath) {
    $AaptPath = Get-ChildItem -LiteralPath (Join-Path $AndroidSdkRoot 'build-tools') `
        -Filter 'aapt.exe' -File -Recurse -ErrorAction SilentlyContinue |
        Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
}
Require-File $AaptPath 'Prerequisite.AndroidSdk' 'AndroidBuildTools' `
    'SDK build-tools containing aapt.exe' 'Install Android SDK Build Tools 31.'
if (-not $AdbPath) { $AdbPath = Join-Path $AndroidSdkRoot 'platform-tools\adb.exe' }
if ($AdbPath) { $AdbPath = [IO.Path]::GetFullPath($AdbPath) }
Require-File $AdbPath 'Prerequisite.AndroidSdk' 'adb' 'platform-tools/adb.exe' `
    'Install Android SDK Platform Tools; a connected device is not required for package build.'

if (-not $NdkRoot) { $NdkRoot = Join-Path $AndroidSdkRoot "ndk\$expectedNdk" }
$NdkRoot = [IO.Path]::GetFullPath($NdkRoot)
Require-Directory $NdkRoot 'Prerequisite.Ndk' 'AndroidNdkRoot' "NDK $expectedNdk" `
    "Install NDK revision $expectedNdk beneath the selected SDK."
$ndkProperties = Join-Path $NdkRoot 'source.properties'
Require-File $ndkProperties 'Prerequisite.Ndk' 'NDK source.properties' `
    "Pkg.Revision = $expectedNdk" "Reinstall NDK revision $expectedNdk."
$ndkText = Get-Content -Raw -LiteralPath $ndkProperties
if ($ndkText -notmatch ('Pkg\.Revision\s*=\s*' + [regex]::Escape($expectedNdk))) {
    Stop-Prerequisite 'Prerequisite.Ndk' 'NDKVersion' $expectedNdk $ndkText.Trim() `
        "Select/install NDK revision $expectedNdk."
}
$ndkCompiler = Join-Path $NdkRoot 'toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
$ndkRuntime = Join-Path $NdkRoot 'toolchains\llvm\prebuilt\windows-x86_64\sysroot\usr\lib\aarch64-linux-android\libc++_shared.so'
$ndkGlue = Join-Path $NdkRoot 'sources\android\native_app_glue\android_native_app_glue.c'
Require-File $ndkCompiler 'Prerequisite.Ndk' 'NDKCompiler' `
    "NDK $expectedNdk Windows ARM64 clang++ toolchain" "Reinstall NDK $expectedNdk."
Require-File $ndkRuntime 'Prerequisite.Ndk' 'NDKCxxRuntime' `
    'aarch64-linux-android libc++_shared.so' "Reinstall NDK $expectedNdk."
Require-File $ndkGlue 'Prerequisite.Ndk' 'NDKNativeAppGlue' `
    'sources/android/native_app_glue/android_native_app_glue.c' "Reinstall NDK $expectedNdk."

if (-not $CMakeRoot) { $CMakeRoot = Join-Path $AndroidSdkRoot "cmake\$expectedCMake" }
$CMakeRoot = [IO.Path]::GetFullPath($CMakeRoot)
Require-Directory $CMakeRoot 'Prerequisite.CMake' 'AndroidSdkCMakeRoot' `
    "SDK CMake $expectedCMake" "Install SDK package cmake;$expectedCMake."
$cmakeProperties = Join-Path $CMakeRoot 'source.properties'
Require-File $cmakeProperties 'Prerequisite.CMake' 'CMake source.properties' `
    "Pkg.Revision = $expectedCMake" "Reinstall SDK package cmake;$expectedCMake."
$cmakeText = Get-Content -Raw -LiteralPath $cmakeProperties
if ($cmakeText -notmatch ('Pkg\.Revision\s*=\s*' + [regex]::Escape($expectedCMake))) {
    Stop-Prerequisite 'Prerequisite.CMake' 'CMakeVersion' $expectedCMake $cmakeText.Trim() `
        "Select/install SDK package cmake;$expectedCMake."
}
$cmakeExe = Join-Path $CMakeRoot 'bin\cmake.exe'
$ninjaExe = Join-Path $CMakeRoot 'bin\ninja.exe'
Require-File $cmakeExe 'Prerequisite.CMake' 'cmake.exe' `
    "SDK CMake $expectedCMake executable" "Reinstall SDK package cmake;$expectedCMake."
Require-File $ninjaExe 'Prerequisite.Ninja' 'ninja.exe' `
    "Ninja bundled with SDK CMake $expectedCMake" "Reinstall SDK package cmake;$expectedCMake."

$packagingRoot = Resolve-FullPath $manifest.Foundation.PackagingScaffold $RepositoryRoot
foreach ($relative in @(
    'build.gradle','settings.gradle','gradlew.bat','gradle\wrapper\gradle-wrapper.jar',
    'gradle\wrapper\gradle-wrapper.properties','app\build.gradle','app\src\main\AndroidManifest.xml')) {
    Require-File (Join-Path $packagingRoot $relative) 'Prerequisite.Foundation' `
        'AndroidPackagingScaffold' $relative `
        'Restore the authored JetEngine Android packaging scaffold.'
}

$cacheRoot = Join-Path $RepositoryRoot 'DerivedData\Foundation\Filament'
$debugCache = Get-ChildItem -LiteralPath $cacheRoot -Directory -Filter 'android-arm64-v8a-debug-*' -ErrorAction SilentlyContinue |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'cache-receipt.json') -PathType Leaf } |
    Select-Object -First 1
$releaseCache = Get-ChildItem -LiteralPath $cacheRoot -Directory -Filter 'android-arm64-v8a-release-*' -ErrorAction SilentlyContinue |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'cache-receipt.json') -PathType Leaf } |
    Select-Object -First 1
if (-not $debugCache -or -not $releaseCache) {
    Stop-Prerequisite 'Prerequisite.Foundation' 'FilamentAndroidCache' `
        'DerivedData/Foundation/Filament/android-arm64-v8a-{debug,release}-* caches' `
        "debug=$([bool]$debugCache), release=$([bool]$releaseCache)" `
        'Run Scripts/Build/BuildFilamentFoundation.ps1 -Platform Android -Configuration Debug and Release.'
}

foreach ($mat in @('Engine\Content\Materials\UnlitColor.mat','Engine\Content\Materials\UnlitTextured.mat')) {
    Require-File (Join-Path $RepositoryRoot $mat) 'Prerequisite.Materials' `
        'FilamentMaterialSource' $mat 'Restore authored Filament .mat sources.'
}

[pscustomobject]@{
    RepositoryRoot = $RepositoryRoot
    FilamentTag = $filamentPin.Tag
    FilamentCommit = $filamentPin.Commit
    Gradle = $manifest.Foundation.GradleWrapperVersion
    AndroidGradlePlugin = $manifest.Foundation.AndroidGradlePluginVersion
    JavaHome = $JavaHome
    AndroidSdk = $AndroidSdkRoot
    AndroidPlatform = 31
    Aapt = $AaptPath
    Adb = $AdbPath
    Ndk = $NdkRoot
    NdkRevision = $expectedNdk
    NdkCompiler = $ndkCompiler
    CMake = $cmakeExe
    CMakeVersion = $expectedCMake
    Ninja = $ninjaExe
    Configurations = ($targetConfigurations -join ',')
    DeviceRequired = $false
} | Format-List
Write-Host "Android target configurations=$($targetConfigurations -join ',')"
Write-Host 'Android prerequisites are ready.' -ForegroundColor Green
