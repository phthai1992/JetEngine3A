# Sandbox

- Project type: Sandbox
- Status: implemented typed content and native input consumer; P1 final validation remains open
- Purpose: first real consumer used to validate public Engine and Framework contracts

The Sandbox must behave like an external game project. It must not include The Forge, use private module headers, or host reusable engine implementation.

Project.psd1 selects its factory and native cooked content from Scene.jetsrc.
World open requests scoped mesh/texture/material demands asynchronously; close
releases them. Production extraction emits194 drawables (192 grid items plus
the two depth witnesses). Declared common UnlitColor shaders and indexed geometry
replace built-in geometry. The same engine/Launcher sources build ContentValidation.

Input interpretation stays here. Keyboard movement is game-owned; mouse drag
and the first selected touch activation steer the viewpoint. Ordered events
preserve a complete drag between ticks even when final held/contact state is
empty. Contact cancellation, new activations and discontinuities do not create
a position jump. No-input frames perform no viewpoint write. Source-independent
steering tests and actual source/commitment/consumer scenarios are separate.

## Managed composition

`-CompositionProfile PlayObjects` selects CreateSandboxPlayApplication from
SandboxPlayApplication.h. Its application source creates a fresh SandboxPlayGame
per session. The default profile remains Legacy. Both use the existing Launcher.
See the [Framework walkthrough](../../Framework/Source/GameFramework/README.md).

SandboxPlayGame registers its own still, input and time types. It creates194
visuals and one invisible viewpoint. The first witness moves at0.35 units/second
for WASD; Space nudges up at0.12 units/second. Mouse drag and touch deltas move it in the XY plane. The second uses a
small horizontal time oscillation. The other192 visuals have updates disabled.
The ordinary manager creates a nonvisual probe, finds it through a checked
borrow, requests removal and observes expiry. A replacement also verifies that
its retained old World rejects access. No shared dispatch edits are needed.

```powershell
./Scripts/Build/Windows/GenerateJetEngineSolution.ps1 -CompositionProfile PlayObjects
# Build Build/Windows/PlayObjects/JetEngine.sln, target JetEngineSandbox.
./Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Project Sandbox -Configuration Debug -CompositionProfile PlayObjects
```

Windows binaries are under Binaries/Win64/PlayObjects/<configuration>.
Android APK/native artifacts use Binaries/Android/arm64-v8a/PlayObjects, separate
managed caches/staging and application ID com.jetengine.sandbox.playobjects
(plus .debug for Debug). Use run-validation.ps1 with the same profile/project
to create fresh receipts before managed production probes. SkipBuild requires
matching source, factory/header, generated selection, toolchain and artifacts.

<!-- module-contract-v1 -->
## Module ownership

Sandbox owns sample-specific viewpoint/input rules and selection of its cooked scene.

## Module contract

The owning [contract source](Source/Sandbox/Public/SandboxGameInstance.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Failed content/session startup propagates failure. Loading resources are not reported as rendered; closed World scopes reject new requests.

## Module compatibility

The project consumes the same engine as ContentValidation, selects assets by authored IDs and adds no project literals to generic Renderer/Launcher code. Authority: [accepted decision](../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).

## Feature012 Phase 1 prototype setup

`SandboxWorldLevelPrototypeHost` is a Windows-only parser harness under Tools,
using the pinned host toml++ capability. Its six checks cover TOML 1.0 syntax and
rejection cases. `SandboxLevelPrototypeTests` builds on Windows and Android and
calls the existing `CreateSandboxPlayApplication` public factory, advances its
real 195-entity scene and manager through the test-only headless driver, checks
stable World identity/population and shuts down safely. The validation runner
supplies the project-owned technical fixture catalog.

These are separate verification targets and output files; neither is linked into
the shipping Sandbox library/launcher. Ordinary game headers receive no parser
root. Run the registered suites with `Tests/Validation/run-validation.ps1 -Scope
Native -Project Sandbox -CompositionProfile Legacy` (or PlayObjects) and the
desired platform/configuration. Android execution requires a selected device.

This setup is not a saved-population/load-unload implementation. T007 supplies
that project behavior; both projects must pass T009 before shared extraction.
See [Feature012 tasks](../../specs/012-world-level-streaming/tasks.md) and the
[accepted ADR](../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md).


## Saved startup with LevelStreaming

Schema-2 Project.psd1 preserves the Legacy/PlayObjects factories and selects a separate checked LevelStreaming application. Config/DefaultEngine.ini is the startup authority. Default loads persistent Common plus RoomA, with RoomB declared and unloaded; AdditionalWorldRoots includes Alternate and Resources. Alternate starts Common plus authored RoomB. All three Worlds and every declared Level/technical dependency are cooked into the counted catalog. Edit INI and regenerate/package to change startup; no C++ placement change is required.

WorldLevelTool validates source/sidecar/config pairs; create-starter refuses the populated sample. The new profile uses an explicit project codec with constructor configuration. Existing gameplay classes and profiles remain independent. Run `Tests/Validation/run-validation.ps1 -Platform Windows -Configuration All -Scope Native -CompositionProfile LevelStreaming -Project Sandbox` for native/header evidence. Android uses Debug/Release with `-DeviceKind MuMu -DeviceSerial 127.0.0.1:16768 -AdbServerPort 5061` on the selected emulator. Additive load/unload, recovery, preload/visibility and resource probes are implemented; physical/OS-window-loss observations remain separate.

## LevelStreaming resource checks

The opt-in profile packages nine namespaced technical sets plus the included
Resources World. Default/Alternate selection remains in Config/DefaultEngine.ini.
The project-owned LevelStreamingContentCheck target registers production codecs
and validates binary configuration/closure without constructing gameplay.

The diagnostic resource probe is enabled only by the native host's
JETENGINE_LEVEL_STREAMING_PROBE / debug.jetengine.level_probe flag. It exercises
the actual saved game, keeps Common alive across 120 cycles/81 combinations and
trims to the declared Common resource set. Production scripts own flag setup/
restoration and record actual GPU/fence/surface evidence. Ordinary play keeps the
probe disabled; no profile budget is increased.

## Preload and visibility controls (LevelStreaming)

W preloads RoomB as validated data with no gameplay population. S cancels or
discards RoomB; Space activates a retained plan or loads it normally. A hides
RoomB and D shows it at the next WorldTransition. Hiding preserves each member's
visibility setting and update permission and adds no lifecycle hooks. The other
additive/recovery/resource controls keep their existing behavior.
