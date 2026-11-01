@{
    LegacyGraphSchemaVersion = 1
    # Fixture manifest for verify-foundation-boundary.ps1. Only the fields the
    # ObjectRuntime edge check reads are present.
    Projects = @(
        @{ Name='ObjectRuntime'; Type='StaticLibrary'; Sources=@('Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp'); Includes=@('Engine/Source/Runtime/Core/Public','Engine/Source/Runtime/ObjectRuntime/Public'); References=@('JetEngineCore','World') }
        @{ Name='ObjectRuntimeTests'; Type='Application'; Sources=@('Engine/Tests/TestMain.cpp'); Includes=@('Engine/Tests','Engine/Source/Runtime/Core/Public','Engine/Source/Runtime/ObjectRuntime/Public'); References=@('JetEngineCore','ObjectRuntime') }
    )
}
