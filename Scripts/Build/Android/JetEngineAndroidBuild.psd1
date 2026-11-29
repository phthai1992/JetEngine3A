# Android native toolchain and packaging overlay; resolve through the shared loader.
@{
    'Catalog' = 'Scripts/Build/JetEngineModules.psd1'
    'CatalogSchemaVersion' = 1
    'Configurations' = @{
        'Debug' = @{
            'Defines' = @(
                'JETENGINE_DEBUG'
                'JETENGINE_ENABLE_THREAD_VALIDATION=1'
                'JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0'
                'JETENGINE_ENABLE_AUTOMATION=0'
                'JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS=1'
            )
            'Optimize' = $false
        }
        'Release' = @{
            'Defines' = @(
                'JETENGINE_RELEASE'
                'NDEBUG'
                'JETENGINE_ENABLE_THREAD_VALIDATION=0'
                'JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0'
                'JETENGINE_ENABLE_AUTOMATION=0'
                'JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS=0'
            )
            'Optimize' = $true
        }
    }
    'Foundation' = @{
        'AndroidGradlePluginVersion' = '7.3.0'
        'GradleWrapperVersion' = '7.4'
        'JavaMajorVersion' = 17
        'PackagingScaffold' = 'Scripts/Build/Android/Packaging'
        'PinManifest' = 'Engine/Foundation/Revisions/filament.psd1'
        'PrefabEnabled' = $false
    }
    'Identity' = @{
        'ActivityClass' = 'android.app.NativeActivity'
        'ApplicationEntry' = 'LauncherApp'
        'ApplicationEntrySource' = 'Engine/Source/Programs/Launcher/Private/LauncherApp.cpp'
        'ApplicationId' = 'com.jetengine.sandbox'
        'DebugApplicationIdSuffix' = '.debug'
        'NativeLibraryFileName' = 'libJetEngine.so'
        'NativeLibraryName' = 'JetEngine'
    }
    'Outputs' = @{
        'SandboxLevelEntryTests' = @{ Debug = 'Binaries/Android/arm64-v8a/Debug/SandboxLevelEntryTests'; Release = 'Binaries/Android/arm64-v8a/Release/SandboxLevelEntryTests' }
        'ContentValidationLevelEntryTests' = @{ Debug = 'Binaries/Android/arm64-v8a/Debug/ContentValidationLevelEntryTests'; Release = 'Binaries/Android/arm64-v8a/Release/ContentValidationLevelEntryTests' }
        'SceneFrameworkTests' = @{ Debug = 'Binaries/Android/arm64-v8a/Debug/SceneFrameworkTests'; Release = 'Binaries/Android/arm64-v8a/Release/SceneFrameworkTests' }
        'SandboxLevelPrototypeTests' = @{ Debug = 'Binaries/Android/arm64-v8a/Debug/SandboxLevelPrototypeTests'; Release = 'Binaries/Android/arm64-v8a/Release/SandboxLevelPrototypeTests' }
        'ContentValidationLevelPrototypeTests' = @{ Debug = 'Binaries/Android/arm64-v8a/Debug/ContentValidationLevelPrototypeTests'; Release = 'Binaries/Android/arm64-v8a/Release/ContentValidationLevelPrototypeTests' }
        'GameFrameworkTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/GameFrameworkTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/GameFrameworkTests'
        }
        'GameFrameworkPublicContractCompile' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/GameFrameworkPublicContractCompile'
            'Release' = 'Binaries/Android/arm64-v8a/Release/GameFrameworkPublicContractCompile'
        }
        'WorldScaleBenchmark' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/WorldScaleBenchmark'
            'Release' = 'Binaries/Android/arm64-v8a/Release/WorldScaleBenchmark'
        }
        'ApkName' = 'JetEngineSandbox.apk'
        'Apks' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk'
            'Release' = 'Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk'
        }
        'AssetFormatTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/AssetFormatTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/AssetFormatTests'
        }
        'BinaryRoot' = 'Binaries/Android/arm64-v8a'
        'BuildRoot' = 'Build/Android'
        'CMakeFragmentRoot' = 'Build/Android/generated'
        'CoreMathTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/JetEngineCoreMathTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/JetEngineCoreMathTests'
        }
        'LauncherTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/LauncherTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/LauncherTests'
        }
        'HeadlessHostTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/HeadlessHostTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/HeadlessHostTests'
        }
        'IntermediateRoot' = 'Intermediate/Android'
        'JetEngineRuntimeTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/JetEngineRuntimeTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/JetEngineRuntimeTests'
        }
        'JetEngineTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/JetEngineTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/JetEngineTests'
        }
        'ObjectRuntimeTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/ObjectRuntimeTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/ObjectRuntimeTests'
        }
        'PlatformTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/PlatformTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/PlatformTests'
        }
        'FilamentBackendTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/FilamentBackendTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/FilamentBackendTests'
        }
        'MaterialOutputRoot' = 'Intermediate/Android/CompiledMaterials'
        'PackagingRoot' = 'Intermediate/Android/Packaging'
        'RenderCoreTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/RenderCoreTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/RenderCoreTests'
        }
        'RendererTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/RendererTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/RendererTests'
        }
        'SandboxPublicContractCompile' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/SandboxPublicContractCompile'
            'Release' = 'Binaries/Android/arm64-v8a/Release/SandboxPublicContractCompile'
        }
        'StagingRoot' = 'Intermediate/Android/Staging'
        'TopLevelCMake' = 'Build/Android/CMakeLists.txt'
        'WorldTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/JetEngineWorldTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/JetEngineWorldTests'
        }
    }
    'SchemaVersion' = 3
    'SystemLibraries' = @(
        'vulkan'
        'android'
        'log'
    )
    'Target' = @{
        'BuildSystem' = 'GradleExternalNativeBuildCMake'
        'CMakeGenerator' = 'Ninja'
        'CMakeVersion' = '3.22.1'
        'CompileApi' = 31
        'Configurations' = @(
            'Debug'
            'Release'
        )
        'MinimumApi' = 31
        'Name' = 'JetEngineSandbox'
        'NativeAbi' = 'arm64-v8a'
        'NativePlatform' = 'android-31'
        'NdkRevision' = '27.0.12077973'
        'Renderer' = 'Vulkan'
        'TargetApi' = 31
    }
}
