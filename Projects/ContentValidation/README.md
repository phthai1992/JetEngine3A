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


## Level-root startup with LevelStreaming

Project.psd1 schema 3 keeps the Legacy/PlayObjects factories and selects this
project's independent checked LevelStreaming application. `[Levels]` in
Config/DefaultEngine.ini selects GameDefaultLevel. DefaultEntry opens its own
population plus RoomA; AlternateEntry has a distinct AssetId and starts RoomB.
AdditionalLevelRoots includes AlternateEntry, ResourcesEntry, RoomA and RoomB,
including manually selectable content that starts unloaded. The package contains
five Level assets, twenty-seven technical assets and two shader recipes, with
zero WorldDocument records. Edit the INI and rebuild/cook to change startup.

Original World/Common/leaf source files and identities remain preserved migration
inputs. Explicit host-only plans, real-codec validation receipts and guarded
per-file journals precede apply; there is no implicit source conversion/deletion.
An old World-root path remains explicit compatibility coverage in isolated fixtures.
Legacy and PlayObjects retain their eager factories and original field meanings.

Gameplay obtains `GetLevelManager()` inside each supported game/object callback.
OpenLevel replaces all old populations in a fresh World, including same-main
restart. LoadStreamLevel adds an included AssetId to the current World. Preload,
unload/discard, lookup/status and queued visibility use that same manager. Retain
request tokens and copied observations across frames, then reacquire the manager.
Session score/cycle data survives main opens; population references are rebound
after publication. A full session reset creates a new game and expires old access.

Run `Tests/Validation/run-validation.ps1 -Platform Windows -Configuration All
-Scope Native -CompositionProfile LevelStreaming -Project ContentValidation`. Android
uses Debug/Release on the selected MuMu, with `-DeviceKind MuMu -DeviceSerial
127.0.0.1:16768 -AdbServerPort 5061`. See the
[executable quickstart](../../specs/013-level-centric-management/quickstart.md).

## LevelStreaming resource and lifecycle checks

The project-owned LevelStreamingContentCheck registers real codecs and validates
the immutable binary package/configuration/closure without gameplay construction.
The opt-in host probe runs the actual game: data-only preload/discard/activation,
hidden-but-updating members, 120 mixed cycles over two main/two additive targets,
81 visual combinations and exact final-main resource trim. Its private marker
type is registered only in probe mode; normal play retains its existing population.

The production scripts manage probe flags, build/source/package receipts and
actual packet/fence/upload observations. Their `-Lifecycle` option additionally
holds real pending preparation while the Foundation surface reloads, performs a
native session reset in the same process and requests checked shutdown. Root-owned
diagnostics certify old manager/token rejection. Surface recreation preserves
gameplay; session reset creates fresh World/player/session state. Neither mechanism
claims OS TERM/INIT or physical-device behavior. Existing budgets remain unchanged.

## Preload and visibility controls (LevelStreaming)

W preloads RoomB as validated data with no gameplay population. S cancels or
discards RoomB; Space activates a retained plan or loads it normally. A hides
RoomB and D shows it at the next WorldTransition. Hiding preserves each member's
visibility setting and update permission and adds no lifecycle hooks. The other
additive/recovery/resource controls keep their existing behavior.
