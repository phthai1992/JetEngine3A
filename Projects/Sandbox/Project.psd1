@{
    ShaderRoot='Engine/Content/Shaders/Unlit'
    SchemaVersion=3;Name='Sandbox';Module='Sandbox';Target='JetEngineSandbox'
    Header='SandboxGameInstance.h';Factory='JetEngine::Sandbox::CreateSandboxGameInstance'
    ApplicationHeader='SandboxPlayApplication.h';ApplicationFactory='JetEngine::Sandbox::CreateSandboxPlayApplication'
    LevelStreamingApplicationHeader='SandboxLevelStreamingApplication.h';LevelStreamingApplicationFactory='JetEngine::Sandbox::CreateSandboxLevelStreamingApplication'
    AdditionalLevelRoots=@('Content/Levels/AlternateEntry.jetlevel', 'Content/Levels/ResourcesEntry.jetlevel', 'Content/Levels/RoomA.jetlevel', 'Content/Levels/RoomB.jetlevel', 'Content/Levels/ComponentsEntry.jetlevel')
    OptInSectionedLevelRoots=@('Content/Levels/MeshSectionsEntry.jetlevel')
    OptInModelLevelRoots=@('Content/Levels/MeshModelEntry.jetlevel', 'Content/Levels/ModelsEntry.jetlevel', 'Content/Levels/ModelsStream.jetlevel', 'Content/Levels/GltfShowcaseEntry.jetlevel', 'Content/Levels/PbrShowcaseEntry.jetlevel')
    Title='JetEngine Sandbox';ApplicationId='com.jetengine.sandbox'
    PublicRoot='Projects/Sandbox/Source/Sandbox/Public'
}
