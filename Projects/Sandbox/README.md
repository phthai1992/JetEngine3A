# Sandbox

Scope: independent game consumer. Owner: Sandbox. Reviewed: 2026-11-12.

Sandbox implements the canonical LevelStreaming application with its own
factories/types/codecs/content (and retains helper game classes in the `Sandbox` static library for headless unit tests). Its technical scene has 194 drawables plus an
invisible viewpoint. Managed behavior includes WASD at 0.35 units/second, Space up at 0.12; pointer/touch in XY; a horizontal time oscillator. Other visuals default to
updates disabled. Concrete interpretation remains project-owned.

## Composition and identity

Project.psd1 schema 3 selects the checked LevelStreaming application. DefaultEngine.ini selects DefaultEntry plus RoomA;
AlternateEntry has its own AssetId and starts RoomB. Five packaged Level roots,
27 technical assets and two shader recipes include manual targets without cooked
World wrappers.

GetLevelManager is reacquired each callback. Session score/cycle data survives main
opens; population references rebind only through new publication. Old manager/ref
values never silently acquire replacement authority. Full reset creates a new game.
W preloads RoomB, S discards/unloads, Space activates, A hides and D shows it in
LevelStreaming. Visibility changes extraction while preserving updates/member flags.

## Build and verification

Follow [BUILD.md](../../Docs/Build/BUILD.md)
and [authoring.md](../../Docs/Guides/authoring.md). Windows builds emit to
`Binaries/Win64/{Debug,Release}` and Android builds emit to
`Binaries/Android/arm64-v8a/{Debug,Release}/JetEngineSandbox.apk`.
Its project-owned content checker registers real codecs without gameplay construction.
Opt-in resource/lifecycle probes verify actual packet/fence/upload and host actions.
No physical/OS-window/thermal acceptance is inferred from compilation or diagnostics.

## Module ownership

Sandbox owns sample-specific viewpoint/input rules and selection of its cooked scene.

## Module contract

The owning [contract source](Source/Sandbox/Public/SandboxGameInstance.h) defines the callable surface and lifetime.

## Module errors

Failed content/session startup propagates failure. Loading resources are not reported as rendered; closed World scopes reject new requests.

## Module compatibility

The project selects assets purely by authored IDs and adds no project literals to generic Renderer/Launcher code. Dual-scope content isolation is verified in C++ tests using `Sandbox` and the synthetic `FixtureAlt` fixture. Authority: [accepted decision](../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).

## Authored component codec (T083-T085)

The LevelStreaming application and host checker share the real `sandbox.health`
component codec, dataVersion 1, with exactly one `maximum` field (integer 1..10000).
Pure decode reserves settings in PlanDecodeContext and declares no assets;
construct copies the checked value into the project-owned component. Saved
updateEnabled remains explicit. Checkers validate component/graph/camera and native
admission through production preflight with gameplayConstructors=0.

## Opt-in component scenario

Set JETENGINE_COMPONENT_PROBE=1 on Windows or debug.jetengine.component_probe=1
on Android diagnostic builds, using the LevelStreaming composition. The application
opens the separately cataloged [ComponentsEntry](Content/Levels/ComponentsEntry.jetlevel)
only for this opt-in. The original default Level and World migration inputs remain.
Resource and component probe flags are mutually exclusive.

The project-owned probe uses public component APIs with SandboxPlayer and
SandboxDestructible: health events, 100 fresh keyed mutation cycles, four mesh
parts, explicit camera selection/removal, streamed population cleanup and a real
host surface reload. Actual hook counters and copied store/resource census are
separate witnesses. It waits for observed readiness/reload/fence drain and cannot
report completion merely because a frame count elapsed. Headless tests exercise
the scenario with a graphics stand-in; the probe waits for one fixed
post-close submission watermark while newer empty frames may continue submitting;
packet/retiring ownership must also drain. It never substitutes elapsed time or a
logical census for fence completion.

Use [authoring.md](../../Docs/Guides/authoring.md) for
registration, checked Pending/Ready access, runtime removal, explicit Level-v3/v4,
sectioned meshes, and `.jetmodel` authoring.

Authority: [ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).
