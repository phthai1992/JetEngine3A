# ContentValidation

An independently selected game consumer of the shared engine. Project.psd1
declares its factory, application identity and generated typed startup content.
Its authored Scene.jetsrc produces a quad, texture and material distinct from
Sandbox's triangle through the native AssetCooker. World open issues scoped
asynchronous demands; World close releases them and prevents late delivery.

The game creates132 drawable records plus one viewpoint. The renderer uses the
declared UnlitTextured recipe, indexed geometry, RGBA8 texture/sampler and two
independent uniform batches. CPU Ready and actual GPU Resident are separate.
Native content tests record complete submission, lifecycle and capped-profile
counters; visual acceptance requires inspecting the captured frame separately.

Generate the Windows solution with Scripts/Build/Windows/GenerateJetEngineSolution.ps1;
build JetEngineContentValidation in Debug, Release or Automation. Build Android
with Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Project ContentValidation
-Configuration Debug (or Release). Generated composition and cooked bytes stay
under ignored Intermediate, DerivedData and staged build outputs.

## Managed composition

Pass `-CompositionProfile PlayObjects` to select
CreateContentValidationPlayApplication from ContentValidationPlayApplication.h.
The source creates a fresh ContentValidationPlayGame for each session. Legacy
remains the default. Both share the Engine, Framework and production Launcher.
Follow the [Framework guide](../../Framework/Source/GameFramework/README.md).

The managed game explicitly registers its still, input and time types and
creates132 visuals plus an invisible viewpoint. Its input mover independently
maps A/D to X at0.22 units/second and W/S to Z at0.18; Space nudges forward at0.09. Mouse and touch deltas
steer in XZ. A separate target oscillates vertically with elapsed time. All
other visuals have updates disabled. An ordinary manager demonstrates pending
creation, typed borrow Use, removal and expiry, including old-World rejection
after replacement. These rules live entirely in this project.

```powershell
./Scripts/Build/Windows/GenerateJetEngineSolution.ps1 -CompositionProfile PlayObjects
# Build Build/Windows/PlayObjects/JetEngine.sln, target JetEngineContentValidation.
./Scripts/Build/Android/BuildJetEngineAndroid.ps1 -Project ContentValidation -Configuration Debug -CompositionProfile PlayObjects
```

Managed Windows outputs use Binaries/Win64/PlayObjects/<configuration>.
Android uses Binaries/Android/arm64-v8a/PlayObjects and isolated generated/cache/
staging roots. Its ID is com.jetengine.contentvalidation.playobjects, with
.debug added for Debug. Run the native inventory with the same project/profile
before using a production probe; it records the selected source and artifact
hashes. A complete draw count and a visual Ready observation are distinct from
inspection of an actual captured frame.

<!-- module-contract-v1 -->
## Module ownership

ContentValidation owns the independent textured/indexed consumer and its project-selected cooked inputs.

## Module contract

The owning [contract source](Source/ContentValidation/Public/ContentValidationGameInstance.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Content failure propagates through game/session startup; pending GPU resources are loading rather than silently replaced by built-in geometry.

## Module compatibility

It builds against the same generic engine sources as Sandbox and keeps project content/types outside Renderer, backend and generic Launcher implementation. Authority: [accepted decision](../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).

## Feature012 Phase 1 prototype setup

`ContentValidationWorldLevelPrototypeHost` is this project's Windows-only parser
harness with six TOML 1.0 checks. `ContentValidationLevelPrototypeTests` builds on
both compiler graphs and calls `CreateContentValidationPlayApplication`, using
ContentValidation's own catalog and real 133-entity game/manager path through the
test-only headless driver. It checks the existing population, stable World
identity across frames and checked shutdown. The validation runner supplies the
project-owned technical fixtures.

Host and native harnesses have separate source/output roots and are not shipping
library/launcher dependencies. The parser root belongs only to the host target;
Android and ordinary game headers receive none. The existing validation runner
registers both seats for Legacy/PlayObjects, with host-only Android exclusions.
Build/header evidence and actual Android execution remain separate.

Saved-population/load-unload behavior remains T008. This smoke cannot satisfy
the two-consumer gate T009 or justify shared SceneFramework extraction. See
[Feature012 tasks](../../specs/012-world-level-streaming/tasks.md) and
[ADR-0025](../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md).


## Saved startup with LevelStreaming

Schema-2 Project.psd1 preserves the Legacy/PlayObjects factories and selects a separate checked LevelStreaming application. Config/DefaultEngine.ini is the startup authority. Default loads persistent Common plus RoomA, with RoomB declared and unloaded; AdditionalWorldRoots includes Alternate and Resources. Alternate starts Common plus authored RoomB. All three Worlds and every declared Level/technical dependency are cooked into the counted catalog. Edit INI and regenerate/package to change startup; no C++ placement change is required.

WorldLevelTool validates source/sidecar/config pairs; create-starter refuses the populated sample. The new profile uses an explicit project codec with constructor configuration. Existing gameplay classes and profiles remain independent. Run `Tests/Validation/run-validation.ps1 -Platform Windows -Configuration All -Scope Native -CompositionProfile LevelStreaming -Project ContentValidation` for native/header evidence. Android uses Debug/Release with `-DeviceKind MuMu -DeviceSerial 127.0.0.1:16768 -AdbServerPort 5061` on the selected emulator. Additive load/unload, recovery, preload/visibility and resource probes are implemented; physical/OS-window-loss observations remain separate.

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
