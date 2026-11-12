# ContentValidation

Scope: independent game consumer. Owner: ContentValidation. Reviewed: 2026-11-12.

ContentValidation implements Legacy, eager PlayObjects and LevelStreaming with its own
factories/types/codecs/content. Its technical scene has 132 drawables plus an
invisible viewpoint. Managed behavior includes A/D X at 0.22 units/second, W/S Z at 0.18, Space forward at 0.09; pointer/touch in XZ; a vertical time oscillator. Other visuals default to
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
`-Project ContentValidation` and the intended composition. Legacy omits the profile output
segment; PlayObjects/LevelStreaming have isolated binaries/packages/receipts.
Its project-owned content checker registers real codecs without gameplay construction.
Opt-in resource/lifecycle probes verify actual packet/fence/upload and host actions;
historical Windows/MuMu scope is in the [history register](../../specs/README.md).
No physical/OS-window/thermal acceptance is inferred from compilation or diagnostics.

## Module ownership

ContentValidation owns the independent textured/indexed consumer and its project-selected cooked inputs.

## Module contract

The owning [contract source](Source/ContentValidation/Public/ContentValidationGameInstance.h) defines the callable surface and lifetime.

## Module errors

Content failure propagates through game/session startup; pending GPU resources are loading rather than silently replaced by built-in geometry.

## Module compatibility

It builds against the same generic engine sources as Sandbox and keeps project
content/types outside Renderer, backend and generic Launcher implementation. Authority:
[accepted decision](../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).

## Component consumer scope

[ADR-0027](../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
assigns ValidationLifetimeComponent reused by ValidationMarker/ValidationProbe to
this independent project. Explicit registration/codecs, callback-safe expiry/removal
and opt-in production probes use generic public contracts. No engine type switch
or copied dispatcher. Runtime mutation/lifecycle and v3 codec/host fixtures are implemented; production
visual/resource/device acceptance remains later work. The initial sample below
records its earlier T024 scope; existing content and
Windows/MuMu evidence keep their scope.

## Initial component sample (T024)

ContentValidationComponents.h/.cpp now provide ValidationLifetimeComponent,
ValidationMarker (5 seconds) and ValidationProbe (10 seconds), registered through
public GameFramework APIs. Duration must be finite and in (0,60]. Both default
compositions explicitly enable component updates independently of owner flags.
Elapsed time saturates at duration; expiry requests RequestRemove through the
implemented deferred-removal path. T087 tests observe Ending in a later public
component Update before native reaping, then Expired at the following Frame.
Zero-delta ticks process lifecycle without advancing elapsed time. Both default
owner classes also exercise key reuse and scoped owner close.

## Authored component codec (T083-T085)

The LevelStreaming application and host checker share the real `validation.lifetime`
component codec, dataVersion 1, with exactly one `seconds` field (finite number in (0,60]).
Pure decode reserves settings in PlanDecodeContext and declares no assets;
construct copies the checked value into the project-owned component. Saved
updateEnabled remains explicit. Checkers validate component/graph/camera and native
admission through production preflight with gameplayConstructors=0.
See [authoring evidence](../../specs/014-playobject-components/evidence/authored-components.md);
current [platform evidence](../../specs/014-playobject-components/evidence/platform-matrix.md)
retains its actual scope.

## Opt-in component scenario (T087–T092)

Set JETENGINE_COMPONENT_PROBE=1 on Windows or debug.jetengine.component_probe=1
on Android diagnostic builds, using LevelStreaming. The opt-in factory opens the
separately cataloged [ComponentsEntry](Content/Levels/ComponentsEntry.jetlevel);
ordinary default Levels and original World migration inputs retain their selection.
Conflicting resource/component flags reject.

ValidationMarker and ValidationProbe reuse the lifetime capability through the
same public component path. One hundred short-lived members expire themselves;
a later project-owned witness observes their actual Ending state and counts
Prepare/Start/Stop/Release. The long-lived defaults are explicitly update-disabled
for the surface identity observation. Four mesh parts, explicit camera changes,
target-Level unload and copied actual census complete the scenario. It waits for
an observed host reload and resource drain. Headless controls use a graphics
stand-in; separate [production evidence](../../specs/014-playobject-components/evidence/production.md)
records actual application/GPU/surface observations. The probe waits for one fixed
post-close submission watermark while newer empty frames may continue submitting;
packet/retiring ownership must also drain. It never substitutes elapsed time or a
logical census for fence completion.

Use the [component authoring guide](../../Docs/Guides/component-authoring.md) for
registration, checked Pending/Ready access, runtime removal and explicit Level-v3
authoring. Root replacement and material sections/slots remain unsupported.

## Accepted mesh/model target (ADR-0028)

**Accepted target on 2026-11-12; implementation and verification pending.**

ContentValidation must implement distinct authored assembly/model content through the same public path and its own new Windows/MuMu observations. It must not borrow Sandbox-private implementation or count its existing component results as new model evidence. No delivery claim follows from target acceptance.

Authority: [ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Detailed [Feature 015 contracts](../../specs/015-mesh-model-composition/contracts/README.md) and [implementation plan](../../specs/015-mesh-model-composition/plan.md) define the new target and remaining gates.
