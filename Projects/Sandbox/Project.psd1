@{
    CookSource='Projects/Sandbox/Content/Source/Scene.jetsrc';ShaderRoot='Engine/Content/Shaders/Unlit'
    SchemaVersion=2;Name='Sandbox';Module='Sandbox';Target='JetEngineSandbox'
    Header='SandboxGameInstance.h';Factory='JetEngine::Sandbox::CreateSandboxGameInstance'
    ApplicationHeader='SandboxPlayApplication.h';ApplicationFactory='JetEngine::Sandbox::CreateSandboxPlayApplication'
    LevelStreamingApplicationHeader='SandboxLevelStreamingApplication.h';LevelStreamingApplicationFactory='JetEngine::Sandbox::CreateSandboxLevelStreamingApplication'
    LevelStreamingCookSources=@(@{Key='scene';Source='Content/Source/Scene.jetsrc'})
    AdditionalWorldRoots=@('Content/Worlds/Alternate.jetworld')
    Title='JetEngine Sandbox';ApplicationId='com.jetengine.sandbox'
    PublicRoot='Projects/Sandbox/Source/Sandbox/Public'
}
