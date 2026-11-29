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
                'ENABLE_GRAPHICS_RUNTIME_CHECK'
            )
            'Optimize' = $true
        }
    }
    'Foundation' = @{
        'ActivitySource' = 'Engine/Foundation/TheForge/Common_3/OS/Android/Packaging/app/src/main/java/ForgeBaseActivity.java'
        'AndroidGradlePluginVersion' = '7.3.0'
        'AndroidProperties' = 'Engine/Foundation/TheForge/Examples_3/Build_Props/VS/Android.arm64.v8a.props'
        'Commit' = '7443530ef7e888771f307de74b7872becfd64450'
        'EmbeddedPython' = 'Engine/Foundation/TheForge/Tools/python-3.6.0-embed-amd64/python.exe'
        'FslHelper' = 'Engine/Foundation/TheForge/Common_3/Tools/ForgeShadingLanguage/VS/fsl_vs_call_helper.py'
        'FslScript' = 'Engine/Foundation/TheForge/Common_3/Tools/ForgeShadingLanguage/fsl.py'
        'GpuDataSource' = 'Engine/Foundation/TheForge/Common_3/OS/Android/android_gpu.data'
        'GradleWrapperVersion' = '7.4'
        'JavaDependencies' = @(
            'androidx.annotation:annotation:1.1.0'
            'androidx.games:games-controller:2.0.1'
        )
        'JavaMajorVersion' = 17
        'NativeAppGlueSource' = 'Engine/Foundation/TheForge/Common_3/OS/Android/android_native_app_glue.c'
        'OsProject' = 'Engine/Foundation/TheForge/Examples_3/Unit_Tests/Android_VS2019/Libraries/OS/OS.vcxproj'
        'OzzAnimationProject' = 'Engine/Foundation/TheForge/Common_3/Resources/AnimationSystem/ThirdParty/OpenSource/ozz-animation/AndroidVisualStudio2019/src/animation/runtime/ozz_animation/ozz_animation.vcxproj'
        'OzzBaseProject' = 'Engine/Foundation/TheForge/Common_3/Resources/AnimationSystem/ThirdParty/OpenSource/ozz-animation/AndroidVisualStudio2019/src/base/ozz_base/ozz_base.vcxproj'
        'PackagingScaffold' = 'Engine/Foundation/TheForge/Common_3/OS/Android/Packaging'
        'PrefabEnabled' = $false
        'RendererProject' = 'Engine/Foundation/TheForge/Examples_3/Unit_Tests/Android_VS2019/Libraries/Renderer/Renderer.vcxproj'
    }
    'Identity' = @{
        'ActivityClass' = 'com.forge.unittest.ForgeBaseActivity'
        'ApplicationEntry' = 'JetEngineApp'
        'ApplicationEntrySource' = 'Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp'
        'ApplicationId' = 'com.jetengine.sandbox'
        'DebugApplicationIdSuffix' = '.debug'
        'NativeLibraryFileName' = 'libForgeGame.so'
        'NativeLibraryName' = 'ForgeGame'
    }
    'Outputs' = @{
        'SandboxLevelEntryTests'=@{Debug='Binaries/Android/arm64-v8a/Debug/SandboxLevelEntryTests';Release='Binaries/Android/arm64-v8a/Release/SandboxLevelEntryTests'}
        'ContentValidationLevelEntryTests'=@{Debug='Binaries/Android/arm64-v8a/Debug/ContentValidationLevelEntryTests';Release='Binaries/Android/arm64-v8a/Release/ContentValidationLevelEntryTests'}
        'SceneFrameworkTests'=@{Debug='Binaries/Android/arm64-v8a/Debug/SceneFrameworkTests';Release='Binaries/Android/arm64-v8a/Release/SceneFrameworkTests'}
        'SandboxLevelPrototypeTests' = @{Debug='Binaries/Android/arm64-v8a/Debug/SandboxLevelPrototypeTests';Release='Binaries/Android/arm64-v8a/Release/SandboxLevelPrototypeTests'}
        'ContentValidationLevelPrototypeTests' = @{Debug='Binaries/Android/arm64-v8a/Debug/ContentValidationLevelPrototypeTests';Release='Binaries/Android/arm64-v8a/Release/ContentValidationLevelPrototypeTests'}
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
        'ForgeRetirementTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/ForgeRetirementTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/ForgeRetirementTests'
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
        'ForgeGpuBudgetProbe' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/ForgeGpuBudgetProbe'
            'Release' = 'Binaries/Android/arm64-v8a/Release/ForgeGpuBudgetProbe'
        }
        'FoundationHostTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/FoundationHostTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/FoundationHostTests'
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
        'ShaderOutputRoot' = 'Intermediate/Android/CompiledShaders'
        'StagingRoot' = 'Intermediate/Android/Staging'
        'TopLevelCMake' = 'Build/Android/CMakeLists.txt'
        'WorldTests' = @{
            'Debug' = 'Binaries/Android/arm64-v8a/Debug/JetEngineWorldTests'
            'Release' = 'Binaries/Android/arm64-v8a/Release/JetEngineWorldTests'
        }
    }
    'SchemaVersion' = 3
    'Shaders' = @{
        'Language' = 'ANDROID_VULKAN'
        'RequiredStages' = @(
            'Vertex'
            'Fragment'
        )
        'SourceRoot' = 'Engine/Content/Shaders/Unlit'
        'Sources' = @(
            'Engine/Content/Shaders/Unlit/UnlitColor.vert.fsl'
            'Engine/Content/Shaders/Unlit/UnlitColor.frag.fsl'
            'Engine/Content/Shaders/Unlit/UnlitTextured.vert.fsl'
            'Engine/Content/Shaders/Unlit/UnlitTextured.frag.fsl'
            'Engine/Content/Shaders/Unlit/Unlit.srt.h'
            'Engine/Content/Shaders/Unlit/shaders.list'
        )
    }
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
        'NativePlatform' = 'latest'
        'NdkRevision' = '21.4.7075529'
        'Renderer' = 'Vulkan'
        'TargetApi' = 31
    }
}
