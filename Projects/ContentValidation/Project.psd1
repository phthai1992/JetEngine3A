@{
    CookSource='Projects/ContentValidation/Content/Source/Scene.jetsrc';ShaderRoot='Engine/Content/Shaders/Unlit'
    SchemaVersion=2;Name='ContentValidation';Module='ContentValidation';Target='JetEngineContentValidation'
    Header='ContentValidationGameInstance.h';Factory='JetEngine::ContentValidation::CreateContentValidationGameInstance'
    ApplicationHeader='ContentValidationPlayApplication.h';ApplicationFactory='JetEngine::ContentValidation::CreateContentValidationPlayApplication'
    LevelStreamingApplicationHeader='ContentValidationLevelStreamingApplication.h';LevelStreamingApplicationFactory='JetEngine::ContentValidation::CreateContentValidationLevelStreamingApplication'
    LevelStreamingCookSources=@(@{Key='scene';Source='Content/Source/Scene.jetsrc'})
    AdditionalWorldRoots=@('Content/Worlds/Alternate.jetworld')
    Title='JetEngine Content Validation';ApplicationId='com.jetengine.contentvalidation'
    PublicRoot='Projects/ContentValidation/Source/ContentValidation/Public'
}
