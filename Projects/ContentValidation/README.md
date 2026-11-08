# ContentValidation

Scope: independent game consumer. Owner: ContentValidation. Reviewed: 2026-11-07.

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
Elapsed time saturates at duration; expiry requests RequestRemove. That seat
explicitly returns Unsupported until US2, so this checkpoint tests reuse and
progress before expiry and does not claim working timed removal. Existing
production scenes were unchanged at T024; T083-T085 add the codec below, while
opt-in production probes remain later work.

## Authored component codec (T083-T085)

The LevelStreaming application and host checker share the real `validation.lifetime`
component codec, dataVersion 1, with exactly one `seconds` field (finite number in (0,60]).
Pure decode reserves settings in PlanDecodeContext and declares no assets;
construct copies the checked value into the project-owned component. Saved
updateEnabled remains explicit. Checkers validate component/graph/camera and native
admission through production preflight with gameplayConstructors=0.
See [authoring evidence](../../specs/014-playobject-components/evidence/authored-components.md);
production component probes and their platform acceptance remain later tasks.
