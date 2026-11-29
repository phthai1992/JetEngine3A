# Shared authored ownership and native target catalog. ADR-0017; schema 1.
@{
    # Host-only parser input; never a module public dependency/include root.
    HostCapabilities=@{
        TomlPlusPlus=@{
            Root='Framework/ThirdParty/tomlplusplus/v3.4.0';IncludeRoot='Framework/ThirdParty/tomlplusplus/v3.4.0/include'
            Header='Framework/ThirdParty/tomlplusplus/v3.4.0/include/toml++/toml.hpp';License='Framework/ThirdParty/tomlplusplus/v3.4.0/LICENSE'
            Version='3.4.0';Revision='30172438cee64926dc41fdd9c11fb3ba5b2ba9de'
            HeaderSha256='6B5172AD4DD6519AEC67B919181FA7A38A2234131E5B2AFA232DFE444819783E'
            LicenseSha256='529BC3900A9571E49DB285B0DF432397E70B881CC3BF48DE6667AE74FF4B06D8'
            Defines=@('TOML_ENABLE_UNRELEASED_FEATURES=0','TOML_EXCEPTIONS=0','TOML_HEADER_ONLY=1')
        }
    }
    'ExpectedNativeSuites' = @{
        'Android' = @(
            'SandboxLevelEntryTests'
            'ContentValidationLevelEntryTests'
            'SceneFrameworkTests'
            'SandboxLevelPrototypeTests'
            'ContentValidationLevelPrototypeTests'
            'GameFrameworkTests'
            'GameFrameworkPublicContractCompile'
            'ObjectRuntimeTests'
            'JetEngineCoreMathTests'
            'JetEngineWorldTests'
            'RenderCoreTests'
            'RendererTests'
            'FoundationHostTests'
            'JetEngineRuntimeTests'
            'HeadlessHostTests'
            'JetEngineTests'
            'SandboxPublicContractCompile'
            'AssetFormatTests'
            'ForgeRetirementTests'
            'PlatformTests'
            'FilamentBackendTests'
        )
        'Windows' = @(
            'SandboxLevelEntryTests'
            'ContentValidationLevelEntryTests'
            'SandboxLevelEntryHost'
            'ContentValidationLevelEntryHost'
            'SceneFrameworkTests'
            'WorldLevelToolTests'
            'SandboxLevelStreamingContentCheck'
            'ContentValidationLevelStreamingContentCheck'
            'SandboxLevelPrototypeTests'
            'ContentValidationLevelPrototypeTests'
            'SandboxWorldLevelPrototypeHost'
            'ContentValidationWorldLevelPrototypeHost'
            'GameFrameworkTests'
            'GameFrameworkPublicContractCompile'
            'ObjectRuntimeTests'
            'JetEngineTests'
            'JetEngineRuntimeTests'
            'RenderCoreTests'
            'RendererTests'
            'WorldTests'
            'HeadlessHostTests'
            'ForgeBackendTests'
            'FoundationHostTests'
            'SandboxPublicContractCompile'
            'AssetFormatTests'
            'ForgeRetirementTests'
            'PlatformTests'
            'FilamentBackendTests'
        )
    }
    'ExpectedTargets' = @{
        'Android' = @(
            'SandboxLevelEntryTests'
            'ContentValidationLevelEntryTests'
            'SceneFrameworkTests'
            'SceneFramework'
            'SandboxLevelPrototypeTests'
            'ContentValidationLevelPrototypeTests'
            'GameFramework'
            'GameFrameworkTests'
            'GameFrameworkPublicContractCompile'
            'WorldScaleBenchmark'
            'JetEngineCore'
            'ObjectRuntime'
            'ObjectRuntimeTests'
            'World'
            'JetEngineRuntime'
            'RenderCore'
            'Renderer'
            'ForgeBackend'
            'JetEngineCoreMathTests'
            'JetEngineWorldTests'
            'RenderCoreTests'
            'RendererTests'
            'Sandbox'
            'JetEngineSandbox'
            'FoundationHostTests'
            'JetEngineRuntimeTests'
            'HeadlessHostTests'
            'JetEngineTests'
            'SandboxPublicContractCompile'
            'Asset'
            'AssetFormatTests'
            'ForgeRetirementTests'
            'ForgeGpuBudgetProbe'
            'ContentValidation'
            'JetEngineContentValidation'
            'Platform'
            'PlatformTests'
            'FilamentBackend'
            'FilamentBackendTests'
        )
        'Windows' = @(
            'SandboxLevelEntryTests'
            'ContentValidationLevelEntryTests'
            'SandboxLevelEntryHost'
            'ContentValidationLevelEntryHost'
            'WorldLevelTool'
            'SceneFrameworkTests'
            'SceneFramework'
            'WorldLevelToolTests'
            'SandboxLevelStreamingContentCheck'
            'ContentValidationLevelStreamingContentCheck'
            'SandboxLevelPrototypeTests'
            'ContentValidationLevelPrototypeTests'
            'SandboxWorldLevelPrototypeHost'
            'ContentValidationWorldLevelPrototypeHost'
            'GameFramework'
            'GameFrameworkTests'
            'GameFrameworkPublicContractCompile'
            'WorldScaleBenchmark'
            'AssetCooker'
            'JetEngineCore'
            'ObjectRuntime'
            'ObjectRuntimeTests'
            'World'
            'JetEngineRuntime'
            'RenderCore'
            'Renderer'
            'ForgeBackend'
            'Sandbox'
            'JetEngineSandbox'
            'JetEngineTests'
            'JetEngineRuntimeTests'
            'RenderCoreTests'
            'RendererTests'
            'WorldTests'
            'HeadlessHostTests'
            'ForgeBackendTests'
            'FoundationHostTests'
            'SandboxPublicContractCompile'
            'Asset'
            'AssetFormatTests'
            'ForgeRetirementTests'
            'ContentValidation'
            'JetEngineContentValidation'
            'Platform'
            'PlatformTests'
            'FilamentBackend'
            'FilamentBackendTests'
        )
    }
    'Modules' = @(
        @{
            Name='SceneFramework';Root='Framework/Source/SceneFramework';Platforms=@('Windows','Android')
            Capabilities=@();PublicRoots=@('Framework/Source/SceneFramework/Public');PrivateRoots=@('Framework/Source/SceneFramework/Private')
            PublicDependencies=@('Core','Asset','GameFramework');PrivateDependencies=@('World','EngineRuntime','RenderCore')
        }
        @{
            Name='WorldLevelTool';Root='Framework/Source/Programs/WorldLevelTool';Platforms=@('Windows')
            Capabilities=@();PublicRoots=@();PrivateRoots=@('Framework/Source/Programs/WorldLevelTool/Private')
            PublicDependencies=@();PrivateDependencies=@('SceneFramework','Asset','Core')
        }
        @{
            Name='GameFramework'; Root='Framework/Source/GameFramework'; Platforms=@('Windows','Android')
            Capabilities=@()
            PublicRoots=@('Framework/Source/GameFramework/Public')
            PrivateRoots=@('Framework/Source/GameFramework/Private')
            PublicDependencies=@('Core','Application','ObjectRuntime','Asset')
            PrivateDependencies=@('World','RenderCore','EngineRuntime')
        }
        @{
            Name='AssetCooker';Root='Engine/Source/Programs/AssetCooker';Platforms=@('Windows')
            Capabilities=@();PublicRoots=@();PrivateRoots=@('Engine/Source/Programs/AssetCooker/Private')
            PublicDependencies=@();PrivateDependencies=@('Asset','Core')
        }

        @{
            'Capabilities' = @(
            )
            'Name' = 'Core'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/Core/Private'
            )
            'PublicDependencies' = @()
            'PublicRoots' = @(
                'Engine/Source/Runtime/Core/Public'
            )
            'Root' = 'Engine/Source/Runtime/Core'
        }
        @{
            'Capabilities' = @()
            'Name' = 'Application'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/Application/Private'
            )
            'PublicDependencies' = @(
                'Core'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/Application/Public'
            )
            'Root' = 'Engine/Source/Runtime/Application'
        }
        @{
            'Capabilities' = @()
            'Name' = 'Platform'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/Platform/Private'
                'Engine/Source/Runtime/Platform/Private/Windows'
                'Engine/Source/Runtime/Platform/Private/Android'
            )
            'PublicDependencies' = @(
                'Core'
                'Application'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/Platform/Public'
            )
            'Root' = 'Engine/Source/Runtime/Platform'
        }
        @{
            'Capabilities' = @()
            'Name' = 'ObjectRuntime'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/ObjectRuntime/Private'
            )
            'PublicDependencies' = @(
                'Core'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/ObjectRuntime/Public'
            )
            'Root' = 'Engine/Source/Runtime/ObjectRuntime'
        }
        @{
            'Capabilities' = @()
            'Name' = 'GraphicsRHI'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/GraphicsRHI/Private'
            )
            'PublicDependencies' = @(
                'Core'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/GraphicsRHI/Public'
            )
            'Root' = 'Engine/Source/Runtime/GraphicsRHI'
        }
        @{
            'Capabilities' = @()
            'Name' = 'RenderBackend'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/RenderBackend/Private'
            )
            'PublicDependencies' = @(
                'Core'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/RenderBackend/Public'
            )
            'Root' = 'Engine/Source/Runtime/RenderBackend'
        }
        @{
            'Capabilities' = @(
                'FoundationBackend'
            )
            'Name' = 'FilamentBackend'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/FilamentBackend/Private'
            )
            'PublicDependencies' = @(
                'Core'
                'RenderBackend'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/FilamentBackend/Public'
            )
            'Root' = 'Engine/Source/Runtime/FilamentBackend'
        }
        @{
            'Capabilities' = @(
            )
            'Name' = 'RenderCore'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/RenderCore/Private'
            )
            'PublicDependencies' = @(
                'Core'
                'Asset'
                'RenderBackend'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/RenderCore/Public'
            )
            'Root' = 'Engine/Source/Runtime/RenderCore'
        }
        @{
            'Capabilities' = @(
            )
            'Name' = 'World'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/World/Private'
            )
            'PublicDependencies' = @(
                'Core'
                'Application'
                'RenderCore'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/World/Public'
            )
            'Root' = 'Engine/Source/Runtime/World'
        }
        @{
            'Capabilities' = @(
            )
            'Name' = 'Renderer'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/Renderer/Private'
            )
            'PublicDependencies' = @(
                'Core'
                'RenderBackend'
                'RenderCore'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/Renderer/Public'
            )
            'Root' = 'Engine/Source/Runtime/Renderer'
        }
        @{
            'Capabilities' = @(
                'FoundationBackend'
            )
            'Name' = 'ForgeBackend'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/ForgeBackend/Private'
            )
            'PublicDependencies' = @(
                'Core'
                'GraphicsRHI'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/ForgeBackend/Public'
            )
            'Root' = 'Engine/Source/Runtime/ForgeBackend'
        }
        @{
            'Capabilities' = @(
            )
            'Name' = 'EngineRuntime'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/EngineRuntime/Private'
            )
            'PublicDependencies' = @(
                'Core'
                'Application'
                'ObjectRuntime'
                'World'
                'RenderBackend'
                'RenderCore'
                'Renderer'
                'Asset'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/EngineRuntime/Public'
            )
            'Root' = 'Engine/Source/Runtime/EngineRuntime'
        }
        @{
            'Capabilities' = @(
            )
            'Name' = 'Sandbox'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @('SceneFramework','RenderCore')
            'PrivateRoots' = @(
                'Projects/Sandbox/Source/Sandbox/Private'
            )
            'PublicDependencies' = @(
                'Core'
                'Application'
                'ObjectRuntime'
                'World'
                'EngineRuntime'
                'Asset'
                'GameFramework'
            )
            'PublicRoots' = @(
                'Projects/Sandbox/Source/Sandbox/Public'
            )
            'Root' = 'Projects/Sandbox'
        }
        @{
            'Capabilities' = @(
                'FoundationHost'
            )
            'GeneratedIncludes' = @(
                'JetEngineProjectSelection.h'
            )
            'GeneratedRoots' = @(
                'Intermediate/Windows/ProjectSelection'
                'Intermediate/Android/ProjectSelection'
            )
            'Name' = 'Launcher'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Programs/Launcher/Private'
                'Engine/Source/Programs/Launcher/Private/FoundationHost'
            )
            'PublicDependencies' = @(
                'Core'
                'Application'
                'ObjectRuntime'
                'World'
                'GraphicsRHI'
                'RenderBackend'
                'EngineRuntime'
                'ForgeBackend'
                'FilamentBackend'
                'Sandbox'
                'Asset'
                'ContentValidation'
            )
            'PublicRoots' = @(
                'Engine/Source/Programs/Launcher/Public'
            )
            'Root' = 'Engine/Source/Programs/Launcher'
        }
        @{
            'Capabilities' = @()
            'Name' = 'TestSupport'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @()
            'PublicDependencies' = @(
                'Core'
                'Application'
                'ObjectRuntime'
                'World'
                'GraphicsRHI'
                'RenderBackend'
                'EngineRuntime'
                'Asset'
            )
            'PublicRoots' = @(
                'Engine/Tests'
            )
            'Root' = 'Engine/Tests'
        }
        @{
            'Capabilities' = @()
            'Name' = 'Asset'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @()
            'PrivateRoots' = @(
                'Engine/Source/Runtime/Asset/Private'
            )
            'PublicDependencies' = @(
                'Core'
            )
            'PublicRoots' = @(
                'Engine/Source/Runtime/Asset/Public'
            )
            'Root' = 'Engine/Source/Runtime/Asset'
        }
        @{
            'Capabilities' = @(
            )
            'Name' = 'ContentValidation'
            'Platforms' = @(
                'Windows'
                'Android'
            )
            'PrivateDependencies' = @('SceneFramework','RenderCore')
            'PrivateRoots' = @(
                'Projects/ContentValidation/Source/ContentValidation/Private'
            )
            'PublicDependencies' = @(
                'Core'
                'Application'
                'ObjectRuntime'
                'World'
                'EngineRuntime'
                'Asset'
                'GameFramework'
            )
            'PublicRoots' = @(
                'Projects/ContentValidation/Source/ContentValidation/Public'
            )
            'Root' = 'Projects/ContentValidation'
        }
    )
    'SchemaVersion' = 1
    'Targets' = @(
        @{
            Name='SandboxLevelEntryHost';Owner='Sandbox';Platforms=@('Windows')
            Common=@{Type='Application';ValidationRole='HostTool';OutputName='SandboxLevelEntryHost';Includes=@('Framework/Source/SceneFramework/Public');References=@('Sandbox','SceneFramework');Sources=@('Projects/Sandbox/Tools/LevelEntryPrototype.cpp')}
            Platform=@{Windows=@{}}
        }
        @{
            Name='ContentValidationLevelEntryHost';Owner='ContentValidation';Platforms=@('Windows')
            Common=@{Type='Application';ValidationRole='HostTool';OutputName='ContentValidationLevelEntryHost';Includes=@('Framework/Source/SceneFramework/Public');References=@('ContentValidation','SceneFramework');Sources=@('Projects/ContentValidation/Tools/LevelEntryPrototype.cpp')}
            Platform=@{Windows=@{}}
        }
        @{
            Name='SandboxLevelEntryTests';Owner='Sandbox';Platforms=@('Windows','Android')
            Common=@{Includes=@('Engine/Tests','Framework/Source/SceneFramework/Public','Engine/Source/Runtime/RenderBackend/Public','Engine/Source/Runtime/Renderer/Public');References=@('Sandbox','SceneFramework','JetEngineRuntime');Sources=@('Engine/Tests/TestMain.cpp','Projects/Sandbox/Source/Sandbox/Private/SandboxLevelEntryPrototype.cpp','Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelEntryPrototypeTests.cpp','Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentCodecTests.cpp')}
            Platform=@{Windows=@{Type='Application';OutputName='SandboxLevelEntryTests'};Android=@{Type='NativeExecutable';OutputName='SandboxLevelEntryTests';StableOutputKey='SandboxLevelEntryTests';AllowedReferences=@('Sandbox','SceneFramework','JetEngineRuntime')}}
        }
        @{
            Name='ContentValidationLevelEntryTests';Owner='ContentValidation';Platforms=@('Windows','Android')
            Common=@{Includes=@('Engine/Tests','Framework/Source/SceneFramework/Public','Engine/Source/Runtime/RenderBackend/Public','Engine/Source/Runtime/Renderer/Public');References=@('ContentValidation','SceneFramework','JetEngineRuntime');Sources=@('Engine/Tests/TestMain.cpp','Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelEntryPrototype.cpp','Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelEntryPrototypeTests.cpp','Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentCodecTests.cpp')}
            Platform=@{Windows=@{Type='Application';OutputName='ContentValidationLevelEntryTests'};Android=@{Type='NativeExecutable';OutputName='ContentValidationLevelEntryTests';StableOutputKey='ContentValidationLevelEntryTests';AllowedReferences=@('ContentValidation','SceneFramework','JetEngineRuntime')}}
        }
        @{
            Name='WorldLevelTool';Owner='WorldLevelTool';Platforms=@('Windows')
            Common=@{Type='Application';OutputName='WorldLevelTool';ValidationRole='HostTool';HostCapabilities=@('TomlPlusPlus')
                Includes=@('Framework/Source/Programs/WorldLevelTool/Private');References=@('SceneFramework')
                Sources=@('Framework/Source/Programs/WorldLevelTool/Private/Main.cpp','Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp','Framework/Source/Programs/WorldLevelTool/Private/StartupConfigParser.cpp','Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.cpp','Framework/Source/Programs/WorldLevelTool/Private/WorldLevelCooker.cpp')}
            Platform=@{Windows=@{}}
        }
        @{
            Name='SceneFramework';Owner='SceneFramework';Platforms=@('Windows','Android')
            Common=@{Type='StaticLibrary';Includes=@('Framework/Source/SceneFramework/Public','Framework/Source/SceneFramework/Private');Sources=@('Framework/Source/SceneFramework/Private/PreparedLevel.cpp','Framework/Source/SceneFramework/Private/PreparedModelStore.cpp','Framework/Source/SceneFramework/Private/LevelContentSession.cpp','Framework/Source/SceneFramework/Private/LevelStreamingApplication.cpp','Framework/Source/SceneFramework/Private/WorldValue.cpp','Framework/Source/SceneFramework/Private/CookedWorldDocument.cpp','Framework/Source/SceneFramework/Private/CookedLevelDocument.cpp','Framework/Source/SceneFramework/Private/CookedModelDocument.cpp','Framework/Source/SceneFramework/Private/PlanDecodeContext.cpp','Framework/Source/SceneFramework/Private/WorldTypeRegistry.cpp')}
            Platform=@{Windows=@{};Android=@{}}
        }
        @{
            Name='SceneFrameworkTests';Owner='SceneFramework';Platforms=@('Windows','Android')
            Common=@{Includes=@('Framework/Source/SceneFramework/Public','Framework/Source/SceneFramework/Private','Engine/Tests');References=@('SceneFramework');Sources=@('Engine/Tests/TestMain.cpp','Framework/Source/SceneFramework/Tests/DocumentCodecTests.cpp','Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp','Framework/Source/SceneFramework/Tests/LevelContentSessionTests.cpp','Framework/Source/SceneFramework/Tests/ModelDocumentTests.cpp','Framework/Source/SceneFramework/Tests/ModelPackageTests.cpp','Framework/Source/SceneFramework/Tests/PreparedModelLimitsTests.cpp')}
            Platform=@{Windows=@{Type='Application';OutputName='SceneFrameworkTests'};Android=@{Type='NativeExecutable';OutputName='SceneFrameworkTests';StableOutputKey='SceneFrameworkTests';AllowedReferences=@('SceneFramework')}}
        }
        @{
            Name='WorldLevelToolTests';Owner='WorldLevelTool';Platforms=@('Windows')
            Common=@{Type='Application';OutputName='WorldLevelToolTests';ValidationRole='HostTool';HostCapabilities=@('TomlPlusPlus')
                Includes=@('Framework/Source/Programs/WorldLevelTool/Private','Engine/Tests');References=@('SceneFramework')
                Sources=@('Framework/Source/Programs/WorldLevelTool/Private/WorldLevelCooker.cpp','Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp','Framework/Source/Programs/WorldLevelTool/Private/StartupConfigParser.cpp','Framework/Source/Programs/WorldLevelTool/Private/AuthoringOperations.cpp','Framework/Source/Programs/WorldLevelTool/Tests/HostTestMain.cpp','Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp','Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp','Framework/Source/Programs/WorldLevelTool/Tests/ModelAuthoringOperationsTests.cpp','Framework/Source/Programs/WorldLevelTool/Tests/ModelSourceTests.cpp')}
            Platform=@{Windows=@{}}
        }
        @{
            Name='SandboxWorldLevelPrototypeHost';Owner='Sandbox';Platforms=@('Windows')
            Common=@{Type='Application';ValidationRole='HostTool';HostCapabilities=@('TomlPlusPlus')
                OutputName='JetEngineSandboxWorldLevelPrototypeHost';Includes=@();References=@()
                Sources=@('Projects/Sandbox/Tools/WorldLevelPrototype.cpp')}
            Platform=@{Windows=@{}}
        }
        @{
            Name='SandboxLevelPrototypeTests';Owner='Sandbox';Platforms=@('Windows','Android')
            Common=@{
                Includes=@('Engine/Tests','Projects/Sandbox/Source/Sandbox/Public','Engine/Source/Runtime/EngineRuntime/Public',
                    'Engine/Source/Runtime/World/Public','Engine/Source/Runtime/RenderCore/Public',
                    'Engine/Source/Runtime/Renderer/Public','Engine/Source/Runtime/RenderBackend/Public')
                References=@('Sandbox','JetEngineRuntime')
                Sources=@('Projects/Sandbox/Source/Sandbox/Private/SandboxLevelPrototype.cpp','Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelPrototypeHost.cpp','Engine/Tests/HeadlessHost.cpp')}
            Platform=@{Windows=@{Type='Application';OutputName='JetEngineSandboxLevelPrototypeTests'}
                Android=@{Type='NativeExecutable';OutputName='SandboxLevelPrototypeTests';StableOutputKey='SandboxLevelPrototypeTests';AllowedReferences=@('Sandbox','JetEngineRuntime')}}
        }
        @{
            Name='ContentValidationWorldLevelPrototypeHost';Owner='ContentValidation';Platforms=@('Windows')
            Common=@{Type='Application';ValidationRole='HostTool';HostCapabilities=@('TomlPlusPlus')
                OutputName='JetEngineSandboxContentValidationWorldLevelPrototypeHost';Includes=@();References=@()
                Sources=@('Projects/ContentValidation/Tools/WorldLevelPrototype.cpp')}
            Platform=@{Windows=@{}}
        }
        @{
            Name='ContentValidationLevelPrototypeTests';Owner='ContentValidation';Platforms=@('Windows','Android')
            Common=@{
                Includes=@('Engine/Tests','Projects/ContentValidation/Source/ContentValidation/Public','Engine/Source/Runtime/EngineRuntime/Public',
                    'Engine/Source/Runtime/World/Public','Engine/Source/Runtime/RenderCore/Public',
                    'Engine/Source/Runtime/Renderer/Public','Engine/Source/Runtime/RenderBackend/Public')
                References=@('ContentValidation','JetEngineRuntime')
                Sources=@('Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelPrototype.cpp','Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelPrototypeHost.cpp','Engine/Tests/HeadlessHost.cpp')}
            Platform=@{Windows=@{Type='Application';OutputName='JetEngineSandboxContentValidationLevelPrototypeTests'}
                Android=@{Type='NativeExecutable';OutputName='ContentValidationLevelPrototypeTests';StableOutputKey='ContentValidationLevelPrototypeTests';AllowedReferences=@('ContentValidation','JetEngineRuntime')}}
        }
        @{
            Name='GameFramework'; Owner='GameFramework'; Platforms=@('Windows','Android')
            Common=@{
                Type='StaticLibrary'
                Includes=@('Framework/Source/GameFramework/Public','Framework/Source/GameFramework/Private')
                Sources=@(
                    'Framework/Source/GameFramework/Private/PlayWorldState.cpp'
                    'Framework/Source/GameFramework/Private/PlayComponent.cpp'
                    'Framework/Source/GameFramework/Private/SceneComponent.cpp'
                    'Framework/Source/GameFramework/Private/StaticMeshComponent.cpp'
                    'Framework/Source/GameFramework/Private/CameraComponent.cpp'
                    'Framework/Source/GameFramework/Private/PlayComponentState.cpp'
                    'Framework/Source/GameFramework/Private/PlayComponentAdmission.cpp'
                    'Framework/Source/GameFramework/Private/PlayComponentBorrow.cpp'
                    'Framework/Source/GameFramework/Private/PlayComponentDiagnostics.cpp'
                    'Framework/Source/GameFramework/Private/PlayComponentDispatcher.cpp'
                    'Framework/Source/GameFramework/Private/PlayLevelManager.cpp'
                    'Framework/Source/GameFramework/Private/PlayApplication.cpp'
                    'Framework/Source/GameFramework/Private/PlayAdmission.cpp'
                    'Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp'
                    'Framework/Source/GameFramework/Private/PlayDispatcher.cpp'
                    'Framework/Source/GameFramework/Private/PlayVisuals.cpp'
                )
            }
            Platform=@{Windows=@{};Android=@{}}
        }
        @{
            Name='SandboxLevelStreamingContentCheck';Owner='Sandbox';Platforms=@('Windows')
            Common=@{Defines=@('JETENGINE_HOST_CONTENT_CHECK=1');Includes=@('Framework/Source/SceneFramework/Public');References=@('Sandbox','SceneFramework','GameFramework','Asset');Sources=@('Projects/Sandbox/Tools/LevelStreamingContentCheck.cpp')}
            Platform=@{Windows=@{Type='Application';OutputName='SandboxLevelStreamingContentCheck'}}
        }
        @{
            Name='ContentValidationLevelStreamingContentCheck';Owner='ContentValidation';Platforms=@('Windows')
            Common=@{Defines=@('JETENGINE_HOST_CONTENT_CHECK=1');Includes=@('Framework/Source/SceneFramework/Public');References=@('ContentValidation','SceneFramework','GameFramework','Asset');Sources=@('Projects/ContentValidation/Tools/LevelStreamingContentCheck.cpp')}
            Platform=@{Windows=@{Type='Application';OutputName='ContentValidationLevelStreamingContentCheck'}}
        }
        @{
            Name='GameFrameworkTests'; Owner='GameFramework'; Platforms=@('Windows','Android')
            Common=@{
                TestHeaders=@('Framework/Source/GameFramework/Tests/GameFrameworkTestFixture.h','Framework/Source/GameFramework/Tests/LevelManagerTestFixture.h','Framework/Source/GameFramework/Tests/PlayComponentTestFixture.h')
                Includes=@('Framework/Source/GameFramework/Public','Framework/Source/GameFramework/Tests','Engine/Tests')
                References=@('GameFramework')
                Sources=@(
                    'Engine/Tests/TestMain.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLifecycleTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayComponentLookupTests.cpp'
                    # US2 removal/access oracles execute unconditionally on both native graphs.
                    'Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp'
                    'Framework/Source/GameFramework/Tests/SceneComponentTests.cpp'
                    'Framework/Source/GameFramework/Tests/MeshComponentTests.cpp'
                    'Framework/Source/GameFramework/Tests/MeshSlotOverrideTests.cpp'
                    'Framework/Source/GameFramework/Tests/CameraComponentTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayComponentAccessTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayComponentDiagnosticTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayComponentInitialTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayComponentLifecycleTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLevelFoundationTests.cpp'
                    'Framework/Source/GameFramework/Tests/LevelRootProviderContractTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLevelStartupTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLevelLifecycleTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLevelVisibilityTests.cpp'
                    'Framework/Source/GameFramework/Tests/LevelFailureTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLevelAccessTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLevelManagerAccessTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLevelManagerContractTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLevelOpenFailureTests.cpp'
                    'Engine/Tests/HeadlessHost.cpp'
                    'Framework/Source/GameFramework/Tests/GameFrameworkTestFixture.cpp'
                    'Framework/Source/GameFramework/Tests/PlayWorldAccessTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayObjectAdmissionTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayLookupInputTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayCloseFailureTests.cpp'
                    'Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp'
                    'Framework/Source/GameFramework/Tests/PreparedModelTests.cpp'
                )
            }
            Platform=@{
                Windows=@{Type='Application';OutputName='JetEngineSandboxGameFrameworkTests'}
                Android=@{Type='NativeExecutable';OutputName='GameFrameworkTests';StableOutputKey='GameFrameworkTests';AllowedReferences=@('GameFramework')}
            }
        }
        @{
            Name='GameFrameworkPublicContractCompile'; Owner='GameFramework'; Platforms=@('Windows','Android')
            Common=@{
                ValidationRole='CompileContract'
                PublicContractOnly=$true
                SourceIncludes=@{
                    'Framework/Source/GameFramework/Tests/GameFrameworkPublicContractHost.cpp'=@(
                        'Engine/Tests','Engine/Source/Runtime/EngineRuntime/Public','Engine/Source/Runtime/World/Public',
                        'Engine/Source/Runtime/RenderCore/Public','Engine/Source/Runtime/RenderBackend/Public','Engine/Source/Runtime/Renderer/Public'
                    )
                    'Engine/Tests/HeadlessHost.cpp'=@(
                        'Engine/Tests','Engine/Source/Runtime/EngineRuntime/Public','Engine/Source/Runtime/World/Public',
                        'Engine/Source/Runtime/RenderCore/Public','Engine/Source/Runtime/RenderBackend/Public','Engine/Source/Runtime/Renderer/Public'
                    )
                }
                Includes=@('Framework/Source/GameFramework/Public')
                References=@('GameFramework')
                Sources=@(
                    'Framework/Source/GameFramework/Tests/GameFrameworkPublicContractCompile.cpp'
                    'Framework/Source/GameFramework/Tests/GameFrameworkPublicContractHost.cpp'
                    'Engine/Tests/HeadlessHost.cpp'
                )
            }
            Platform=@{
                Windows=@{Type='Application';OutputName='JetEngineSandboxGameFrameworkPublicContractCompile'}
                Android=@{Type='NativeExecutable';OutputName='GameFrameworkPublicContractCompile';StableOutputKey='GameFrameworkPublicContractCompile';AllowedReferences=@('GameFramework')}
            }
        }
        @{
            'Name' = 'WorldScaleBenchmark'
            'Owner' = 'World'
            'Platforms' = @('Windows','Android')
            'Common' = @{
                'Sources' = @('Engine/Source/Runtime/World/Tests/WorldScaleBenchmark.cpp')
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/World/Tests'
                    'Engine/Source/Runtime/RenderCore/Public'
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                )
                'References' = @('JetEngineCore','World','RenderCore')
                'ValidationRole' = 'Benchmark'
            }
            'Platform' = @{
                'Windows' = @{ 'Type' = 'Application' }
                'Android' = @{
                    'Type' = 'NativeExecutable'
                    'AllowedReferences' = @('JetEngineCore','World','RenderCore')
                    'OutputName' = 'WorldScaleBenchmark'
                    'StableOutputKey' = 'WorldScaleBenchmark'
                }
            }
        }

        @{
            Name='AssetCooker';Owner='AssetCooker';Platforms=@('Windows')
            Common=@{Type='Application';OutputName='AssetCooker';ValidationRole='HostTool'
                Includes=@('Engine/Source/Runtime/Asset/Public','Engine/Source/Runtime/Core/Public')
                References=@('Asset','JetEngineCore');Sources=@('Engine/Source/Programs/AssetCooker/Private/Main.cpp')}
            Platform=@{Windows=@{}}
        }

        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                )
                'Sources' = @(
                    'Engine/Source/Runtime/Core/Private/RuntimeDiagnostic.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'JetEngineCore'
            'Owner' = 'Core'
            'Platform' = @{
                'Android' = @{

                }
                'Windows' = @{

                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/Platform/Public'
                    'Engine/Source/Runtime/Platform/Private'
                )
                'Sources' = @(
                    'Engine/Source/Runtime/Platform/Private/PlatformByteReadWorker.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'Platform'
            'Owner' = 'Platform'
            'Platform' = @{
                'Android' = @{
                    'AddIncludes' = @(
                        'Engine/Source/Runtime/Platform/Private/Android'
                    )
                    'AddSources' = @(
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidWindow.cpp'
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidNativeInput.cpp'
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidApplication.cpp'
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidPackagedByteSource.cpp'
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidLog.cpp'
                    )
                    'ExcludedSources' = @(
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32Window.cpp'
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32Application.cpp'
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32NativeInput.cpp'
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32PackagedByteSource.cpp'
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32Log.cpp'
                    )
                    'SystemLibraries' = @(
                        'android'
                        'log'
                    )
                    'UsesNativeAppGlue' = $true
                }
                'Windows' = @{
                    'AddIncludes' = @(
                        'Engine/Source/Runtime/Platform/Private/Windows'
                    )
                    'AddSources' = @(
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32Window.cpp'
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32Application.cpp'
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32NativeInput.cpp'
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32PackagedByteSource.cpp'
                        'Engine/Source/Runtime/Platform/Private/Windows/Win32Log.cpp'
                    )
                    'ExcludedSources' = @(
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidWindow.cpp'
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidNativeInput.cpp'
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidApplication.cpp'
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidPackagedByteSource.cpp'
                        'Engine/Source/Runtime/Platform/Private/Android/AndroidLog.cpp'
                    )
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/Platform/Public'
                    'Engine/Source/Runtime/Platform/Private'
                )
                'References' = @(
                    'JetEngineCore'
                    'Platform'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Source/Runtime/Platform/Tests/PlatformLifecyclePolicyTests.cpp'
                    'Engine/Source/Runtime/Platform/Tests/PlatformByteReadWorkerTests.cpp'
                    'Engine/Source/Runtime/Platform/Tests/PlatformInputTests.cpp'
                )
            }
            'Name' = 'PlatformTests'
            'Owner' = 'Platform'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'Platform'
                    )
                    'ExcludedSources' = @(
                        'Engine/Source/Runtime/Platform/Tests/Win32PackagedByteSourceTests.cpp'
                    )
                    'OutputName' = 'PlatformTests'
                    'StableOutputKey' = 'PlatformTests'
                    'SystemLibraries' = @(
                        'android'
                        'log'
                    )
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'AddSources' = @(
                        'Engine/Source/Runtime/Platform/Tests/Win32PackagedByteSourceTests.cpp'
                    )
                    'OutputName' = 'JetEngineSandboxPlatformTests'
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                )
                'Sources' = @(
                    'Engine/Source/Runtime/ObjectRuntime/Private/Object.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Private/ClassRegistry.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Private/ObjectAccess.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'ObjectRuntime'
            'Owner' = 'ObjectRuntime'
            'Platform' = @{
                'Android' = @{

                }
                'Windows' = @{

                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                )
                'References' = @(
                    'JetEngineCore'
                    'ObjectRuntime'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Tests/ObjectTestTypes.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Tests/ObjectIdTests.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Tests/ObjectLifetimeTests.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Tests/ObjectRegistrationTests.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Tests/ClassIdentityTests.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Tests/ClassRegistryTests.cpp'
                    'Engine/Source/Runtime/ObjectRuntime/Tests/ObjectAdmissionTests.cpp'
                )
            }
            'Name' = 'ObjectRuntimeTests'
            'Owner' = 'ObjectRuntime'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'ObjectRuntime'
                    )
                    'OutputName' = 'ObjectRuntimeTests'
                    'StableOutputKey' = 'ObjectRuntimeTests'
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/RenderCore/Public'
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                )
                'Sources' = @(
                    'Engine/Source/Runtime/World/Private/World.cpp'
                    'Engine/Source/Runtime/World/Private/PlacementReparent.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'World'
            'Owner' = 'World'
            'Platform' = @{
                'Android' = @{
                    'References' = @(
                        'RenderCore'
                    )
                }
                'Windows' = @{

                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/RenderCore/Public'
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/Renderer/Public'
                    'Engine/Source/Runtime/EngineRuntime/Public'
                    'Engine/Source/Runtime/EngineRuntime/Private'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'References' = @(
                    'Asset'
                )
                'Sources' = @(
                    'Engine/Source/Runtime/EngineRuntime/Private/EngineRuntime.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Private/WorldContext.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Private/LevelTransitionQueue.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'JetEngineRuntime'
            'Owner' = 'EngineRuntime'
            'Platform' = @{
                'Android' = @{
                    'References' = @(
                        'JetEngineCore'
                        'ObjectRuntime'
                        'World'
                        'RenderCore'
                        'Renderer'
                    )
                }
                'Windows' = @{

                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/RenderCore/Public'
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                )
                'Sources' = @(
                    'Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp'
                    'Engine/Source/Runtime/RenderCore/Private/RenderSceneBuilder.cpp'
                    'Engine/Source/Runtime/RenderCore/Private/ViewMatrices.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'RenderCore'
            'Owner' = 'RenderCore'
            'Platform' = @{
                'Android' = @{

                }
                'Windows' = @{

                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/RenderCore/Public'
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/Renderer/Public'
                    'Engine/Source/Runtime/Renderer/Private'
                )
                'Sources' = @(
                    'Engine/Source/Runtime/Renderer/Private/SceneRenderer.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'Renderer'
            'Owner' = 'Renderer'
            'Platform' = @{
                'Android' = @{
                    'References' = @(
                        'RenderCore'
                    )
                }
                'Windows' = @{

                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/ForgeBackend/Public'
                    'Engine/Source/Runtime/ForgeBackend/Private'
                    'Engine/Foundation/TheForge'
                )
                'Sources' = @(
                    'Engine/Source/Runtime/ForgeBackend/Private/ForgeGraphicsDevice.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Private/ForgeCommandList.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Private/ForgeResourceRegistry.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Private/GpuUseTracker.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Private/NativeGpuQueue.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Private/UploadMemoryBlock.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Private/GpuUploadQueue.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Private/ForgeUploadService.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Private/ForgeBindingRegistry.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'ForgeBackend'
            'Owner' = 'ForgeBackend'
            'Platform' = @{
                'Android' = @{
                    'DebugOnlySources' = @(
                        'Engine/Source/Runtime/ForgeBackend/Private/AndroidVulkanPresentDiagnostics.cpp'
                    )
                    'References' = @(
                        'JetEngineCore'
                        'FoundationRenderer'
                        'FoundationOS'
                    )
                }
                'Windows' = @{
                    'ExcludedSources' = @(
                        'Engine/Source/Runtime/ForgeBackend/Private/AndroidVulkanPresentDiagnostics.cpp'
                    )
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/EngineRuntime/Public'
                    'Projects/Sandbox/Source/Sandbox/Public'
                    'Projects/Sandbox/Source/Sandbox/Private'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'References' = @(
                    'Asset'
                )
                'Sources' = @(
                    'Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp'
                    'Projects/Sandbox/Source/Sandbox/Private/SandboxPlayApplication.cpp'
                    'Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingApplication.cpp'
                    'Projects/Sandbox/Source/Sandbox/Private/SandboxLevelStreamingGame.cpp'
                    'Projects/Sandbox/Source/Sandbox/Private/SandboxPlayGame.cpp'
                    'Projects/Sandbox/Source/Sandbox/Private/SandboxComponents.cpp'
                    # Feature 014 opt-in production probe; both native graphs.
                    'Projects/Sandbox/Source/Sandbox/Private/SandboxComponentProbe.cpp'
                    'Projects/Sandbox/Source/Sandbox/Private/SandboxMeshModelProbe.cpp'
                    'Projects/Sandbox/Source/Sandbox/Private/SandboxModelPrototype.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'Sandbox'
            'Owner' = 'Sandbox'
            'Platform' = @{
                'Android' = @{
                    'References' = @(
                        'JetEngineCore'
                        'ObjectRuntime'
                        'World'
                        'JetEngineRuntime'
                    )
                }
                'Windows' = @{

                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/GraphicsRHI/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/EngineRuntime/Public'
                    'Engine/Source/Runtime/ForgeBackend/Public'
                    'Engine/Source/Runtime/FilamentBackend/Public'
                    'Projects/Sandbox/Source/Sandbox/Public'
                    'Engine/Source/Programs/Launcher/Private'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost'
                    'Engine/Foundation/TheForge'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'Project' = 'Sandbox'
                'References' = @(
                    'JetEngineCore'
                    'ObjectRuntime'
                    'World'
                    'JetEngineRuntime'
                    'ForgeBackend'
                    'FilamentBackend'
                    'Sandbox'
                    'FoundationRenderer'
                    'FoundationOS'
                    'Asset'
                )
                'Sources' = @(
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/NativeInputAdapter.cpp'
                    'Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.cpp'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/CookedByteReadWorker.cpp'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/CookedContentByteSource.cpp'
                )
                'Type' = 'Application'
            }
            'Name' = 'JetEngineSandbox'
            'Owner' = 'Launcher'
            'Platform' = @{
                'Android' = @{
                    'ExcludedSources' = @(
                        'Engine/Source/Programs/Launcher/Private/FoundationHost/FoundationGuidCompatibility.cpp'
                    )
                }
                'Windows' = @{
                    'AddReferences' = @(
                        'RenderCore'
                        'Renderer'
                    )
                    'AddSources' = @(
                        'Engine/Source/Programs/Launcher/Private/FoundationHost/FoundationGuidCompatibility.cpp'
                    )
                    'Shaders' = @(
                        'Engine/Content/Shaders/Unlit/UnlitColor.vert.fsl'
                        'Engine/Content/Shaders/Unlit/UnlitColor.frag.fsl'
                        'Engine/Content/Shaders/Unlit/UnlitTextured.vert.fsl'
                        'Engine/Content/Shaders/Unlit/UnlitTextured.frag.fsl'
                        'Engine/Content/Shaders/Unlit/Unlit.srt.h'
                        'Engine/Content/Shaders/Unlit/shaders.list'
                    )
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/GraphicsRHI/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/RenderCore/Public'
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/GraphicsRHI/Public'
                    'Engine/Source/Runtime/Renderer/Public'
                    'Engine/Source/Runtime/EngineRuntime/Public'
                    'Engine/Source/Runtime/EngineRuntime/Private'
                    'Projects/Sandbox/Source/Sandbox/Public'
                    'Projects/Sandbox/Source/Sandbox/Private'
                    'Engine/Source/Runtime/Asset/Public'
                    'Projects/ContentValidation/Source/ContentValidation/Public'
                )
                'References' = @(
                    'JetEngineCore'
                    'ObjectRuntime'
                    'World'
                    'RenderCore'
                    'Renderer'
                    'JetEngineRuntime'
                    'Sandbox'
                    'Asset'
                    'ContentValidation'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Tests/HeadlessHost.cpp'
                    'Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp'
                    'Engine/Source/Runtime/Core/Tests/CoreMathConventionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/EngineRuntimeStateTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LifecycleObserverTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/WorldTransitionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/HeadlessSessionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/TransformSettleTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/InputCommitTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/AssetSessionIntegrationTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/WorldLifecycleTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxObjectConsumerTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxInputSteeringTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxContentTests.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxPlayGameTests.cpp'
                    # Feature 014 independent consumers and public probe paths.
                    # Synthetic production assessors live in the fixture inventory.
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentProbeTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxMeshModelProbeTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelStartupTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxAdditiveLevelTests.cpp'
                    'Projects/Sandbox/Source/Sandbox/Tests/SandboxLevelPreloadTests.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationPlayGameTests.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentTests.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentProbeTests.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationMeshModelProbeTests.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelStartupTests.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationAdditiveLevelTests.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationLevelPreloadTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/GameSourceAndCheckedCleanupTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/ComponentDiagnosticBridgeTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelStartupTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelOpenTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/DynamicLevelAdmissionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelRootContractTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/ContentOperationHistoryTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/AdditiveLevelTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelRequestTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelPreloadTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/ContentRetentionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelBudgetTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelSourceRecoveryTests.cpp'
                )
            }
            'Name' = 'JetEngineTests'
            'Owner' = 'EngineRuntime'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'ObjectRuntime'
                        'World'
                        'RenderCore'
                        'Renderer'
                        'JetEngineRuntime'
                        'Sandbox'
                        'Asset'
                        'ContentValidation'
                    )
                    'OutputName' = 'JetEngineTests'
                    'StableOutputKey' = 'JetEngineTests'
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'OutputName' = 'JetEngineSandboxTests'
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/RenderCore/Public'
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/Renderer/Public'
                    'Engine/Source/Runtime/EngineRuntime/Public'
                    'Engine/Source/Runtime/EngineRuntime/Private'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'References' = @(
                    'JetEngineCore'
                    'ObjectRuntime'
                    'World'
                    'RenderCore'
                    'Renderer'
                    'JetEngineRuntime'
                    'Asset'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Tests/HeadlessHost.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/EngineRuntimeStateTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LifecycleObserverTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/RenderSurfaceLifecycleTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/WorldTransitionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/HeadlessSessionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/FramePhaseOrderTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/TransformSettleTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/InputCommitTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/AssetSessionIntegrationTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/ObjectShutdownTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/GameSourceAndCheckedCleanupTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelStartupTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelOpenTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/DynamicLevelAdmissionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelRootContractTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/ContentOperationHistoryTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/AdditiveLevelTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelRequestTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelPreloadTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelPacketLifetimeTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/ContentRetentionTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelBudgetTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/LevelSourceRecoveryTests.cpp'
                )
            }
            'Name' = 'JetEngineRuntimeTests'
            'Owner' = 'EngineRuntime'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'ObjectRuntime'
                        'World'
                        'RenderCore'
                        'Renderer'
                        'JetEngineRuntime'
                        'Asset'
                    )
                    'OutputName' = 'JetEngineRuntimeTests'
                    'StableOutputKey' = 'JetEngineRuntimeTests'
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'OutputName' = 'JetEngineSandboxRuntimeTests'
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/RenderCore/Public'
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                )
                'References' = @(
                    'JetEngineCore'
                    'RenderCore'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Source/Runtime/RenderCore/Tests/RenderSceneBuilderTests.cpp'
                    'Engine/Source/Runtime/RenderCore/Tests/ContentPinTests.cpp'
                    'Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp'
                    'Engine/Source/Runtime/RenderCore/Tests/MeshSelectionTests.cpp'
                    'Engine/Source/Runtime/RenderCore/Tests/ViewMatrixConventionTests.cpp'
                )
            }
            'Name' = 'RenderCoreTests'
            'Owner' = 'RenderCore'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'RenderCore'
                    )
                    'OutputName' = 'RenderCoreTests'
                    'StableOutputKey' = 'RenderCoreTests'
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/RenderCore/Public'
                    'Engine/Source/Runtime/Asset/Public'
                    'Engine/Source/Runtime/Renderer/Public'
                )
                'References' = @(
                    'JetEngineCore'
                    'RenderCore'
                    'Renderer'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Source/Runtime/Renderer/Tests/SceneRendererTests.cpp'
                    'Engine/Source/Runtime/Renderer/Tests/MeshSelectionMutationTests.cpp'
                    'Engine/Source/Runtime/GraphicsRHI/Tests/ContentContractTests.cpp'
                )
            }
            'Name' = 'RendererTests'
            'Owner' = 'Renderer'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'RenderCore'
                        'Renderer'
                    )
                    'OutputName' = 'RendererTests'
                    'StableOutputKey' = 'RendererTests'
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{

            }
            'Name' = 'WorldTests'
            'Owner' = 'World'
            'Platform' = @{
                'Windows' = @{
                    'Includes' = @(
                        'Engine/Tests'
                        'Engine/Source/Runtime/Core/Public'
                        'Engine/Source/Runtime/Application/Public'
                        'Engine/Source/Runtime/World/Public'
                        'Engine/Source/Runtime/RenderCore/Public'
                        'Engine/Source/Runtime/Asset/Public'
                        'Engine/Source/Runtime/RenderBackend/Public'
                    )
                    'References' = @(
                        'JetEngineCore'
                        'World'
                        'RenderCore'
                    )
                    'Sources' = @(
                        'Engine/Tests/TestMain.cpp'
                        'Engine/Source/Runtime/World/Tests/WorldLifetimeTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityIdTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityLifetimeTests.cpp'
                        'Engine/Source/Runtime/World/Tests/LevelLifetimeTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityTransformTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityHierarchyTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp'
                        'Engine/Source/Runtime/World/Tests/ExtractRenderSceneTests.cpp'
                    )
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/EngineRuntime/Public'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'References' = @(
                    'JetEngineCore'
                    'ObjectRuntime'
                    'World'
                    'RenderCore'
                    'Renderer'
                    'JetEngineRuntime'
                    'Asset'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Tests/HeadlessHost.cpp'
                    'Engine/Tests/HeadlessHostSmokeTests.cpp'
                    'Engine/Source/Runtime/EngineRuntime/Tests/HeadlessSessionTests.cpp'
                )
            }
            'Name' = 'HeadlessHostTests'
            'Owner' = 'EngineRuntime'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'ObjectRuntime'
                        'World'
                        'RenderCore'
                        'Renderer'
                        'JetEngineRuntime'
                        'Asset'
                    )
                    'OutputName' = 'HeadlessHostTests'
                    'StableOutputKey' = 'HeadlessHostTests'
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{

            }
            'Name' = 'ForgeBackendTests'
            'Owner' = 'ForgeBackend'
            'Platform' = @{
                'Windows' = @{
                    'Includes' = @(
                        'Engine/Tests'
                        'Engine/Source/Runtime/Core/Public'
                        'Engine/Source/Runtime/GraphicsRHI/Public'
                        'Engine/Source/Runtime/ForgeBackend/Public'
                        'Engine/Source/Runtime/ForgeBackend/Private'
                        'Engine/Foundation/TheForge'
                    )
                    'OutputName' = 'JetEngineSandboxForgeBackendTests'
                    'References' = @(
                        'JetEngineCore'
                        'ForgeBackend'
                        'FoundationRenderer'
                        'FoundationOS'
                    )
                    'Sources' = @(
                        'Engine/Tests/TestMain.cpp'
                        'Engine/Source/Runtime/ForgeBackend/Tests/ForgeSurfaceBindingStateTests.cpp'
                        'Engine/Source/Runtime/ForgeBackend/Tests/ForgeSurfaceBindingContractTests.cpp'
                        'Engine/Source/Programs/Launcher/Private/FoundationHost/FoundationGuidCompatibility.cpp'
                    )
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
            )
        }
        @{
            'Common' = @{
                'UsesNativeAppGlue' = $true
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'References' = @(
                    'JetEngineCore'
                    'Asset'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Source/Programs/Launcher/Tests/FoundationHostLifecyclePolicyTests.cpp'
                    'Engine/Source/Programs/Launcher/Tests/SourceResourceTests.cpp'
                    'Engine/Source/Programs/Launcher/Tests/InputSampleAssemblerTests.cpp'
                    'Engine/Source/Programs/Launcher/Tests/NativeInputBufferTests.cpp'
                    'Engine/Source/Programs/Launcher/Tests/NativeInputAdapterTests.cpp'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/NativeInputAdapter.cpp'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/CookedByteReadWorker.cpp'
                    'Engine/Source/Programs/Launcher/Tests/CookedByteReadWorkerTests.cpp'
                )
            }
            'Name' = 'FoundationHostTests'
            'Owner' = 'Launcher'
            'Platform' = @{
                'Android' = @{
                    'SystemLibraries' = @('android')
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'Asset'
                    )
                    'OutputName' = 'FoundationHostTests'
                    'StableOutputKey' = 'FoundationHostTests'
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'OutputName' = 'JetEngineSandboxFoundationHostTests'
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/EngineRuntime/Public'
                    'Projects/Sandbox/Source/Sandbox/Public'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'References' = @(
                    'JetEngineCore'
                    'ObjectRuntime'
                    'World'
                    'RenderCore'
                    'Renderer'
                    'JetEngineRuntime'
                    'Sandbox'
                    'Asset'
                )
                'Sources' = @(
                    'Projects/Sandbox/Tests/SandboxPublicContractCompile.cpp'
                    'Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp'
                )
            }
            'Name' = 'SandboxPublicContractCompile'
            'Owner' = 'Sandbox'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'ObjectRuntime'
                        'World'
                        'RenderCore'
                        'Renderer'
                        'JetEngineRuntime'
                        'Sandbox'
                        'Asset'
                    )
                    'OutputName' = 'SandboxPublicContractCompile'
                    'StableOutputKey' = 'SandboxPublicContractCompile'
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{

            }
            'Name' = 'JetEngineCoreMathTests'
            'Owner' = 'Core'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                    )
                    'Includes' = @(
                        'Engine/Tests'
                        'Engine/Source/Runtime/Core/Public'
                    )
                    'OutputName' = 'JetEngineCoreMathTests'
                    'References' = @(
                        'JetEngineCore'
                    )
                    'Sources' = @(
                        'Engine/Tests/TestMain.cpp'
                        'Engine/Source/Runtime/Core/Tests/MathPublicContractCompile.cpp'
                        'Engine/Source/Runtime/Core/Tests/CoreMathConventionTests.cpp'
                    )
                    'StableOutputKey' = 'CoreMathTests'
                    'Type' = 'NativeExecutable'
                }
            }
            'Platforms' = @(
                'Android'
            )
        }
        @{
            'Common' = @{

            }
            'Name' = 'JetEngineWorldTests'
            'Owner' = 'World'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'World'
                        'RenderCore'
                    )
                    'Includes' = @(
                        'Engine/Tests'
                        'Engine/Source/Runtime/Core/Public'
                        'Engine/Source/Runtime/Application/Public'
                        'Engine/Source/Runtime/World/Public'
                        'Engine/Source/Runtime/RenderCore/Public'
                        'Engine/Source/Runtime/Asset/Public'
                        'Engine/Source/Runtime/RenderBackend/Public'
                    )
                    'OutputName' = 'JetEngineWorldTests'
                    'References' = @(
                        'JetEngineCore'
                        'World'
                        'RenderCore'
                    )
                    'Sources' = @(
                        'Engine/Tests/TestMain.cpp'
                        'Engine/Source/Runtime/World/Tests/WorldLifetimeTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityIdTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityLifetimeTests.cpp'
                        'Engine/Source/Runtime/World/Tests/LevelLifetimeTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityTransformTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityHierarchyTests.cpp'
                        'Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp'
                        'Engine/Source/Runtime/World/Tests/ExtractRenderSceneTests.cpp'
                    )
                    'StableOutputKey' = 'WorldTests'
                    'Type' = 'NativeExecutable'
                }
            }
            'Platforms' = @(
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'References' = @(
                    'JetEngineCore'
                )
                'Sources' = @(
                    'Engine/Source/Runtime/Asset/Private/AssetId.cpp'
                    'Engine/Source/Runtime/Asset/Private/CookedPayload.cpp'
                    'Engine/Source/Runtime/Asset/Private/ProjectContent.cpp'
                    'Engine/Source/Runtime/Asset/Private/PayloadPages.cpp'
                    'Engine/Source/Runtime/Asset/Private/AssetSessionService.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'Asset'
            'Owner' = 'Asset'
            'Platform' = @{
                'Android' = @{

                }
                'Windows' = @{

                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'References' = @(
                    'JetEngineCore'
                    'Asset'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Source/Runtime/Asset/Tests/CookedPayloadTests.cpp'
                    'Engine/Source/Runtime/Asset/Tests/MeshSectionsTests.cpp'
                    'Engine/Source/Runtime/Asset/Tests/WorldLevelEnvelopeTests.cpp'
                    'Engine/Source/Runtime/Asset/Tests/ProjectContentLoaderTests.cpp'
                    'Engine/Source/Runtime/Asset/Tests/AssetSessionServiceTests.cpp'
                    'Engine/Source/Runtime/Asset/Tests/LevelAssetScopeTests.cpp'
                    'Engine/Source/Runtime/Asset/Tests/MaterialPackageTests.cpp'
                )
            }
            'Name' = 'AssetFormatTests'
            'Owner' = 'Asset'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                        'Asset'
                    )
                    'OutputName' = 'AssetFormatTests'
                    'StableOutputKey' = 'AssetFormatTests'
                    'Type' = 'NativeExecutable'
                }
                'Windows' = @{
                    'OutputName' = 'JetEngineSandboxAssetFormatTests'
                    'Type' = 'Application'
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Foundation/TheForge'
                    'Engine/Source/Runtime/ForgeBackend/Private'
                    'Engine/Tests'
                )
                'References' = @(
                    'JetEngineCore'
                )
                'Sources' = @(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Private/ForgeGpuBudgetProbe.cpp'
                    'Engine/Source/Runtime/ForgeBackend/Tests/ForgeGpuBudgetProbeTests.cpp'
                )
                'SystemLibraries' = @(
                    'vulkan'
                )
                'ValidationRole' = 'DeviceProbe'
            }
            'Name' = 'ForgeGpuBudgetProbe'
            'Owner' = 'ForgeBackend'
            'Platform' = @{
                'Android' = @{
                    'AllowedReferences' = @(
                        'JetEngineCore'
                    )
                    'OutputName' = 'ForgeGpuBudgetProbe'
                    'StableOutputKey' = 'ForgeGpuBudgetProbe'
                    'Type' = 'NativeExecutable'
                }
            }
            'Platforms' = @(
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/EngineRuntime/Public'
                    'Projects/ContentValidation/Source/ContentValidation/Public'
                    'Projects/ContentValidation/Source/ContentValidation/Private'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'References' = @(
                    'Asset'
                )
                'Sources' = @(
                    'Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationGameInstance.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationPlayApplication.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingApplication.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationLevelStreamingGame.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationPlayGame.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationComponents.cpp'
                    # Feature 014 opt-in production probe; both native graphs.
                    'Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationComponentProbe.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationMeshModelProbe.cpp'
                    'Projects/ContentValidation/Source/ContentValidation/Private/ContentValidationModelPrototype.cpp'
                )
                'Type' = 'StaticLibrary'
            }
            'Name' = 'ContentValidation'
            'Owner' = 'ContentValidation'
            'Platform' = @{
                'Android' = @{
                    'References' = @(
                        'JetEngineCore'
                        'ObjectRuntime'
                        'World'
                        'JetEngineRuntime'
                    )
                }
                'Windows' = @{

                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            'Common' = @{
                'Includes' = @(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/ObjectRuntime/Public'
                    'Engine/Source/Runtime/Application/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/World/Public'
                    'Engine/Source/Runtime/EngineRuntime/Public'
                    'Engine/Source/Runtime/ForgeBackend/Public'
                    'Engine/Source/Runtime/FilamentBackend/Public'
                    'Projects/ContentValidation/Source/ContentValidation/Public'
                    'Engine/Source/Programs/Launcher/Private'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost'
                    'Engine/Foundation/TheForge'
                    'Engine/Source/Runtime/Asset/Public'
                )
                'Project' = 'ContentValidation'
                'References' = @(
                    'JetEngineCore'
                    'ObjectRuntime'
                    'World'
                    'JetEngineRuntime'
                    'ForgeBackend'
                    'FilamentBackend'
                    'ContentValidation'
                    'FoundationRenderer'
                    'FoundationOS'
                    'Asset'
                )
                'Sources' = @(
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/NativeInputAdapter.cpp'
                    'Engine/Source/Programs/Launcher/Private/LauncherProjectBootstrap.cpp'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/CookedByteReadWorker.cpp'
                    'Engine/Source/Programs/Launcher/Private/FoundationHost/CookedContentByteSource.cpp'
                )
                'Type' = 'Application'
            }
            'Name' = 'JetEngineContentValidation'
            'Owner' = 'Launcher'
            'Platform' = @{
                'Android' = @{
                    'ExcludedSources' = @(
                        'Engine/Source/Programs/Launcher/Private/FoundationHost/FoundationGuidCompatibility.cpp'
                    )
                }
                'Windows' = @{
                    'AddReferences' = @(
                        'RenderCore'
                        'Renderer'
                    )
                    'AddSources' = @(
                        'Engine/Source/Programs/Launcher/Private/FoundationHost/FoundationGuidCompatibility.cpp'
                    )
                    'Shaders' = @(
                        'Engine/Content/Shaders/Unlit/UnlitColor.vert.fsl'
                        'Engine/Content/Shaders/Unlit/UnlitColor.frag.fsl'
                        'Engine/Content/Shaders/Unlit/UnlitTextured.vert.fsl'
                        'Engine/Content/Shaders/Unlit/UnlitTextured.frag.fsl'
                        'Engine/Content/Shaders/Unlit/Unlit.srt.h'
                        'Engine/Content/Shaders/Unlit/shaders.list'
                    )
                }
            }
            'Platforms' = @(
                'Windows'
                'Android'
            )
        }
        @{
            Name='ForgeRetirementTests'
            Owner='ForgeBackend'
            Platforms=@('Windows','Android')
            Common=@{
                Includes=@('Engine/Tests','Engine/Source/Runtime/Core/Public','Engine/Source/Runtime/GraphicsRHI/Public','Engine/Source/Runtime/ForgeBackend/Private')
                References=@('JetEngineCore')
                Sources=@('Engine/Tests/TestMain.cpp','Engine/Source/Runtime/ForgeBackend/Private/GpuUseTracker.cpp','Engine/Source/Runtime/ForgeBackend/Tests/GpuUseTrackerTests.cpp','Engine/Source/Runtime/ForgeBackend/Private/ForgeResourceRegistry.cpp','Engine/Source/Runtime/ForgeBackend/Tests/ForgeRetirementRegistryTests.cpp','Engine/Source/Runtime/ForgeBackend/Private/UploadMemoryBlock.cpp','Engine/Source/Runtime/ForgeBackend/Private/GpuUploadQueue.cpp','Engine/Source/Runtime/ForgeBackend/Tests/GpuUploadQueueTests.cpp')
                OutputName='ForgeRetirementTests'
            }
            Platform=@{
                Windows=@{Type='Application'}
                Android=@{Type='NativeExecutable';StableOutputKey='ForgeRetirementTests';AllowedReferences=@('JetEngineCore')}
            }
        }
        @{
            Name='FilamentBackend'
            Owner='FilamentBackend'
            Platforms=@('Windows','Android')
            Common=@{
                Type='StaticLibrary'
                UsesFilamentFoundation=$true
                Includes=@(
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/FilamentBackend/Public'
                    'Engine/Source/Runtime/FilamentBackend/Private'
                )
                Sources=@(
                    'Engine/Source/Runtime/FilamentBackend/Private/FilamentDevice.cpp'
                    'Engine/Source/Runtime/FilamentBackend/Private/FilamentResourceManager.cpp'
                    'Engine/Source/Runtime/FilamentBackend/Private/FilamentSceneSync.cpp'
                    'Engine/Source/Runtime/FilamentBackend/Private/FilamentDiagnostics.cpp'
                    'Engine/Source/Runtime/FilamentBackend/Private/FilamentRenderBackend.cpp'
                )
            }
            Platform=@{
                Windows=@{}
                Android=@{
                    References=@('JetEngineCore')
                }
            }
        }
        @{
            Name='FilamentBackendTests'
            Owner='FilamentBackend'
            Platforms=@('Windows','Android')
            Common=@{
                Includes=@(
                    'Engine/Tests'
                    'Engine/Source/Runtime/Core/Public'
                    'Engine/Source/Runtime/RenderBackend/Public'
                    'Engine/Source/Runtime/FilamentBackend/Public'
                )
                References=@('JetEngineCore','FilamentBackend')
                Sources=@(
                    'Engine/Tests/TestMain.cpp'
                    'Engine/Source/Runtime/FilamentBackend/Tests/FilamentNoopDeviceTests.cpp'
                    'Engine/Source/Runtime/FilamentBackend/Tests/FilamentResourceManagerTests.cpp'
                    'Engine/Source/Runtime/FilamentBackend/Tests/FilamentSceneSyncTests.cpp'
                )
            }
            Platform=@{
                Windows=@{
                    Type='Application'
                    OutputName='JetEngineSandboxFilamentBackendTests'
                }
                Android=@{
                    Type='NativeExecutable'
                    OutputName='FilamentBackendTests'
                    StableOutputKey='FilamentBackendTests'
                    AllowedReferences=@('JetEngineCore','FilamentBackend')
                }
            }
        }
    )
}
