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
            )
            'Optimize' = $true
        }
        'Debug' = @{
            'Defines' = @(
                'JETENGINE_DEBUG'
                '_ITERATOR_DEBUG_LEVEL=0'
                'JETENGINE_ENABLE_THREAD_VALIDATION=1'
                'JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=1'
                'JETENGINE_ENABLE_AUTOMATION=0'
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
            )
            'Optimize' = $true
        }
    }
    'Foundation' = @{
        'PinManifest' = 'Engine/Foundation/Revisions/filament.psd1'
        'Renderer' = 'Vulkan'
    }
    'Platform' = 'x64'
    'SolutionName' = 'JetEngine'
}
