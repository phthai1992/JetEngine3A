@{
    CookSource='Projects/ContentValidation/Content/Source/Scene.jetsrc';ShaderRoot='Engine/Content/Shaders/Unlit'
    SchemaVersion=3;Name='ContentValidation';Module='ContentValidation';Target='JetEngineContentValidation'
    Header='ContentValidationGameInstance.h';Factory='JetEngine::ContentValidation::CreateContentValidationGameInstance'
    ApplicationHeader='ContentValidationPlayApplication.h';ApplicationFactory='JetEngine::ContentValidation::CreateContentValidationPlayApplication'
    LevelStreamingApplicationHeader='ContentValidationLevelStreamingApplication.h';LevelStreamingApplicationFactory='JetEngine::ContentValidation::CreateContentValidationLevelStreamingApplication'
    LevelStreamingCookSources=@(@{Key='scene';Source='Content/Source/Scene.jetsrc'},@{Key='stream01';Source='Content/Source/Streaming01.jetsrc'},@{Key='stream02';Source='Content/Source/Streaming02.jetsrc'},@{Key='stream03';Source='Content/Source/Streaming03.jetsrc'},@{Key='stream04';Source='Content/Source/Streaming04.jetsrc'},@{Key='stream05';Source='Content/Source/Streaming05.jetsrc'},@{Key='stream06';Source='Content/Source/Streaming06.jetsrc'},@{Key='stream07';Source='Content/Source/Streaming07.jetsrc'},@{Key='stream08';Source='Content/Source/Streaming08.jetsrc'})
    AdditionalLevelRoots=@('Content/Levels/AlternateEntry.jetlevel', 'Content/Levels/ResourcesEntry.jetlevel', 'Content/Levels/RoomA.jetlevel', 'Content/Levels/RoomB.jetlevel', 'Content/Levels/ComponentsEntry.jetlevel')
    OptInSectionedCookSources=@(
        @{Key='assembly_frame';Source='Content/Source/AssemblyMatFrame.jetsrc'},
        @{Key='assembly_panel';Source='Content/Source/AssemblyMatPanel.jetsrc'},
        @{Key='assembly_beacon';Source='Content/Source/AssemblyMatBeacon.jetsrc'},
        @{Key='assembly_shell';Source='Content/Source/AssemblyShell.jetsrc'}
    )
    OptInSectionedLevelRoots=@('Content/Levels/MeshSectionsEntry.jetlevel')
    OptInModelCookSources=@()
    OptInModelLevelRoots=@('Content/Levels/MeshModelEntry.jetlevel', 'Content/Levels/ModelsEntry.jetlevel', 'Content/Levels/ModelsStream.jetlevel')
    Title='JetEngine Content Validation';ApplicationId='com.jetengine.contentvalidation'
    PublicRoot='Projects/ContentValidation/Source/ContentValidation/Public'
}
