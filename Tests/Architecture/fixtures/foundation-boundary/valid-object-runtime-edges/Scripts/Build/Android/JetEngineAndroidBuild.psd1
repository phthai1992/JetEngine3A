@{
    LegacyGraphSchemaVersion = 1
    Projects = @(
        @{ Name='ObjectRuntime'; Type='StaticLibrary'; Sources=@('Engine/Source/Runtime/ObjectRuntime/Private/ObjectTable.cpp'); Includes=@('Engine/Source/Runtime/Core/Public','Engine/Source/Runtime/ObjectRuntime/Public') }
        @{ Name='ObjectRuntimeTests'; Type='Application'; Sources=@('Engine/Tests/TestMain.cpp'); Includes=@('Engine/Tests','Engine/Source/Runtime/Core/Public','Engine/Source/Runtime/ObjectRuntime/Public'); References=@('JetEngineCore','ObjectRuntime') }
    )
}
