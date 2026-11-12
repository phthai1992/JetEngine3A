# Sandbox

Scope: independent game consumer. Owner: Sandbox. Reviewed: 2026-11-12.

Sandbox implements Legacy, eager PlayObjects and LevelStreaming with its own
factories/types/codecs/content. Its technical scene has 194 drawables plus an
invisible viewpoint. Managed behavior includes WASD at 0.35 units/second, Space up at 0.12; pointer/touch in XY; a horizontal time oscillator. Other visuals default to
updates disabled. Concrete interpretation remains project-owned.

## Composition and identity

Project.psd1 schema 3 retains Legacy/PlayObjects factories and selects the checked
LevelStreaming application. DefaultEngine.ini selects DefaultEntry plus RoomA;
AlternateEntry has its own AssetId and starts RoomB. Five packaged Level roots,
27 technical assets and two shader recipes include manual targets without cooked
World wrappers. Original Worlds/Common/leaves and IDs remain migration inputs.

GetLevelManager is reacquired each callback. Session score/cycle data survives main
opens; population references rebind only through new publication. Old manager/ref
values never silently acquire replacement authority. Full reset creates a new game.
W preloads RoomB, S discards/unloads, Space activates, A hides and D shows it in
LevelStreaming. Visibility changes extraction while preserving updates/member flags.

## Build and verification

Follow [Windows](../../Docs/Build/Windows.md), [Android](../../Docs/Build/Android.md)
and [authoring/migration](../../Docs/Guides/level-authoring-and-migration.md), selecting
`-Project Sandbox` and the intended composition. Legacy omits the profile output
segment; PlayObjects/LevelStreaming have isolated binaries/packages/receipts.
Its project-owned content checker registers real codecs without gameplay construction.
Opt-in resource/lifecycle probes verify actual packet/fence/upload and host actions;
historical Windows/MuMu scope is in the [history register](../../specs/README.md).
No physical/OS-window/thermal acceptance is inferred from compilation or diagnostics.

## Module ownership

Sandbox owns sample-specific viewpoint/input rules and selection of its cooked scene.

## Module contract

The owning [contract source](Source/Sandbox/Public/SandboxGameInstance.h) defines the callable surface and lifetime.

## Module errors

Failed content/session startup propagates failure. Loading resources are not reported as rendered; closed World scopes reject new requests.

## Module compatibility

The project consumes the same engine as ContentValidation, selects assets by authored
IDs and adds no project literals to generic Renderer/Launcher code. Authority: [accepted decision](../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).

## Authored component codec (T083-T085)

The LevelStreaming application and host checker share the real `sandbox.health`
component codec, dataVersion 1, with exactly one `maximum` field (integer 1..10000).
Pure decode reserves settings in PlanDecodeContext and declares no assets;
construct copies the checked value into the project-owned component. Saved
updateEnabled remains explicit. Checkers validate component/graph/camera and native
admission through production preflight with gameplayConstructors=0.
See [authoring evidence](../../specs/014-playobject-components/evidence/authored-components.md);
current [platform evidence](../../specs/014-playobject-components/evidence/platform-matrix.md)
retains its actual scope.

## Opt-in component scenario (T086–T092)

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
the scenario with a graphics stand-in; separate [production evidence](../../specs/014-playobject-components/evidence/production.md)
records actual application/GPU/surface observations. The probe waits for one fixed
post-close submission watermark while newer empty frames may continue submitting;
packet/retiring ownership must also drain. It never substitutes elapsed time or a
logical census for fence completion.

Use the [component authoring guide](../../Docs/Guides/component-authoring.md) for
registration, checked Pending/Ready access, runtime removal and explicit Level-v3
authoring. Root replacement and material sections/slots remain unsupported.

## Accepted mesh/model target (ADR-0028)

**Accepted target on 2026-11-12; implementation and verification pending.**

Sandbox must implement a real independently authored sectioned mesh/model consumer through the shared public path, then the new Windows/MuMu evidence protocol. Existing Sandbox component delivery is not that new consumer proof. Model-specific engine branches and old-log relabeling remain prohibited.

Authority: [ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Detailed [Feature 015 contracts](../../specs/015-mesh-model-composition/contracts/README.md) and [implementation plan](../../specs/015-mesh-model-composition/plan.md) define the new target and remaining gates.
