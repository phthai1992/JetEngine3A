# Runtime lifecycle

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-12.

Status: maintained under the [accepted decisions](Decisions/README.md).

ADR-0027's component lifecycle, frozen ordinary-add cohorts, removal/reaping and
certified failure/cleanup containment are implemented. The
[component contract](Contracts/components.md) defines the combined guarantees. It uses
the existing managed OnTick and native safe points, without new frame phases or
simulation ownership. Combined owner/component Stop-before-Release, issuer checks
and root teardown are specified separately in [gameplay lifecycle](Contracts/gameplay-lifecycle.md);
the current native lifecycle below remains unchanged.

## Lifetime owners

| Lifetime | Owner | Invalidated by |
| --- | --- | --- |
| Application source/validation arena | Launcher bootstrap | final root destruction after all sessions |
| Runtime, PlayGame, ObjectTable, history | host/session | checked shutdown or full device reset |
| One simulation World | WorldContext in EngineRuntime | certified main replacement/shutdown |
| Persistent/additive population | World technical group and L6 managed scope | logical close then acknowledged native drain |
| Surface | graphics/host | unload/reload; gameplay survives |
| Resource/packet | L3 services | final claim/pin and real fence completion |

The session game survives World replacement; surface recreation preserves session,
World and pending preparation. Full Windows device reset ends a session and allows
upstream Init/Load to create another. Android TERM_WINDOW unloads presentation and
clears the borrowed window; later INIT_WINDOW binds a new generation. Exit is final
shutdown authority even when the surface is already absent. No second host loop.

## Startup and replacement

Services/provider initialize before game OnInit. Legacy/PlayObjects eager startup
retains its ready-World success guarantee. LevelStreaming Initialize admits deferred
preparation; session initialization and Startup Ready are separate observations.
Safe worldless OnFrame permits manager open/status/statistics, without World access.

OpenLevel preflights main and <=3 required streams while old content remains
published. Safe preflight failure preserves it. At WorldTransition, close old
populations in reverse admission order, persistent last; all Stops precede all
Releases. Only certified managed/native/CPU-scope drain permits World release.
Create a fresh World, reserve groups/scopes before constructors, Configure/Prepare,
BeginPlay once, Start/settle/Ready and publish the initial set atomically.
Same-main reopen restarts identities. After irreversible close, failure cannot
restore old content. Uncertified cleanup retains owners and blocks progress.

## Frame safe points

The ordered phases are BeginFrame, Input, WorldTransition, Tick, DeferredRelease,
Extract, Render, Present and EndFrame. Input commits one snapshot. Transition applies
queued intent only after author stacks unwind; owner completions apply before Tick.
DeferredRelease flushes object requests before entity release/transform settlement.
Extract reads settled same-frame values into a leased immutable packet; rendering
consumes values/pins without gameplay traversal. A failed gameplay/transition Tick
suppresses new publication and cannot force an uncertified native flush.

World creation/destruction is transition-owned; normal deferred member release is
release-phase-owned. Candidate activation/whole-World teardown use their certified
transition transaction. Queued group visibility commits at transition independently
of member update/visibility flags. Zero-time interruption Tick is a full phase run.

## Additive content and cleanup

Preparation runs while survivors play; activation publishes only its candidate.
Preload retains data/config without constructors/hooks. Cancelled work stays charged
until acknowledgement. Logical selective close expires only target access before
hooks; native group/slot reuse waits for deferred drain. History survives World
replacement but owns no plan. Candidate commands wait for commit and a later boundary;
rollback cancels them. Failed revisions never retry implicitly.

Checked cleanup reports result separately from releaseReady. Attempted hooks never
replay. Unsafe close retains World/provider/native ownership and denies tick,
extraction, replacement, apply and DestroyAll until explicit native-owner retry.
Completed author errors remain observable after safe teardown. Stop has cleanup-only
access; Release has no commands. Copied arena views reject stale scopes while their
application root lives; root destruction ends supported native borrowing.

## Shutdown, surfaces and threads

Stop admission, cancel/drain preparation and demands, checked-close populations,
fence outstanding captures/packets, confirm GPU completion, unload surface resources,
finalize services/session, then release Runtime/device/worker/source in dependency
order. Failed waits retain resources for retry. Finalization is idempotent; partial
startup unwinds only completed stages. Host chooses teardown from returned severity.

Callbacks and owner apply run on the native main thread. Runtime thread diagnostics
are Debug/Automation instrumentation; managed scope/thread checks run in all builds.
Bounded private work prepares owned captures and is fenced before apply/replacement;
there is no render thread or fixed-step promise. Worker ownership, cancellation,
callback affinity and join are part of each [current contract](Contracts/README.md).
See [validation](../Validation/README.md) for historical platform limits.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented within the nine runtime phases, finite managed cohorts, and certified close order.**

`CreateModel` reserves finite model batch credits before owner/component construction and retains definition/batch leases through cancellation and unsafe-close cleanup (`CancelPreparedModelBatch`). Complete selection pins (`RenderSelectionId`) and GPU fence retirement remain decoupled from logical owner/Level close; preloaded `Loaded` Levels construct zero gameplay objects while retaining `PreparedModelStore` entries in the shared `4 MiB` `PlanPool`.

Authority: [ADR-0028](Decisions/0028-mesh-sections-and-model-composition.md). Scoped proof: [layout accounting](../../specs/015-mesh-model-composition/evidence/layout-accounting.md) and [production](../../specs/015-mesh-model-composition/evidence/production.md).
