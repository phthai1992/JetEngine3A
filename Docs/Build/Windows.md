# Windows build and execution

Scope: native Windows workflows. Owner: build maintainers. Reviewed: 2026-11-29.

Use Windows PowerShell 5.1, Visual Studio MSVC C++ x64 / Windows SDK, CMake/Ninja,
Vulkan 1.1+ runtime, and the prebuilt Google Filament `DerivedData` cache
(`Scripts/Build/BuildFilamentFoundation.ps1`). The [checker](../../Scripts/Build/Windows/VerifyFoundationPrerequisites.ps1)
reports missing inputs. Windows generation requires no Android tools.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tests/Validation/run-validation.ps1 -Platform Windows -Configuration Debug -Scope Native -CompositionProfile LevelStreaming -Project Sandbox
```

The runner generates `Build/Windows/LevelStreaming/JetEngine.sln`, builds the
solution when its receipt is stale and executes the selected catalog suites.
The solution contains both production projects; each receives its own build receipt.
Matching common suite execution can be shared between project selections while
each application retains its own composition/artifact binding. Results and command
durations are written under Saved.

Use `-SuiteIds WorldTests` for one suite or `-Module EngineRuntime` for the owner and
its dependent-consumer suites during development. Omit selectors for the full
inventory. `-List` inspects the selection, `-Fresh` bypasses prior validation caches,
and `-SkipBuild` requires a valid existing receipt. The [validation guide](../Validation/README.md)
describes complete matrices, resumption and the limits of focused results.

Legacy remains the single-runner default; PlayObjects selects eager managed
authoring. Specify the profile/project explicitly in repeatable commands.
Debug/Release/Automation retain separate binaries, cooked data and receipts.

For manual builds, run `Scripts/Build/Windows/GenerateJetEngineSolution.ps1` with the
selected CompositionProfile, then select JetEngineSandbox or JetEngineContentValidation
in the generated solution. Unchanged generated project/header bytes retain their
timestamps. Executables use `Binaries/Win64/<profile>/<configuration>` (Legacy omits
profile). Run from staged runtime output so cooked/shader paths resolve. The
[staging script](../../Scripts/Build/Windows/StageFoundationRuntime.ps1) participates
in the build; do not manually mix old package data.

Core math runs in the same inventory; convention cases cover radians, column-vector
TRS/parent composition, explicit initialization and tolerant comparison. The focused
[math suite](../../Engine/Source/Runtime/Core/Tests) is selected by that runner.
Use [authoring](../Guides/level-authoring-and-migration.md) for source workflows.
All generated outputs remain ignored/disposable.
