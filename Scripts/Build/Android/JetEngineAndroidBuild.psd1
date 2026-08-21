@{
    SchemaVersion = 3

    Target = @{
        Name = 'JetEngineSandbox'
        Configurations = @('Debug', 'Release')
        BuildSystem = 'GradleExternalNativeBuildCMake'
        CMakeVersion = '3.22.1'
        CMakeGenerator = 'Ninja'
        NativeAbi = 'arm64-v8a'
        Renderer = 'Vulkan'
        MinimumApi = 31
        TargetApi = 31
        CompileApi = 31
        NativePlatform = 'latest'
        NdkRevision = '21.4.7075529'
    }

    Identity = @{
        ApplicationId = 'com.jetengine.sandbox'
        DebugApplicationIdSuffix = '.debug'
        ActivityClass = 'com.forge.unittest.ForgeBaseActivity'
        NativeLibraryName = 'ForgeGame'
        NativeLibraryFileName = 'libForgeGame.so'
        ApplicationEntry = 'JetEngineApp'
        ApplicationEntrySource = 'Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp'
    }

    Configurations = @{
        Debug = @{
            Optimize = $false
            Defines = @(
                'JETENGINE_DEBUG'
                'JETENGINE_ENABLE_THREAD_VALIDATION=1'
                'JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0'
                'JETENGINE_ENABLE_AUTOMATION=0'
                'JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS=1'
            )
        }
        Release = @{
            Optimize = $true
            Defines = @(
                'JETENGINE_RELEASE'
                'NDEBUG'
                'JETENGINE_ENABLE_THREAD_VALIDATION=0'
                'JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0'
                'JETENGINE_ENABLE_AUTOMATION=0'
                'JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS=0'
            )
        }
    }

    Foundation = @{
        Commit = '7443530ef7e888771f307de74b7872becfd64450'
        MathIncludeRoot = 'Engine/Foundation/TheForge'
        MathGatewayIncludeRoot = 'Engine/Source/Runtime'
        JavaMajorVersion = 17
        GradleWrapperVersion = '7.4'
        AndroidGradlePluginVersion = '7.3.0'
        JavaDependencies = @(
            'androidx.annotation:annotation:1.1.0'
            'androidx.games:games-controller:2.0.1'
        )
        PrefabEnabled = $false
        OsProject = 'Engine/Foundation/TheForge/Examples_3/Unit_Tests/Android_VS2019/Libraries/OS/OS.vcxproj'
        RendererProject = 'Engine/Foundation/TheForge/Examples_3/Unit_Tests/Android_VS2019/Libraries/Renderer/Renderer.vcxproj'
        OzzBaseProject = 'Engine/Foundation/TheForge/Common_3/Resources/AnimationSystem/ThirdParty/OpenSource/ozz-animation/AndroidVisualStudio2019/src/base/ozz_base/ozz_base.vcxproj'
        OzzAnimationProject = 'Engine/Foundation/TheForge/Common_3/Resources/AnimationSystem/ThirdParty/OpenSource/ozz-animation/AndroidVisualStudio2019/src/animation/runtime/ozz_animation/ozz_animation.vcxproj'
        AndroidProperties = 'Engine/Foundation/TheForge/Examples_3/Build_Props/VS/Android.arm64.v8a.props'
        FslScript = 'Engine/Foundation/TheForge/Common_3/Tools/ForgeShadingLanguage/fsl.py'
        FslHelper = 'Engine/Foundation/TheForge/Common_3/Tools/ForgeShadingLanguage/VS/fsl_vs_call_helper.py'
        EmbeddedPython = 'Engine/Foundation/TheForge/Tools/python-3.6.0-embed-amd64/python.exe'
        PackagingScaffold = 'Engine/Foundation/TheForge/Common_3/OS/Android/Packaging'
        ActivitySource = 'Engine/Foundation/TheForge/Common_3/OS/Android/Packaging/app/src/main/java/ForgeBaseActivity.java'
        NativeAppGlueSource = 'Engine/Foundation/TheForge/Common_3/OS/Android/android_native_app_glue.c'
        GpuDataSource = 'Engine/Foundation/TheForge/Common_3/OS/Android/android_gpu.data'
    }

    Projects = @(
        @{
            Name = 'JetEngineCore'
            Type = 'StaticLibrary'
            Sources = @('Engine/Source/Runtime/Core/Private/RuntimeDiagnostic.cpp')
            Includes = @('Engine/Source/Runtime/Core/Public')
            UsesFoundationMath = $true
        }
        @{
            # L2 Object Runtime (ADR-0011). Deliberately authored WITHOUT
            # UsesFoundationMath: the module must be physically unable to
            # include a foundation header, because the include root never
            # reaches its command line (research R8). Its only allowed edge
            # is Core (L1).
            Name = 'ObjectRuntime'
            Type = 'StaticLibrary'
            Sources = @(
                'Engine/Source/Runtime/ObjectRuntime/Private/Object.cpp'
                'Engine/Source/Runtime/ObjectRuntime/Private/ClassRegistry.cpp'
                'Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp'
            )
            Includes = @(
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/ObjectRuntime/Public'
            )
        }
        @{
            Name = 'ObjectRuntimeTests'
            Type = 'NativeExecutable'
            OutputName = 'ObjectRuntimeTests'
            # The same sources the Windows ObjectRuntimeTests target compiles,
            # so both platforms measure identical behaviour rather than two
            # separately-drifting suites.
            Sources = @(
                'Engine/Tests/TestMain.cpp'
                'Engine/Source/Runtime/ObjectRuntime/Tests/ObjectTestTypes.cpp'
                'Engine/Source/Runtime/ObjectRuntime/Tests/ObjectIdTests.cpp'
                'Engine/Source/Runtime/ObjectRuntime/Tests/ObjectLifetimeTests.cpp'
                'Engine/Source/Runtime/ObjectRuntime/Tests/ObjectRegistrationTests.cpp'
                'Engine/Source/Runtime/ObjectRuntime/Tests/ClassIdentityTests.cpp'
                'Engine/Source/Runtime/ObjectRuntime/Tests/ClassRegistryTests.cpp'
            )
            Includes = @(
                'Engine/Tests'
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/ObjectRuntime/Public'
            )
            # The L2 boundary is proven against Core plus the module itself; a
            # wider reference list would stop this being a boundary check.
            AllowedReferences = @('JetEngineCore'; 'ObjectRuntime')
            References = @('JetEngineCore'; 'ObjectRuntime')
            StableOutputKey = 'ObjectRuntimeTests'
        }
        @{
            Name = 'World'
            Type = 'StaticLibrary'
            Sources = @('Engine/Source/Runtime/World/Private/World.cpp')
            Includes = @(
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/Application/Public'
                'Engine/Source/Runtime/World/Public'
                'Engine/Source/Runtime/RenderCore/Public'
            )
            References = @('RenderCore')
            UsesFoundationMath = $true
        }
        @{
            Name = 'JetEngineRuntime'
            Type = 'StaticLibrary'
            Sources = @(
                'Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp'
                'Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp'
            )
            Includes = @(
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/ObjectRuntime/Public'
                'Engine/Source/Runtime/Application/Public'
                'Engine/Source/Runtime/GraphicsRHI/Public'
                'Engine/Source/Runtime/World/Public'
                'Engine/Source/Runtime/RenderCore/Public'
                'Engine/Source/Runtime/Renderer/Public'
                'Engine/Source/Runtime/EngineRuntime/Public'
                'Engine/Source/Runtime/EngineRuntime/Private'
            )
            References = @('JetEngineCore'; 'ObjectRuntime'; 'World'; 'RenderCore'; 'Renderer')
            UsesFoundationMath = $true
        }
        @{
            Name = 'RenderCore'
            Type = 'StaticLibrary'
            Sources = @(
                'Engine/Source/Runtime/RenderCore/Private/RenderSceneBuilder.cpp'
                'Engine/Source/Runtime/RenderCore/Private/ViewMatrices.cpp'
            )
            Includes = @(
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/RenderCore/Public'
            )
            UsesFoundationMath = $true
        }
        @{
            Name = 'Renderer'
            Type = 'StaticLibrary'
            Sources = @(
                'Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp'
            )
            References = @('RenderCore')
            Includes = @(
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/GraphicsRHI/Public'
                'Engine/Source/Runtime/RenderCore/Public'
                'Engine/Source/Runtime/Renderer/Public'
                'Engine/Source/Runtime/Renderer/Private'
            )
            UsesFoundationMath = $true
        }
        @{
            Name = 'ForgeBackend'
            Type = 'StaticLibrary'
            Sources = @(
                'Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp'
                'Engine/Source/Runtime/ForgeBackend/Private/ForgeCommandList.cpp'
                'Engine/Source/Runtime/ForgeBackend/Private/ForgeResourceRegistry.cpp'
            )
            DebugOnlySources = @(
                'Engine/Source/Runtime/ForgeBackend/Private/AndroidVulkanPresentDiagnostics.cpp'
            )
            Includes = @(
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/GraphicsRHI/Public'
                'Engine/Source/Runtime/ForgeBackend/Public'
                'Engine/Source/Runtime/ForgeBackend/Private'
                'Engine/Foundation/TheForge'
            )
            References = @('JetEngineCore'; 'FoundationRenderer'; 'FoundationOS')
        }
        @{
            Name = 'JetEngineCoreMathTests'
            Type = 'NativeExecutable'
            OutputName = 'JetEngineCoreMathTests'
            Sources = @(
                'Engine/Tests/TestMain.cpp'
                'Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp'
                'Engine/Source/Runtime/Core/Tests/ForgeMathConventionTests.cpp'
            )
            Includes = @(
                'Engine/Tests'
                'Engine/Source/Runtime/Core/Public'
            )
            # The Core math contract is deliberately proven against Core alone:
            # this target must never grow a second engine dependency, or it
            # stops being a boundary check. Enforced by the generator.
            AllowedReferences = @('JetEngineCore')
            References = @('JetEngineCore')
            StableOutputKey = 'CoreMathTests'
            UsesFoundationMath = $true
        }
        @{
            Name = 'JetEngineWorldTests'
            Type = 'NativeExecutable'
            OutputName = 'JetEngineWorldTests'
            # The same sources the Windows WorldTests target compiles, so
            # the two platforms measure identical behaviour rather than two
            # separately-drifting suites (research R11, SC-002).
            Sources = @(
                'Engine/Tests/TestMain.cpp'
                'Engine/Source/Runtime/World/Tests/WorldLifetimeTests.cpp'
                'Engine/Source/Runtime/World/Tests/EntityIdTests.cpp'
                'Engine/Source/Runtime/World/Tests/EntityLifetimeTests.cpp'
                'Engine/Source/Runtime/World/Tests/EntityTransformTests.cpp'
                'Engine/Source/Runtime/World/Tests/EntityHierarchyTests.cpp'
                'Engine/Source/Runtime/World/Tests/ExtractRenderSceneTests.cpp'
            )
            Includes = @(
                'Engine/Tests'
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/Application/Public'
                'Engine/Source/Runtime/World/Public'
                'Engine/Source/Runtime/RenderCore/Public'
            )
            AllowedReferences = @('JetEngineCore'; 'World'; 'RenderCore')
            References = @('JetEngineCore'; 'World'; 'RenderCore')
            StableOutputKey = 'WorldTests'
            UsesFoundationMath = $true
        }
        @{
            Name = 'RenderCoreTests'
            Type = 'NativeExecutable'
            OutputName = 'RenderCoreTests'
            # The same test sources the Windows RenderCoreTests target
            # compiles, so both instruction sets measure identical behaviour
            # -- this is the SSE/NEON parity suite for the view maths.
            Sources = @(
                'Engine/Tests/TestMain.cpp'
                'Engine/Source/Runtime/RenderCore/Tests/RenderSceneBuilderTests.cpp'
                'Engine/Source/Runtime/RenderCore/Tests/ViewMatrixConventionTests.cpp'
            )
            Includes = @(
                'Engine/Tests'
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/RenderCore/Public'
            )
            # The snapshot vocabulary is proven against Core alone plus its own
            # module; a wider reference list would stop this being a boundary
            # check. Enforced by the generator.
            AllowedReferences = @('JetEngineCore'; 'RenderCore')
            References = @('JetEngineCore'; 'RenderCore')
            StableOutputKey = 'RenderCoreTests'
            UsesFoundationMath = $true
        }
        @{
            Name = 'RendererTests'
            Type = 'NativeExecutable'
            OutputName = 'RendererTests'
            # The same test sources the Windows RendererTests target compiles.
            Sources = @(
                'Engine/Tests/TestMain.cpp'
                'Engine/Source/Runtime/Renderer/Tests/SceneRendererTests.cpp'
            )
            Includes = @(
                'Engine/Tests'
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/GraphicsRHI/Public'
                'Engine/Source/Runtime/RenderCore/Public'
                'Engine/Source/Runtime/Renderer/Public'
            )
            AllowedReferences = @('JetEngineCore'; 'RenderCore'; 'Renderer')
            References = @('JetEngineCore'; 'RenderCore'; 'Renderer')
            StableOutputKey = 'RendererTests'
            UsesFoundationMath = $true
        }
        @{
            Name = 'Sandbox'
            Type = 'StaticLibrary'
            Sources = @(
                'Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp'
            )
            Includes = @(
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/ObjectRuntime/Public'
                'Engine/Source/Runtime/Application/Public'
                'Engine/Source/Runtime/World/Public'
                'Engine/Source/Runtime/EngineRuntime/Public'
                'Projects/Sandbox/Source/Sandbox/Public'
                'Projects/Sandbox/Source/Sandbox/Private'
            )
            References = @('JetEngineCore'; 'ObjectRuntime'; 'World'; 'JetEngineRuntime')
            UsesFoundationMath = $true
        }
        @{
            Name = 'JetEngineSandbox'
            Type = 'Application'
            Sources = @(
                'Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp'
                'Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.cpp'
            )
            ExcludedSources = @(
                'Engine/Source/Programs/Launcher/Private/FoundationHost/FoundationGuidCompatibility.cpp'
            )
            Includes = @(
                'Engine/Source/Runtime/Core/Public'
                'Engine/Source/Runtime/ObjectRuntime/Public'
                'Engine/Source/Runtime/Application/Public'
                'Engine/Source/Runtime/GraphicsRHI/Public'
                'Engine/Source/Runtime/World/Public'
                'Engine/Source/Runtime/EngineRuntime/Public'
                'Engine/Source/Runtime/ForgeBackend/Public'
                'Projects/Sandbox/Source/Sandbox/Public'
                'Engine/Source/Programs/Launcher/Private'
                'Engine/Source/Programs/Launcher/Private/FoundationHost'
                'Engine/Foundation/TheForge'
            )
            References = @(
                'JetEngineCore'
                'ObjectRuntime'
                'World'
                'JetEngineRuntime'
                'ForgeBackend'
                'Sandbox'
                'FoundationRenderer'
                'FoundationOS'
            )
            UsesFoundationMath = $true
        }
    )

    Shaders = @{
        Language = 'ANDROID_VULKAN'
        SourceRoot = 'Projects/Sandbox/Content/Shaders/Triangle'
        Sources = @(
            'Projects/Sandbox/Content/Shaders/Triangle/Triangle.vert.fsl'
            'Projects/Sandbox/Content/Shaders/Triangle/Triangle.frag.fsl'
            'Projects/Sandbox/Content/Shaders/Triangle/Triangle.srt.h'
            'Projects/Sandbox/Content/Shaders/Triangle/shaders.list'
        )
        RequiredStages = @('Vertex'; 'Fragment')
    }

    Outputs = @{
        BuildRoot = 'Build/Android'
        TopLevelCMake = 'Build/Android/CMakeLists.txt'
        CMakeFragmentRoot = 'Build/Android/generated'
        IntermediateRoot = 'Intermediate/Android'
        PackagingRoot = 'Intermediate/Android/Packaging'
        ShaderOutputRoot = 'Intermediate/Android/CompiledShaders'
        StagingRoot = 'Intermediate/Android/Staging'
        BinaryRoot = 'Binaries/Android/arm64-v8a'
        ApkName = 'JetEngineSandbox.apk'
        CoreMathTests = @{
            Debug = 'Binaries/Android/arm64-v8a/Debug/JetEngineCoreMathTests'
            Release = 'Binaries/Android/arm64-v8a/Release/JetEngineCoreMathTests'
        }
        ObjectRuntimeTests = @{
            Debug = 'Binaries/Android/arm64-v8a/Debug/ObjectRuntimeTests'
            Release = 'Binaries/Android/arm64-v8a/Release/ObjectRuntimeTests'
        }
        WorldTests = @{
            Debug = 'Binaries/Android/arm64-v8a/Debug/JetEngineWorldTests'
            Release = 'Binaries/Android/arm64-v8a/Release/JetEngineWorldTests'
        }
        RenderCoreTests = @{
            Debug = 'Binaries/Android/arm64-v8a/Debug/RenderCoreTests'
            Release = 'Binaries/Android/arm64-v8a/Release/RenderCoreTests'
        }
        RendererTests = @{
            Debug = 'Binaries/Android/arm64-v8a/Debug/RendererTests'
            Release = 'Binaries/Android/arm64-v8a/Release/RendererTests'
        }
        Apks = @{
            Debug = 'Binaries/Android/arm64-v8a/Debug/JetEngineSandbox.apk'
            Release = 'Binaries/Android/arm64-v8a/Release/JetEngineSandbox.apk'
        }
    }
}
