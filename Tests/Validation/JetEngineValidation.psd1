@{
    SchemaVersion = 1
    # Compiled separately by the ordinary-header checker; never shipping sources.
    GameFrameworkCompileContracts = @{
        Positive=@('level-manager-authoring.cpp','component-authoring.cpp','mesh-model-authoring.cpp','mesh-slot-authoring.cpp')
        ExpectedFailure=@('invalid-level-manager-native.cpp','invalid-level-manager-world-construction.cpp','invalid-component-inherited-metadata.cpp','invalid-component-native.cpp','invalid-component-unbound.cpp','invalid-mesh-model-native.cpp','invalid-mesh-model-provider.cpp','invalid-mesh-slot-access.cpp')
    }
    Configurations = @{ Windows=@('Debug','Release','Automation'); Android=@('Debug','Release') }
    FixtureChecks = @(
        # Assessor/runner controls are host fixtures on both selections. They
        # never launch production, install packages or choose/contact a device.
        @{Id='ComponentWindowsEvidence';Script='Tests/Integration/component-production-windows.ps1';Arguments=@('-RunSelfTests')}
        @{Id='ComponentAndroidEvidence';Script='Tests/Integration/component-production-android.ps1';Arguments=@('-RunSelfTests')}
        @{Id='ComponentCooker';Script='Tests/Integration/component-cooker.ps1';Arguments=@();Platforms=@('Windows');RequiresHostTools=$true}
        @{Id='ComponentCookerAndroid';Script='Tests/Integration/component-cooker.ps1';Arguments=@('-Platform','Android');Platforms=@('Android');RequiresHostTools=$true}
        @{Id='LevelMigration';Script='Tests/Integration/level-migration.ps1';Arguments=@();Platforms=@('Windows');RequiresHostTools=$true}
        @{Id='LevelCentricProductionFixtures';Script='Tests/Integration/level-centric-production-fixtures.ps1';Arguments=@()}
        @{Id='LevelCentricCooker';Script='Tests/Integration/level-centric-cooker.ps1';Arguments=@();Platforms=@('Windows');RequiresHostTools=$true}
        @{Id='LevelCentricCookerAndroid';Script='Tests/Integration/level-centric-cooker.ps1';Arguments=@('-Platform','Android');Platforms=@('Android');RequiresHostTools=$true}
        @{Id='MeshModelCooker';Script='Tests/Integration/mesh-model-cooker.ps1';Arguments=@();Platforms=@('Windows');RequiresHostTools=$true}
        @{Id='MeshModelCookerAndroid';Script='Tests/Integration/mesh-model-cooker.ps1';Arguments=@('-Platform','Android');Platforms=@('Android');RequiresHostTools=$true}
        @{Id='MeshModelWindowsEvidence';Script='Tests/Integration/mesh-model-production-windows.ps1';Arguments=@('-RunSelfTests')}
        @{Id='MeshModelAndroidEvidence';Script='Tests/Integration/mesh-model-production-android.ps1';Arguments=@('-RunSelfTests')}
        @{Id='LevelStreamingWindowsEvidence';Script='Tests/Integration/level-streaming-production-windows.ps1';Arguments=@('-RunSelfTests')}
        @{Id='LevelStreamingAndroidEvidence';Script='Tests/Integration/level-streaming-production-android.ps1';Arguments=@('-RunSelfTests')}
        @{Id='WorldLevelCooker';Script='Tests/Integration/world-level-cooker.ps1';Arguments=@();Platforms=@('Windows');RequiresHostTools=$true}
        @{Id='WorldLevelStartup';Script='Tests/Integration/world-level-startup.ps1';Arguments=@();Platforms=@('Windows');RequiresHostTools=$true}
        @{Id='MeshSectionsOptIn';Script='Tests/Integration/mesh-sections-optin.ps1';Arguments=@();Platforms=@('Windows');RequiresHostTools=$true}
        @{ Id='PlayWindowsProductionEvidence'; Script='Tests/Integration/playobject-production-windows.ps1'; Arguments=@('-RunSelfTests') }
        @{ Id='PlayAndroidProductionEvidence'; Script='Tests/Integration/playobject-production-android.ps1'; Arguments=@('-RunSelfTests') }
        @{ Id='P2LiveEvidence'; Script='Tests/Validation/test-p2-live-evidence.ps1'; Arguments=@() }
        @{ Id='ModuleDocumentation'; Script='Tests/Validation/export-module-views.ps1'; Arguments=@('-RunFixtureTests') }
        @{ Id='Foundation'; Script='Tests/Architecture/verify-foundation-boundary.ps1'; Arguments=@('-RequireProductionEntry','-RunFixtureTests') }
        @{ Id='Vocabulary'; Script='Tests/Architecture/verify-world-vocabulary.ps1'; Arguments=@('-RunFixtureTests') }
        @{ Id='Governance'; Script='Tests/Architecture/verify-forge-math-governance.ps1'; Arguments=@() }
        @{ Id='GeneratedOutput'; Script='Tests/Architecture/verify-generated-output.ps1'; Arguments=@() }
        @{ Id='ModuleDependencies'; Script='Tests/Architecture/verify-module-dependencies.ps1'; Arguments=@('-RunFixtureTests') }
        @{ Id='EvidenceProtocol'; Script='Tests/Validation/test-evidence.ps1'; Arguments=@() }
        @{ Id='ValidationReuse'; Script='Tests/Validation/test-validation-reuse.ps1'; Arguments=@(); Platforms=@('Windows') }
        @{ Id='CookedFixtures'; Script='Tests/Content/test-cooked-fixtures.ps1'; Arguments=@() }
        @{ Id='AndroidGpuPreset'; Script='Tests/Integration/android-graphics-preset.ps1'; Arguments=@(); Platforms=@('Android') }
        @{ Id='AndroidPrerequisites'; Script='Tests/Integration/android-prerequisite-validation.ps1'; Arguments=@(); Platforms=@('Android') }
        @{ Id='AndroidPackage'; Script='Tests/Integration/android-package-validation.ps1'; Arguments=@('-RunSelfTests'); Platforms=@('Android') }
    )
    Suites = @(
        @{Id='SandboxLevelEntry';Owner='Sandbox';Windows='SandboxLevelEntryTests';Android='SandboxLevelEntryTests';Kind='Tests'}
        @{Id='ContentValidationLevelEntry';Owner='ContentValidation';Windows='ContentValidationLevelEntryTests';Android='ContentValidationLevelEntryTests';Kind='Tests'}
        @{Id='SandboxLevelEntryHost';Owner='Sandbox';Windows='SandboxLevelEntryHost';Kind='Tests';AndroidNotApplicable='Level-entry fixture preparation is a Windows host tool.'}
        @{Id='ContentValidationLevelEntryHost';Owner='ContentValidation';Windows='ContentValidationLevelEntryHost';Kind='Tests';AndroidNotApplicable='Level-entry fixture preparation is a Windows host tool.'}
        @{Id='SandboxLevelStreamingContentCheck';Owner='Sandbox';Windows='SandboxLevelStreamingContentCheck';Kind='Tests';AndroidNotApplicable='Production codec checking is a Windows host program.'}
        @{Id='ContentValidationLevelStreamingContentCheck';Owner='ContentValidation';Windows='ContentValidationLevelStreamingContentCheck';Kind='Tests';AndroidNotApplicable='Production codec checking is a Windows host program.'}
        @{Id='SceneFrameworkTests';Owner='SceneFramework';Windows='SceneFrameworkTests';Android='SceneFrameworkTests';Kind='Tests'}
        @{Id='WorldLevelToolTests';Owner='WorldLevelTool';Windows='WorldLevelToolTests';Kind='Tests';AndroidNotApplicable='Source authoring is host-only.'}
        @{Id='SandboxLevelPrototypeSetup';Owner='Sandbox';Windows='SandboxLevelPrototypeTests';Android='SandboxLevelPrototypeTests';Kind='Tests'}
        @{Id='SandboxPrototypeHostParser';Owner='Sandbox';Windows='SandboxWorldLevelPrototypeHost';Kind='Tests';AndroidNotApplicable='Pinned source parser is a Windows host tool; Android consumes cooked data only.'}
        @{Id='ContentValidationLevelPrototypeSetup';Owner='ContentValidation';Windows='ContentValidationLevelPrototypeTests';Android='ContentValidationLevelPrototypeTests';Kind='Tests'}
        @{Id='ContentValidationPrototypeHostParser';Owner='ContentValidation';Windows='ContentValidationWorldLevelPrototypeHost';Kind='Tests';AndroidNotApplicable='Pinned source parser is a Windows host tool; Android consumes cooked data only.'}
        @{ Id='GameFrameworkTests'; Owner='GameFramework'; Windows='GameFrameworkTests'; Android='GameFrameworkTests'; Kind='Tests' }
        @{ Id='GameFrameworkPublicContract'; Owner='GameFramework'; Windows='GameFrameworkPublicContractCompile'; Android='GameFrameworkPublicContractCompile'; Kind='Compile'; Oracles=@('V22','V26') }
        @{ Id='ObjectRuntimeTests'; Owner='ObjectRuntime'; Windows='ObjectRuntimeTests'; Android='ObjectRuntimeTests'; Kind='Tests' }
        @{ Id='WorldTests'; Owner='World'; Windows='WorldTests'; Android='JetEngineWorldTests'; Kind='Tests' }
        @{ Id='RenderCoreTests'; Owner='RenderCore'; Windows='RenderCoreTests'; Android='RenderCoreTests'; Kind='Tests' }
        @{ Id='RendererTests'; Owner='Renderer'; Windows='RendererTests'; Android='RendererTests'; Kind='Tests' }
        @{ Id='RuntimeTests'; Owner='EngineRuntime'; Windows='JetEngineRuntimeTests'; Android='JetEngineRuntimeTests'; Kind='Tests' }
        @{ Id='CombinedTests'; Owner='EngineRuntime'; Windows='JetEngineTests'; Android='JetEngineTests'; Kind='Tests' }
        @{ Id='HeadlessHostTests'; Owner='EngineRuntime'; Windows='HeadlessHostTests'; Android='HeadlessHostTests'; Kind='Tests' }
        @{ Id='FoundationHostTests'; Owner='Launcher'; Windows='FoundationHostTests'; Android='FoundationHostTests'; Kind='Tests' }
        @{ Id='ForgeBackendTests'; Owner='ForgeBackend'; Windows='ForgeBackendTests'; Kind='Tests'; AndroidNotApplicable='Native backend test target uses Windows foundation linkage; actual Android backend is covered by APK lifecycle checks.' }
        @{ Id='CoreMathTests'; Owner='Core'; Android='JetEngineCoreMathTests'; Kind='Tests'; WindowsNotApplicable='The same math sources execute inside CombinedTests on Windows.' }
        @{ Id='PublicContract'; Owner='Sandbox'; Windows='SandboxPublicContractCompile'; Android='SandboxPublicContractCompile'; Kind='Compile' }
        @{ Id='AssetFormatTests'; Owner='Asset'; Windows='AssetFormatTests'; Android='AssetFormatTests'; Kind='Tests' }
        @{ Id='ForgeRetirementTests'; Owner='ForgeBackend'; Windows='ForgeRetirementTests'; Android='ForgeRetirementTests'; Kind='Tests' }
        @{ Id='PlatformTests'; Owner='Platform'; Windows='PlatformTests'; Android='PlatformTests'; Kind='Tests' }
        @{ Id='FilamentBackendTests'; Owner='FilamentBackend'; Windows='FilamentBackendTests'; Android='FilamentBackendTests'; Kind='Tests' }
    )
    P1RequiredLegs = @(
        @{ Id='US1.NativeInventory'; State='Implemented' }
        @{ Id='US1.CompilerIncludes'; State='Implemented' }
        @{ Id='US2.NumericAndGpu'; State='ExternalEvidence' }
        @{ Id='US3.ObjectAuthorityAndDomain'; State='ExternalEvidence' }
        @{ Id='US4.ProductionEvents'; State='ExternalEvidence' }
        @{ Id='US5.TwoProjectContent'; State='ExternalEvidence' }
    )
    P2RequiredLegs = @(
        'World.Curves','Scheduling.RaceOracles','Publication.Leases',
        'Diagnostics.Retention','Native.Parity','Live.Windows','Live.Android',
        'Lifecycle.Windows','Lifecycle.Android','Maintenance.Views'
    )
}
