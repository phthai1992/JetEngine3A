@{
    CookSource='Projects/Sandbox/Content/Source/Scene.jetsrc';ShaderRoot='Engine/Content/Shaders/Unlit'
    SchemaVersion=3;Name='Sandbox';Module='Sandbox';Target='JetEngineSandbox'
    Header='SandboxGameInstance.h';Factory='JetEngine::Sandbox::CreateSandboxGameInstance'
    ApplicationHeader='SandboxPlayApplication.h';ApplicationFactory='JetEngine::Sandbox::CreateSandboxPlayApplication'
    LevelStreamingApplicationHeader='SandboxLevelStreamingApplication.h';LevelStreamingApplicationFactory='JetEngine::Sandbox::CreateSandboxLevelStreamingApplication'
    LevelStreamingCookSources=@(@{Key='scene';Source='Content/Source/Scene.jetsrc'},@{Key='stream01';Source='Content/Source/Streaming01.jetsrc'},@{Key='stream02';Source='Content/Source/Streaming02.jetsrc'},@{Key='stream03';Source='Content/Source/Streaming03.jetsrc'},@{Key='stream04';Source='Content/Source/Streaming04.jetsrc'},@{Key='stream05';Source='Content/Source/Streaming05.jetsrc'},@{Key='stream06';Source='Content/Source/Streaming06.jetsrc'},@{Key='stream07';Source='Content/Source/Streaming07.jetsrc'},@{Key='stream08';Source='Content/Source/Streaming08.jetsrc'})
    AdditionalLevelRoots=@('Content/Levels/AlternateEntry.jetlevel', 'Content/Levels/ResourcesEntry.jetlevel', 'Content/Levels/RoomA.jetlevel', 'Content/Levels/RoomB.jetlevel', 'Content/Levels/ComponentsEntry.jetlevel')
    OptInSectionedCookSources=@(
        @{Key='house_wall';Source='Content/Source/HouseMatWall.jetsrc'},
        @{Key='house_roof';Source='Content/Source/HouseMatRoof.jetsrc'},
        @{Key='house_glass';Source='Content/Source/HouseMatGlass.jetsrc'},
        @{Key='house_shell';Source='Content/Source/HouseShell.jetsrc'}
    )
    OptInSectionedLevelRoots=@('Content/Levels/MeshSectionsEntry.jetlevel')
    OptInModelCookSources=@()
    OptInModelLevelRoots=@('Content/Levels/MeshModelEntry.jetlevel', 'Content/Levels/ModelsEntry.jetlevel', 'Content/Levels/ModelsStream.jetlevel')
    Title='JetEngine Sandbox';ApplicationId='com.jetengine.sandbox'
    PublicRoot='Projects/Sandbox/Source/Sandbox/Public'
}
