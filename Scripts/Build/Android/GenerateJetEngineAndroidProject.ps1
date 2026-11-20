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
$shaderRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.ShaderOutputRoot))
$stagingRoot = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot $manifest.Outputs.StagingRoot))
$gradleBuildRoot = Join-Path $intermediateRoot 'Gradle'
$generatedInputRoot = Join-Path $intermediateRoot 'Generated'
$foundationOverrideHeader = Join-Path $generatedInputRoot 'AndroidFoundationConfig.h'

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
    $normalized=$Text.Replace("`r`n","`n")
    if((Test-Path -LiteralPath $Path) -and [IO.File]::ReadAllText($Path) -ceq $normalized){return}
    [IO.File]::WriteAllText($Path, $normalized, [Text.UTF8Encoding]::new($false))
}

function Get-VcxCompileSources([string]$SelectedProjectRelative, [string[]]$ExcludePatterns = @()) {
    $projectPath = Resolve-RepoPath $SelectedProjectRelative
    [xml]$xml = Get-Content -Raw -LiteralPath $projectPath
    $namespace = [Xml.XmlNamespaceManager]::new($xml.NameTable)
    $namespace.AddNamespace('m','http://schemas.microsoft.com/developer/msbuild/2003')
    $projectDirectory = Split-Path -Parent $projectPath
    $sources = foreach ($node in @($xml.SelectNodes('//m:ClCompile[@Include]', $namespace))) {
        $include = [string]$node.Include
        if (-not $include -or $include -match '^\$\(') { continue }
        $resolved = [IO.Path]::GetFullPath((Join-Path $projectDirectory $include))
        if (-not (Test-Path -LiteralPath $resolved -PathType Leaf)) {
            throw "[Generate.CMake] pinned project source is missing: project=$SelectedProjectRelative source=$resolved"
        }
        $normalized = $resolved.Replace('\','/')
        $excluded = $false
        foreach ($pattern in $ExcludePatterns) {
            if ($normalized -match $pattern) { $excluded = $true; break }
        }
        if (-not $excluded) { $resolved }
    }
    return @($sources | Sort-Object -Unique)
}

function Format-CMakePaths([string[]]$Paths) {
    return (@($Paths) | ForEach-Object { '  "{0}"' -f (ConvertTo-CMakePath $_) }) -join "`n"
}

function Format-CMakeValues([string[]]$Values) {
    return (@($Values) | ForEach-Object { '  "{0}"' -f $_ }) -join "`n"
}

function Get-ProjectIncludes($SelectedProject) {
    $includes = @($SelectedProject.Includes | ForEach-Object {
        ConvertTo-CMakePath (Resolve-RepoPath $_)
    } | Where-Object { $_ -ne (ConvertTo-CMakePath (Resolve-RepoPath 'Engine/Source/Runtime/Core/Public')) })
    if ($SelectedProject.UsesFoundationMath) {
        $mathIncludeRoot = [string]$manifest.Foundation.MathIncludeRoot
        if (-not $mathIncludeRoot) {
            throw "[Generate.CMake] project '$($SelectedProject.Name)' requests foundation math, but Foundation.MathIncludeRoot is missing."
        }
        $mathGatewayIncludeRoot = [string]$manifest.Foundation.MathGatewayIncludeRoot
        if (-not $mathGatewayIncludeRoot) {
            throw "[Generate.CMake] project '$($SelectedProject.Name)' requests foundation math, but Foundation.MathGatewayIncludeRoot is missing."
        }
        $includes += @(
            ConvertTo-CMakePath (Resolve-RepoPath $mathGatewayIncludeRoot)
            ConvertTo-CMakePath (Resolve-RepoPath $mathIncludeRoot)
        )
        # On Android the pinned math header resolves through the NEON path,
        # which transitively includes ILog.h -> IOperatingSystem.h ->
        # <android_native_app_glue.h>. Any target consuming the math gateway
        # therefore needs the NDK glue headers, not only the executables that
        # already listed them.
        $includes += @('${ANDROID_NDK}/sources/android/native_app_glue')
    }
    if ($SelectedProject.UsesNativeAppGlue) {
        $includes += @('${ANDROID_NDK}/sources/android/native_app_glue')
    }
    return @($includes | Select-Object -Unique)
}

function Get-ProjectQuoteIncludes($SelectedProject) {
    $corePublic = ConvertTo-CMakePath (Resolve-RepoPath 'Engine/Source/Runtime/Core/Public')
    return @($SelectedProject.Includes | ForEach-Object {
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

$repoBuildParent = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot 'Build'))
$repoIntermediateParent = [IO.Path]::GetFullPath((Join-Path $RepositoryRoot 'Intermediate'))
Reset-GeneratedDirectory $buildRoot $repoBuildParent 'Android build root'
New-Item -ItemType Directory -Force -Path $intermediateRoot | Out-Null
Reset-GeneratedDirectory $packagingRoot $intermediateRoot 'packaging root'
Reset-GeneratedDirectory $shaderRoot $intermediateRoot 'shader root'
Reset-GeneratedDirectory $stagingRoot $intermediateRoot 'staging root'
Reset-GeneratedDirectory $gradleBuildRoot $intermediateRoot 'Gradle output root'
Assert-Descendant $generatedInputRoot $intermediateRoot 'generated input root'
New-Item -ItemType Directory -Force -Path $generatedInputRoot | Out-Null
New-Item -ItemType Directory -Force -Path $fragmentRoot | Out-Null

$foundationOverrideText = @'
#pragma once
#include "Common_3/Application/Config.h"
#ifdef ENABLE_FORGE_RELOAD_SHADER
#undef ENABLE_FORGE_RELOAD_SHADER
#endif
'@
Write-Utf8 $foundationOverrideHeader $foundationOverrideText

$scaffold = Resolve-RepoPath $manifest.Foundation.PackagingScaffold
if (-not (Test-Path -LiteralPath $scaffold -PathType Container)) {
    throw "[Generate.Gradle] foundation packaging scaffold is missing: $scaffold"
}
Remove-Item -LiteralPath $packagingRoot -Recurse -Force
Copy-Item -LiteralPath $scaffold -Destination $packagingRoot -Recurse -Force
$agdeRoot = Join-Path $packagingRoot '.agde'
if (Test-Path -LiteralPath $agdeRoot) { Remove-Item -LiteralPath $agdeRoot -Recurse -Force }

$overlayRoot = Join-Path $RepositoryRoot 'Scripts\Build\Android\Packaging\app'
Copy-Item -LiteralPath (Join-Path $overlayRoot 'build.gradle') `
    -Destination (Join-Path $packagingRoot 'app\build.gradle') -Force
$selectedGradle=Join-Path $packagingRoot 'app/build.gradle'
Write-Utf8 $selectedGradle ([IO.File]::ReadAllText($selectedGradle).Replace('com.jetengine.sandbox',$manifest.Identity.ApplicationId).Replace('JetEngineSandbox.apk',$manifest.Outputs.ApkName))
Copy-Item -LiteralPath (Join-Path $overlayRoot 'src\main\AndroidManifest.xml') `
    -Destination (Join-Path $packagingRoot 'app\src\main\AndroidManifest.xml') -Force

$topLevelGradle = Join-Path $packagingRoot 'build.gradle'
$topLevelText = Get-Content -Raw -LiteralPath $topLevelGradle
$topLevelText = $topLevelText -replace "(?m)^apply from: '\.agde/agde\.gradle'\s*\r?\n", ''
Write-Utf8 $topLevelGradle $topLevelText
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

$foundationRoot = Resolve-RepoPath 'Engine/Foundation/TheForge'
$ozzRoot = Resolve-RepoPath `
    'Engine/Foundation/TheForge/Common_3/Resources/AnimationSystem/ThirdParty/OpenSource/ozz-animation'
$agdkRoot = Resolve-RepoPath `
    'Engine/Foundation/TheForge/Common_3/OS/ThirdParty/OpenSource/agdk'
$vulkanHeaders = Resolve-RepoPath `
    'Engine/Foundation/TheForge/Common_3/Graphics/ThirdParty/OpenSource/VulkanSDK/include'
$nativeGlue = Resolve-RepoPath $manifest.Foundation.NativeAppGlueSource
$foundationSources = @{
    FoundationOzzBase = Get-VcxCompileSources $manifest.Foundation.OzzBaseProject
    FoundationOzzAnimation = Get-VcxCompileSources $manifest.Foundation.OzzAnimationProject
    FoundationOS = Get-VcxCompileSources $manifest.Foundation.OsProject @(
        '(?i)/Tools/Network/','(?i)/ReloadServer/'
    )
    FoundationRenderer = Get-VcxCompileSources $manifest.Foundation.RendererProject @(
        '(?i)/Tools/Network/','(?i)/ReloadServer/'
    )
}

$foundationIncludes = @(
    $foundationRoot,
    (Join-Path $foundationRoot 'Common_3'),
    (Join-Path $agdkRoot 'include'),
    $vulkanHeaders,
    (Join-Path $ozzRoot 'include'),
    (Join-Path $ozzRoot 'src'),
    $generatedInputRoot,
    '${ANDROID_NDK}/sources/android/native_app_glue'
)
$foundationDefinitions = @('_HAS_EXCEPTIONS=0','ANDROID_ARM_NEON')
$foundationIncludeValues = @($foundationIncludes | ForEach-Object {
    if ($_ -like '${*') { $_ } else { ConvertTo-CMakePath $_ }
})
$foundationFragment = @"
# Generated from the pinned The Forge Android project definitions. Do not edit.
set(JETENGINE_FOUNDATION_INCLUDES
$(Format-CMakeValues $foundationIncludeValues)
)
set(JETENGINE_FOUNDATION_DEFINITIONS
$(Format-CMakeValues $foundationDefinitions)
)

add_library(FoundationOzzBase STATIC
$(Format-CMakePaths $foundationSources.FoundationOzzBase)
)
target_include_directories(FoundationOzzBase PUBLIC "$(ConvertTo-CMakePath (Join-Path $ozzRoot 'include'))" PRIVATE "$(ConvertTo-CMakePath (Join-Path $ozzRoot 'src'))" "`${ANDROID_NDK}/sources/android/native_app_glue")
target_compile_features(FoundationOzzBase PUBLIC cxx_std_14)
target_compile_options(FoundationOzzBase PRIVATE -fno-exceptions -fno-rtti)

add_library(FoundationOzzAnimation STATIC
$(Format-CMakePaths $foundationSources.FoundationOzzAnimation)
)
target_include_directories(FoundationOzzAnimation PUBLIC "$(ConvertTo-CMakePath (Join-Path $ozzRoot 'include'))" PRIVATE "$(ConvertTo-CMakePath (Join-Path $ozzRoot 'src'))" "`${ANDROID_NDK}/sources/android/native_app_glue")
target_compile_features(FoundationOzzAnimation PUBLIC cxx_std_14)
target_compile_options(FoundationOzzAnimation PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(FoundationOzzAnimation PUBLIC FoundationOzzBase)

add_library(FoundationOS STATIC
$(Format-CMakePaths $foundationSources.FoundationOS)
)
target_include_directories(FoundationOS PUBLIC `${JETENGINE_FOUNDATION_INCLUDES})
target_compile_definitions(FoundationOS PRIVATE `${JETENGINE_FOUNDATION_DEFINITIONS} `${JETENGINE_CONFIGURATION_DEFINITIONS})
target_compile_features(FoundationOS PUBLIC cxx_std_14)
target_compile_options(FoundationOS PRIVATE -fno-exceptions -fno-rtti -include "$(ConvertTo-CMakePath $foundationOverrideHeader)")
target_link_libraries(FoundationOS PUBLIC FoundationOzzAnimation FoundationOzzBase android log atomic)

add_library(FoundationRenderer STATIC
$(Format-CMakePaths $foundationSources.FoundationRenderer)
)
target_include_directories(FoundationRenderer PUBLIC `${JETENGINE_FOUNDATION_INCLUDES})
target_compile_definitions(FoundationRenderer PRIVATE `${JETENGINE_FOUNDATION_DEFINITIONS} `${JETENGINE_CONFIGURATION_DEFINITIONS})
target_compile_features(FoundationRenderer PUBLIC cxx_std_14)
target_compile_options(FoundationRenderer PRIVATE -fno-exceptions -fno-rtti -include "$(ConvertTo-CMakePath $foundationOverrideHeader)")
target_link_libraries(FoundationRenderer PUBLIC FoundationOS vulkan android log atomic EGL GLESv2)
"@
Write-Utf8 (Join-Path $fragmentRoot 'FoundationTargets.cmake') $foundationFragment

$projectMap = @{}
foreach ($project in $manifest.Projects) { $projectMap[$project.Name] = $project }
$engineLines = [Collections.Generic.List[string]]::new()
$commonDefinitions = @('ANDROID_ARM_NEON','_HAS_EXCEPTIONS=0')
# ObjectRuntime (L2) sits directly above Core and below everything else, so it
# is emitted right after JetEngineCore; the order is documentation, not a CMake
# requirement -- target names resolve at generate time regardless.
foreach ($name in @($manifest.Projects | Where-Object Type -eq 'StaticLibrary' | ForEach-Object Name)) {
    $project = $projectMap[$name]
    if (-not $project) { throw "[Generate.CMake] manifest project is missing: $name" }
    $sources = @($project.Sources | Where-Object { $_ } | ForEach-Object { Resolve-RepoPath $_ })
    if ($sources.Count -eq 0) {
        # A registered module with no translation units yet: CMake rejects an
        # empty add_library, so the target appears in the graph only once its
        # first source lands. Loud, not silent, so a module emptied by mistake
        # is visible in the generation log.
        Write-Host "[Generate.CMake] registered module '$name' has no sources yet; target omitted from the CMake graph."
        continue
    }
    $includes = @(Get-ProjectIncludes $project)
    $quoteIncludes = @(Get-ProjectQuoteIncludes $project)
    [void]$engineLines.Add("add_library($name STATIC")
    [void]$engineLines.Add((Format-CMakePaths $sources))
    [void]$engineLines.Add(')')
    # The shared resolver supplies each consumer's authorized roots. Exporting
    # every library's private integration roots would defeat restricted targets.
    [void]$engineLines.Add("target_include_directories($name PRIVATE")
    [void]$engineLines.Add((Format-CMakeValues $includes))
    [void]$engineLines.Add(')')
    [void]$engineLines.Add("target_compile_features($name PUBLIC cxx_std_17)")
    [void]$engineLines.Add("target_compile_definitions($name PRIVATE`n  `${JETENGINE_CONFIGURATION_DEFINITIONS}`n$(Format-CMakeValues $commonDefinitions)`n)")
    if ($quoteIncludes.Count) {
        # Core/Public contains the approved Math.h gateway. Quote-only lookup
        # preserves project-header includes without shadowing libc++ <math.h>.
        [void]$engineLines.Add("target_compile_options($name PRIVATE`n$(Format-CMakeQuoteIncludeOptions $quoteIncludes)`n)")
    }
    if ($name -in @('ForgeBackend')) {
        [void]$engineLines.Add("target_compile_options($name PRIVATE -include `"$(ConvertTo-CMakePath $foundationOverrideHeader)`")")
    }
    if (@($project.References).Count) {
        [void]$engineLines.Add("target_link_libraries($name PRIVATE $(@($project.References) -join ' '))")
    }
    [void]$engineLines.Add('')
}

$application = $projectMap[$manifest.Target.Name]
$composition=Join-Path $intermediateRoot "ProjectSelection/$SelectedProject"
$generated=& (Join-Path $PSScriptRoot '../GenerateProjectComposition.ps1') -Platform Android -Project $SelectedProject -OutputDirectory $composition -RepositoryRoot $RepositoryRoot -CompositionProfile $CompositionProfile -IncludeOptInModels:$IncludeOptInModels -VerifyCodec:$IncludeOptInModels
$application.Includes+=@($composition.Substring($RepositoryRoot.Length+1))
$applicationSources = @($application.Sources | ForEach-Object { Resolve-RepoPath $_ }) + @($nativeGlue)
$applicationIncludes = @(Get-ProjectIncludes $application)
$applicationQuoteIncludes = @(Get-ProjectQuoteIncludes $application)
# Native test executables are emitted from the manifest rather than being
# hand-written here, so a second one can be added without touching the
# generator. The link boundary each one is allowed is declared per target: the
# global "must link only JetEngineCore" rule became AllowedReferences on the
# entry, which keeps JetEngineCoreMathTests' deliberately narrow Core-only
# boundary intact while letting a World-level suite also link World.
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
    # Filtered, not just wrapped: @($null) has Count 1 in PowerShell, so an
    # absent key would otherwise read as a one-element list and report the
    # wrong violation.
    $allowedReferences = @($executable.AllowedReferences | Where-Object { $_ })
    if ($allowedReferences.Count -eq 0) {
        throw ("[Generate.CMake] NativeExecutable '$executableName' must declare AllowedReferences; " +
               'the link boundary of a native test executable is never implicit.')
    }
    $executableReferences = @($executable.References | Where-Object { $_ })
    if ($executableReferences.Count -eq 0) {
        throw "[Generate.CMake] NativeExecutable '$executableName' declares no References."
    }
    $disallowed = @($executableReferences | Where-Object { $allowedReferences -notcontains $_ })
    if ($disallowed.Count) {
        throw ("[Generate.CMake] NativeExecutable '$executableName' may link only " +
               "$($allowedReferences -join ', '); disallowed: $($disallowed -join ', ').")
    }
    $executableSources = @($executable.Sources | ForEach-Object { Resolve-RepoPath $_ })
    if ($executableSources.Count -eq 0) {
        throw "[Generate.CMake] NativeExecutable '$executableName' declares no Sources."
    }
    $executableIncludes = @(Get-ProjectIncludes $executable)
    $executableQuoteIncludes = @(Get-ProjectQuoteIncludes $executable)
    $outputName = if ($executable.OutputName) { [string]$executable.OutputName } else { $executableName }

    [void]$nativeExecutableLines.Add(@"
# Standalone $executableName contract executable; never linked into ForgeGame or an APK.
add_executable($executableName
$(Format-CMakePaths $executableSources)
)
target_include_directories($executableName PRIVATE
$(Format-CMakeValues $executableIncludes)
  "`${ANDROID_NDK}/sources/android/native_app_glue"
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
    foreach($source in $executable.Sources){
        if($executable.SourceIncludes -and $executable.SourceIncludes.ContainsKey($source)){
            $roots=@($executable.SourceIncludes[$source]|ForEach-Object {Resolve-RepoPath $_})
            [void]$nativeExecutableLines.Add("set_property(SOURCE `"$(ConvertTo-CMakePath (Resolve-RepoPath $source))`" APPEND PROPERTY INCLUDE_DIRECTORIES`n$(Format-CMakePaths $roots)`n)")
        }
    }
}
$agdkLibraries = @(
    (Join-Path $agdkRoot 'libs\arm64-v8a_cpp_static_Release\libmemory_advice_static.a'),
    (Join-Path $agdkRoot 'libs\arm64-v8a_cpp_static_Release\libswappy_static.a'),
    (Join-Path $agdkRoot 'libs\arm64-v8a_cpp_static_Release\libpaddleboat_static.a')
)
foreach ($library in $agdkLibraries) {
    if (-not (Test-Path -LiteralPath $library -PathType Leaf)) {
        throw "[Generate.CMake] pinned AGDK library is missing: $library"
    }
}
$engineFragment = @"
# Generated JetEngine Android targets. Do not edit.
# FSL language contract: ANDROID_VULKAN
$($engineLines -join "`n")
$($nativeExecutableLines -join "`n")
add_library(ForgeGame SHARED
$(Format-CMakePaths $applicationSources)
)
target_include_directories(ForgeGame PRIVATE
$(Format-CMakeValues $applicationIncludes)
  "`${ANDROID_NDK}/sources/android/native_app_glue"
)
target_compile_options(ForgeGame PRIVATE
$(Format-CMakeQuoteIncludeOptions $applicationQuoteIncludes)
  -include "$(ConvertTo-CMakePath $foundationOverrideHeader)"
)
target_compile_features(ForgeGame PRIVATE cxx_std_17)
target_compile_definitions(ForgeGame PRIVATE JETENGINE_PROJECT_COMPOSITION=1)
target_compile_definitions(ForgeGame PRIVATE
  `${JETENGINE_CONFIGURATION_DEFINITIONS}
$(Format-CMakeValues $commonDefinitions)
)
target_link_options(ForgeGame PRIVATE
  "-Wl,-u,ANativeActivity_onCreate"
)
# Debug-only Android Vulkan present diagnostics begin
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  target_sources(ForgeBackend PRIVATE
$(Format-CMakePaths @($projectMap.ForgeBackend.DebugOnlySources | ForEach-Object { Resolve-RepoPath $_ }))
  )
  target_link_options(ForgeGame PRIVATE
    "-Wl,--wrap=SwappyVk_queuePresent"
    "-Wl,--wrap=SwappyVk_setQueueFamilyIndex"
  )
endif()
# Debug-only Android Vulkan present diagnostics end
target_link_libraries(ForgeGame PRIVATE
  $($manifest.SelectedProject.Module)
  ForgeBackend
  JetEngineRuntime
  World
  JetEngineCore
  FoundationRenderer
  FoundationOS
  FoundationOzzAnimation
  FoundationOzzBase
$(Format-CMakePaths $agdkLibraries)
  android
  log
  atomic
  vulkan
  EGL
  GLESv2
)
set_target_properties(ForgeGame PROPERTIES OUTPUT_NAME "ForgeGame")
"@
Write-Utf8 (Join-Path $fragmentRoot 'JetEngineTargets.cmake') $engineFragment

$topLevelCMake = @"
cmake_minimum_required(VERSION 3.22.1)
project(JetEngineAndroid LANGUAGES C CXX)

if(NOT ANDROID)
  message(FATAL_ERROR "JetEngine Android CMake graph requires the Android NDK toolchain.")
endif()
if(NOT CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
  message(FATAL_ERROR "JetEngine Android MVP supports only arm64-v8a.")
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

# Hash deep source directories before Windows/Ninja object paths exceed MAX_PATH.
set(CMAKE_OBJECT_PATH_MAX 250)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Bound Ninja concurrency so a clean native build cannot exhaust the Windows
# host while compiling the Foundation graph. These pools affect generated
# output only and remain independent of Gradle's worker count.
set_property(GLOBAL PROPERTY JOB_POOLS jetengine_compile=4 jetengine_link=1)
set(CMAKE_JOB_POOL_COMPILE jetengine_compile)
set(CMAKE_JOB_POOL_LINK jetengine_link)
set(ANDROID_STL "c++_shared" CACHE STRING "JetEngine Android STL" FORCE)
set(JETENGINE_FSL_LANGUAGE "ANDROID_VULKAN")

include("`${CMAKE_CURRENT_LIST_DIR}/generated/FoundationTargets.cmake")
include("`${CMAKE_CURRENT_LIST_DIR}/generated/JetEngineTargets.cmake")
"@
Write-Utf8 (Join-Path $buildRoot 'CMakeLists.txt') $topLevelCMake

Write-Host "Generated Android CMake graph beneath $buildRoot"
Write-Host "Generated Gradle externalNativeBuild workspace beneath $packagingRoot"
