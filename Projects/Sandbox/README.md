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
-Scope Native -CompositionProfile LevelStreaming -Project Sandbox`. Android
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
