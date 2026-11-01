# Authored Windows toolchain/packaging overlay. Resolve through ResolveJetEngineBuildGraph.ps1.
@{
    'Catalog' = 'Scripts/Build/JetEngineModules.psd1'
    'CatalogSchemaVersion' = 1
    'Configurations' = @{
        'Automation' = @{
            'Defines' = @(
                'JETENGINE_AUTOMATION'
                'AUTOMATED_TESTING'
                'JETENGINE_ENABLE_THREAD_VALIDATION=1'
                'JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=1'
                'JETENGINE_ENABLE_AUTOMATION=1'
                'D3D12_AGILITY_SDK_VERSION=715'
            )
            'Optimize' = $true
        }
        'Debug' = @{
            'Defines' = @(
                'JETENGINE_DEBUG'
                'JETENGINE_ENABLE_THREAD_VALIDATION=1'
                'JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=1'
                'JETENGINE_ENABLE_AUTOMATION=0'
                'D3D12_AGILITY_SDK_VERSION=715'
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
                'D3D12_AGILITY_SDK_VERSION=715'
            )
            'Optimize' = $true
        }
    }
    'Foundation' = @{
        'Commit' = '7443530ef7e888771f307de74b7872becfd64450'
        'FslTargets' = 'Engine/Foundation/TheForge/Common_3/Tools/ForgeShadingLanguage/VS/fsl.targets'
        'MathGatewayIncludeRoot' = 'Engine/Source/Runtime'
        'MathIncludeRoot' = 'Engine/Foundation/TheForge'
        'OsProject' = 'Engine/Foundation/TheForge/Examples_3/Unit_Tests/PC_VS2019/Libraries/OS/OS.vcxproj'
        'RendererProject' = 'Engine/Foundation/TheForge/Examples_3/Unit_Tests/PC_VS2019/Libraries/Renderer/Renderer.vcxproj'
        'Toolset' = 'v142'
    }
    'Platform' = 'x64'
    'SolutionName' = 'JetEngine'
}
