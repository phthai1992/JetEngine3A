# Windows build and execution

Scope: native Windows workflows. Owner: build maintainers. Reviewed: 2026-11-07.

Use Windows PowerShell 5.1, Visual Studio C++/Windows SDK and pinned foundation
dependencies. The [checker](../../Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1)
reports missing inputs. Windows generation requires no Android tools.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Scripts/Build/Windows/GenerateJetEngineSolution.ps1 -CompositionProfile LevelStreaming
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox
```

The generator emits `Build/Windows/LevelStreaming/JetEngine.sln`. Native validation
builds/runs selected catalog suites and writes source/toolchain/artifact receipts
under Saved. Substitute ContentValidation for the other consumer. Legacy is default;
PlayObjects selects eager managed authoring. Debug/Release/Automation are distinct.
Keep binaries, cooked data and receipts within their selected profile/configuration.

Manual builds select JetEngineSandbox or JetEngineContentValidation in the generated
solution. Executables use `Binaries/Win64/<profile>/<configuration>` (Legacy omits
profile). Run from staged runtime output so cooked/shader paths resolve. The
[staging script](../../Scripts/Build/Windows/StageFoundationRuntime.ps1) participates
in the build; do not manually mix old package data.

Core math runs in the same inventory; convention cases cover radians, column-vector
TRS/parent composition, explicit initialization and tolerant comparison. The focused
[math suite](../../Engine/Source/Runtime/Core/Tests) is selected by that runner.
Use [validation](../Validation/README.md) and [authoring](../Guides/level-authoring-and-migration.md)
for evidence and source workflows. All generated outputs remain ignored/disposable.
