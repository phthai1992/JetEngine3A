[CmdletBinding()]
param(
    [switch]$SkipPrerequisites,
    [string]$RepositoryRoot,
    [Alias('Project')][ValidateSet('Sandbox','ContentValidation')][string]$SelectedProject='Sandbox',
    [ValidateSet('Legacy','PlayObjects','LevelStreaming')][string]$CompositionProfile='Legacy',
    [switch]$IncludeOptInModels
)

$ErrorActionPreference = 'Stop'
if (-not $RepositoryRoot) {
    $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
} else { $RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot) }

$manifestPath = Join-Path $RepositoryRoot 'Scripts\Build\Android\JetEngineAndroidBuild.psd1'
$manifest = & (Join-Path $PSScriptRoot '../ResolveJetEngineBuildGraph.ps1') -RepositoryRoot $RepositoryRoot -Platform Android -ManifestPath $manifestPath -Project $SelectedProject -CompositionProfile $CompositionProfile
$buildRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.BuildRoot))
$fragmentRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.CMakeFragmentRoot))
$intermediateRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.IntermediateRoot))
$packagingRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.PackagingRoot))
$stagingRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.StagingRoot))
$gradleBuildRoot = Join-Path $intermediateRoot 'Gradle'

function Resolve-RepoPath([string]$Path) {
    if ([IO.Path]::IsPathRooted($Path)) { return [IO.Path]::GetFullPath($Path) }
    return [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $Path))
}

function ConvertTo-CMakePath([string]$Path) {
    return ([IO.Path]::GetFullPath($Path)).Replace('\','/')
}

function Assert-Descendant([string]$Candidate, [string]$Parent, [string]$Label) {
    $prefix = $Parent.TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
    if (-not $Candidate.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw "[Generate.CMake] $Label must be below $Parent; resolved=$Candidate"
    }
}

function Reset-GeneratedDirectory([string]$Path, [string]$Parent, [string]$Label) {
    Assert-Descendant $Path $Parent $Label
    if (Test-Path -LiteralPath $Path) { Remove-Item -LiteralPath $Path -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $Path | Out-Null
}

function Write-Utf8([string]$Path, [string]$Text) {
    $parent = Split-Path -Parent $Path
    if ($parent) { New-Item -ItemType Directory -Force -Path $parent | Out-Null }
    $normalized = $Text.Replace("`r`n","`n")
    if ((Test-Path -LiteralPath $Path) -and [IO.File]::ReadAllText($Path) -ceq $normalized) { return }
    [IO.File]::WriteAllText($Path, $normalized, [Text.UTF8Encoding]::new($false))
}

function Format-CMakePaths([string[]]$Paths) {
    return (@($Paths) | ForEach-Object {
        if ($_ -like '${*') { '  "{0}"' -f $_ } else { '  "{0}"' -f (ConvertTo-CMakePath $_) }
    }) -join "`n"
}

function Format-CMakeValues([string[]]$Values) {
    return (@($Values) | ForEach-Object { '  "{0}"' -f $_ }) -join "`n"
}

function Get-ProjectIncludes($Target) {
    $corePublic = ConvertTo-CMakePath (Resolve-RepoPath 'Engine/Source/Runtime/Core/Public')
    $includes = @($Target.Includes | ForEach-Object {
        ConvertTo-CMakePath (Resolve-RepoPath $_)
    } | Where-Object { $_ -ne $corePublic })
    if ($Target.Includes -contains 'Engine/Source/Runtime/Core/Public') {
        $includes += @(ConvertTo-CMakePath (Resolve-RepoPath 'Engine/Source/Runtime'))
    }
    if ($Target.UsesNativeAppGlue) {
        $includes += @('${ANDROID_NDK}/sources/android/native_app_glue')
    }
    if ($Target.UsesFilamentFoundation) {
        $includes += @('${JETENGINE_FILAMENT_INCLUDE_DIR}')
    }
    return @($includes | Select-Object -Unique)
}

function Get-ProjectQuoteIncludes($Target) {
    $corePublic = ConvertTo-CMakePath (Resolve-RepoPath 'Engine/Source/Runtime/Core/Public')
    return @($Target.Includes | ForEach-Object {
        ConvertTo-CMakePath (Resolve-RepoPath $_)
    } | Where-Object { $_ -eq $corePublic } | Select-Object -Unique)
}

function Format-CMakeQuoteIncludeOptions([object[]]$Paths) {
    return (($Paths | ForEach-Object { '  "-iquote' + $_ + '"' }) -join "`n")
}

if (-not $SkipPrerequisites) {
    & (Join-Path $PSScriptRoot 'VerifyAndroidPrerequisites.ps1') -RepositoryRoot $RepositoryRoot -SelectedProject $SelectedProject
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$filamentPin = Import-PowerShellDataFile (Resolve-RepoPath $manifest.Foundation.PinManifest)
function Resolve-AndroidFilamentCacheDir([string]$ConfigurationName) {
    $cacheConfig = if ($ConfigurationName -eq 'Debug') { 'debug' } else { 'release' }
    $cacheRoot = Resolve-RepoPath 'DerivedData/Foundation/Filament'
    $candidate = Get-ChildItem -LiteralPath $cacheRoot -Directory -Filter "android-arm64-v8a-$cacheConfig-*" -ErrorAction SilentlyContinue |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'cache-receipt.json') -PathType Leaf } |
        Sort-Object Name -Descending |
        Select-Object -First 1
    if (-not $candidate) {
        throw "[Generate.CMake] Filament Android arm64-v8a $ConfigurationName cache not found under $cacheRoot. Run Scripts/Build/BuildFilamentFoundation.ps1 -Platform Android -Configuration $ConfigurationName."
    }
    return $candidate.FullName
}
$filamentDebugDir = Resolve-AndroidFilamentCacheDir 'Debug'
$filamentReleaseDir = Resolve-AndroidFilamentCacheDir 'Release'
$filamentAndroidLibs = @($filamentPin.Android.StaticLibraries)

$repoBuildParent = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot 'Build'))
$repoIntermediateParent = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot 'Intermediate'))
Reset-GeneratedDirectory $buildRoot $repoBuildParent 'Android build root'
New-Item -ItemType Directory -Force -Path $intermediateRoot | Out-Null
Reset-GeneratedDirectory $packagingRoot $intermediateRoot 'packaging root'
Reset-GeneratedDirectory $stagingRoot $intermediateRoot 'staging root'
Reset-GeneratedDirectory $gradleBuildRoot $intermediateRoot 'Gradle output root'
New-Item -ItemType Directory -Force -Path $fragmentRoot | Out-Null

$scaffold = Resolve-RepoPath $manifest.Foundation.PackagingScaffold
if (-not (Test-Path -LiteralPath $scaffold -PathType Container)) {
    throw "[Generate.Gradle] Android packaging scaffold is missing: $scaffold"
}
Remove-Item -LiteralPath $packagingRoot -Recurse -Force
Copy-Item -LiteralPath $scaffold -Destination $packagingRoot -Recurse -Force

$selectedGradle = Join-Path $packagingRoot 'app/build.gradle'
Write-Utf8 $selectedGradle ([IO.File]::ReadAllText($selectedGradle).Replace('com.jetengine.sandbox', $manifest.Identity.ApplicationId).Replace('JetEngineSandbox.apk', $manifest.Outputs.ApkName))

$gradleProperties = Join-Path $packagingRoot 'gradle.properties'
$propertiesText = if (Test-Path -LiteralPath $gradleProperties) {
    Get-Content -Raw -LiteralPath $gradleProperties
} else { '' }
$propertiesText += "`nJETENGINE_STAGING_ROOT=$(ConvertTo-CMakePath $stagingRoot)"
$propertiesText += "`nJETENGINE_CMAKE_FILE=$(ConvertTo-CMakePath (Join-Path $buildRoot 'CMakeLists.txt'))"
$propertiesText += "`nJETENGINE_REPOSITORY_ROOT=$(ConvertTo-CMakePath $RepositoryRoot)"
$propertiesText += "`nJETENGINE_SELECTED_PROJECT=$SelectedProject"
$propertiesText += "`nJETENGINE_COMPOSITION_PROFILE=$CompositionProfile"
$propertiesText += "`nJETENGINE_INCLUDE_OPTIN_MODELS=$(if($IncludeOptInModels){'true'}else{'false'})"
$propertiesText += "`nJETENGINE_NATIVE_BUILD_ROOT=$(ConvertTo-CMakePath (Join-Path $intermediateRoot 'NativeShipping'))"
$propertiesText += "`nJETENGINE_GRADLE_BUILD_ROOT=$(ConvertTo-CMakePath $gradleBuildRoot)`n"
Write-Utf8 $gradleProperties $propertiesText

$debugLibPaths = @($filamentAndroidLibs | ForEach-Object { ConvertTo-CMakePath (Join-Path (Join-Path $filamentDebugDir 'lib') $_) })
if (Test-Path -LiteralPath (Join-Path (Join-Path $filamentDebugDir 'lib') 'libperfetto.a') -PathType Leaf) {
    $debugLibPaths += ConvertTo-CMakePath (Join-Path (Join-Path $filamentDebugDir 'lib') 'libperfetto.a')
}
$releaseLibPaths = @($filamentAndroidLibs | ForEach-Object { ConvertTo-CMakePath (Join-Path (Join-Path $filamentReleaseDir 'lib') $_) })
if (Test-Path -LiteralPath (Join-Path (Join-Path $filamentReleaseDir 'lib') 'libperfetto.a') -PathType Leaf) {
    $releaseLibPaths += ConvertTo-CMakePath (Join-Path (Join-Path $filamentReleaseDir 'lib') 'libperfetto.a')
}

$filamentFragment = @"
# Generated from DerivedData Filament Android arm64-v8a prebuilt cache. Do not edit.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(JETENGINE_FILAMENT_INCLUDE_DIR "$(ConvertTo-CMakePath (Join-Path $filamentDebugDir 'include'))")
  set(JETENGINE_FILAMENT_LIBS
$(Format-CMakeValues $debugLibPaths)
  )
else()
  set(JETENGINE_FILAMENT_INCLUDE_DIR "$(ConvertTo-CMakePath (Join-Path $filamentReleaseDir 'include'))")
  set(JETENGINE_FILAMENT_LIBS
$(Format-CMakeValues $releaseLibPaths)
  )
endif()
"@
Write-Utf8 (Join-Path $fragmentRoot 'FilamentTargets.cmake') $filamentFragment

$projectMap = @{}
foreach ($project in $manifest.Projects) { $projectMap[$project.Name] = $project }
$engineLines = [Collections.Generic.List[string]]::new()
$commonDefinitions = @('ANDROID_ARM_NEON')

foreach ($name in @($manifest.Projects | Where-Object Type -eq 'StaticLibrary' | ForEach-Object Name)) {
    $project = $projectMap[$name]
    if (-not $project) { throw "[Generate.CMake] manifest project is missing: $name" }
    $sources = @($project.Sources | Where-Object { $_ } | ForEach-Object { Resolve-RepoPath $_ })
    if ($sources.Count -eq 0) {
        Write-Host "[Generate.CMake] registered module '$name' has no sources yet; target omitted from the CMake graph."
        continue
    }
    $includes = @(Get-ProjectIncludes $project)
    $quoteIncludes = @(Get-ProjectQuoteIncludes $project)
    $cxxStd = if ($project.UsesFilamentFoundation) { 'cxx_std_20' } else { 'cxx_std_17' }
    [void]$engineLines.Add("add_library($name STATIC")
    [void]$engineLines.Add((Format-CMakePaths $sources))
    [void]$engineLines.Add(')')
    [void]$engineLines.Add("target_include_directories($name PRIVATE")
    [void]$engineLines.Add((Format-CMakeValues $includes))
    [void]$engineLines.Add(')')
    [void]$engineLines.Add("target_compile_features($name PUBLIC $cxxStd)")
    [void]$engineLines.Add("target_compile_definitions($name PRIVATE`n  `${JETENGINE_CONFIGURATION_DEFINITIONS}`n$(Format-CMakeValues $commonDefinitions)`n)")
    if ($quoteIncludes.Count) {
        [void]$engineLines.Add("target_compile_options($name PRIVATE`n$(Format-CMakeQuoteIncludeOptions $quoteIncludes)`n)")
    }
    $staticLinks = @($project.References | Where-Object { $_ }) + @($project.SystemLibraries | Where-Object { $_ })
    if ($project.UsesFilamentFoundation) {
        [void]$engineLines.Add("target_link_libraries($name PUBLIC `${JETENGINE_FILAMENT_LIBS} vulkan android log atomic)")
    }
    if ($staticLinks.Count) {
        [void]$engineLines.Add("target_link_libraries($name PRIVATE $($staticLinks -join ' '))")
    }
    [void]$engineLines.Add('')
}

$application = $projectMap[$manifest.Target.Name]
$composition = Join-Path $intermediateRoot "ProjectSelection/$SelectedProject"
$null = & (Join-Path $PSScriptRoot '../GenerateProjectComposition.ps1') -Platform Android -Project $SelectedProject -OutputDirectory $composition -RepositoryRoot $RepositoryRoot -CompositionProfile $CompositionProfile -IncludeOptInModels:$IncludeOptInModels -VerifyCodec:$IncludeOptInModels
$application.Includes += @($composition.Substring($RepositoryRoot.Length + 1))
$applicationSources = @($application.Sources | ForEach-Object { Resolve-RepoPath $_ }) + @('${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c')
$applicationIncludes = @(Get-ProjectIncludes $application)
$applicationQuoteIncludes = @(Get-ProjectQuoteIncludes $application)

$nativeExecutables = @($manifest.Projects | Where-Object { $_.Type -eq 'NativeExecutable' })
if ($nativeExecutables.Count -eq 0) {
    throw '[Generate.CMake] the manifest declares no NativeExecutable target.'
}
$nativeExecutableLines = [Collections.Generic.List[string]]::new()
foreach ($executable in $nativeExecutables) {
    $executableName = [string]$executable.Name
    if (-not $executableName) {
        throw '[Generate.CMake] a NativeExecutable entry is missing its Name.'
    }
    $allowedReferences = @($executable.AllowedReferences | Where-Object { $_ })
    if ($allowedReferences.Count -eq 0) {
        throw "[Generate.CMake] NativeExecutable '$executableName' must declare AllowedReferences."
    }
    $executableReferences = @($executable.References | Where-Object { $_ })
    if ($executableReferences.Count -eq 0) {
        throw "[Generate.CMake] NativeExecutable '$executableName' declares no References."
    }
    $disallowed = @($executableReferences | Where-Object { $allowedReferences -notcontains $_ })
    if ($disallowed.Count) {
        throw "[Generate.CMake] NativeExecutable '$executableName' may link only $($allowedReferences -join ', '); disallowed: $($disallowed -join ', ')."
    }
    $executableSources = @($executable.Sources | ForEach-Object { Resolve-RepoPath $_ })
    if ($executableSources.Count -eq 0) {
        throw "[Generate.CMake] NativeExecutable '$executableName' declares no Sources."
    }
    $executableIncludes = @(Get-ProjectIncludes $executable)
    if ($executableName -eq 'PlatformTests') {
        $executableIncludes += '${ANDROID_NDK}/sources/android/native_app_glue'
    }
    $executableQuoteIncludes = @(Get-ProjectQuoteIncludes $executable)
    $outputName = if ($executable.OutputName) { [string]$executable.OutputName } else { $executableName }

    [void]$nativeExecutableLines.Add(@"
# Standalone $executableName contract executable; never linked into libJetEngine.so or an APK.
add_executable($executableName
$(Format-CMakePaths $executableSources)
)
target_include_directories($executableName PRIVATE
$(Format-CMakeValues $executableIncludes)
)
target_compile_features($executableName PRIVATE cxx_std_17)
target_compile_definitions($executableName PRIVATE
  `${JETENGINE_CONFIGURATION_DEFINITIONS}
$(Format-CMakeValues $commonDefinitions)
)
target_compile_options($executableName PRIVATE
$(Format-CMakeQuoteIncludeOptions $executableQuoteIncludes)
)
target_link_libraries($executableName PRIVATE $($executableReferences -join ' ') $(@($executable.SystemLibraries) -join ' '))
set_target_properties($executableName PROPERTIES OUTPUT_NAME "$outputName")
"@)
    foreach ($source in $executable.Sources) {
        if ($executable.SourceIncludes -and $executable.SourceIncludes.ContainsKey($source)) {
            $roots = @($executable.SourceIncludes[$source] | ForEach-Object { Resolve-RepoPath $_ })
            [void]$nativeExecutableLines.Add("set_property(SOURCE `"$(ConvertTo-CMakePath (Resolve-RepoPath $source))`" APPEND PROPERTY INCLUDE_DIRECTORIES`n$(Format-CMakePaths $roots)`n)")
        }
    }
}

$appRefs = @($application.References | Where-Object { $_ } | Select-Object -Unique)
$engineFragment = @"
# Generated JetEngine Android targets. Do not edit.
$($engineLines -join "`n")
$($nativeExecutableLines -join "`n")
add_library(JetEngine SHARED
$(Format-CMakePaths $applicationSources)
)
target_include_directories(JetEngine PRIVATE
$(Format-CMakeValues $applicationIncludes)
  "`${ANDROID_NDK}/sources/android/native_app_glue"
)
target_compile_options(JetEngine PRIVATE
$(Format-CMakeQuoteIncludeOptions $applicationQuoteIncludes)
)
target_compile_features(JetEngine PRIVATE cxx_std_17)
target_compile_definitions(JetEngine PRIVATE JETENGINE_PROJECT_COMPOSITION=1)
target_compile_definitions(JetEngine PRIVATE
  `${JETENGINE_CONFIGURATION_DEFINITIONS}
$(Format-CMakeValues $commonDefinitions)
)
target_link_options(JetEngine PRIVATE
  "-Wl,-u,ANativeActivity_onCreate"
)
target_link_libraries(JetEngine PRIVATE
  $($appRefs -join "`n  ")
  android
  log
  atomic
  vulkan
)
set_target_properties(JetEngine PROPERTIES OUTPUT_NAME "JetEngine")
"@
Write-Utf8 (Join-Path $fragmentRoot 'JetEngineTargets.cmake') $engineFragment

$topLevelCMake = @"
cmake_minimum_required(VERSION 3.22.1)
project(JetEngineAndroid LANGUAGES C CXX)

if(NOT ANDROID)
  message(FATAL_ERROR "JetEngine Android CMake graph requires the Android NDK toolchain.")
endif()
if(NOT CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
  message(FATAL_ERROR "JetEngine Android supports only arm64-v8a.")
endif()
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(JETENGINE_CONFIGURATION_DEFINITIONS
$(Format-CMakeValues @($manifest.Configurations.Debug.Defines))
  )
elseif(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
  set(JETENGINE_CONFIGURATION_DEFINITIONS
$(Format-CMakeValues @($manifest.Configurations.Release.Defines))
  )
else()
  message(FATAL_ERROR "JetEngine Android supports only Debug or the AGP Release native mapping; observed='`${CMAKE_BUILD_TYPE}'.")
endif()

set(CMAKE_OBJECT_PATH_MAX 250)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set_property(GLOBAL PROPERTY JOB_POOLS jetengine_compile=4 jetengine_link=1)
set(CMAKE_JOB_POOL_COMPILE jetengine_compile)
set(CMAKE_JOB_POOL_LINK jetengine_link)
set(ANDROID_STL "c++_shared" CACHE STRING "JetEngine Android STL" FORCE)

include("`${CMAKE_CURRENT_LIST_DIR}/generated/FilamentTargets.cmake")
include("`${CMAKE_CURRENT_LIST_DIR}/generated/JetEngineTargets.cmake")
"@
Write-Utf8 (Join-Path $buildRoot 'CMakeLists.txt') $topLevelCMake

Write-Host "Generated Android CMake graph beneath $buildRoot"
Write-Host "Generated Gradle externalNativeBuild workspace beneath $packagingRoot"
