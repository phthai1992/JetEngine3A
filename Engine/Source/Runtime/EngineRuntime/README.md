# EngineRuntime

- Status: implemented through Feature013 Level-centric management, including final Windows/MuMu verification (2026-11-06); see [closure](../../../../specs/013-level-centric-management/closure.md)
- Layer: Engine (L4 -- see [09-runtime-layers.md](../../../../Docs/Architecture/09-runtime-layers.md))
- Owns: engine session lifecycle, the World slot (`WorldContext`), the nine named frame phases, session/surface state, diagnostics, the `IGameInstance` play-session contract, and the session's single `RenderScene` snapshot buffer
- Allowed dependencies: `Core`, `Application`, `World`, `GraphicsRHI`, `RenderCore`, `Renderer`
- Forbidden dependencies: Framework implementations and project modules

EngineRuntime hosts `IGameInstance`, the game-facing play-session contract
(renamed from `IGameRuntimeClient` per
[ADR-0007](../../../../Docs/Architecture/Decisions/0007-engine-owned-world-lifetime.md)).
Framework builds gameplay semantics on top of the public `World` contract that
EngineRuntime's `WorldContext` sequences; Framework does not implement
`IGameInstance` directly today (only the Sandbox project does).

`IGameInstance` is free of every graphics, frame, command-recording, and
presentation-surface type (US6, 004-core-lifecycle-architecture). Its whole
involvement in rendering is two game rules: marking entities drawable on
`World`, and answering `CurrentViewpoint` -- which entity the world is seen
through, with what field of view (ADR-0009).

Per frame, EngineRuntime settles the World's transforms at the end of
`DeferredRelease`, then in `Extract` asks the game for its viewpoint once,
resolves it into view and projection matrices against the current render
extent, and has `World` append one item per drawable entity into the
engine-owned `RenderScene`. `Renderer::SceneRenderer` consumes that snapshot
in the `Render` phase; its resources are released before the graphics device
shuts down. The built-in-triangle path ADR-0007 recorded as debt is gone --
see [Renderer/README.md](../Renderer/README.md) for the one residue that
remains.

## The committed input sample

`SetTimeDilation` returns a result: NaN/Infinity is rejected without changing
the previous dilation; finite negative values clamp to zero. Tick rejects invalid
raw time and non-finite effective scaled delta before committing input, applying
World transitions, advancing counters or updating game/World time (NV1).
Pause makes the effective delta zero but still rejects invalid raw time.

Surface unload waits for confirmed GPU completion before releasing the renderer
pipeline or unloading the graphics surface. A failed wait leaves resources and
the surface generation intact. Shutdown retains persistent renderer buffers on
failure; the host must retry `FinalizeShutdown` before destroying the session.
Destroying a session with unconfirmed GPU completion fails closed via
`std::terminate`, preventing member teardown from releasing in-flight resources.
`RenderSurfaceLifecycleTests.cpp` covers ordering and retry paths.

During `FramePhase::Input`, and before any game update of that frame, the
session **copies** the `Application::InputSnapshot` handed to `Tick` into a
member it owns, and `GameUpdateContext.input` points at that member rather than
at the caller's argument. That copy is the commitment: after it, nothing the
host does to its own value is observable by any reader in the frame, and every
reader in the frame observes identical values in every field.

`EngineRuntime::CurrentInput()` returns a const reference to the committed
sample. Games reach it through the free `SessionInput(EngineRuntime&)` in
`IGameInstance.h`, which exists for the same reason `SessionObjects` and
`SessionClasses` do: a game module cannot include `EngineRuntime.h` without
acquiring a graphics include path the boundary scanner denies it.

**Ownership and lifetime.** The committed sample is owned by the session for the
session's whole life and **borrowed** by every reader. A borrowed reference is
valid for the frame that committed it and must never be retained past that
frame; the value is copyable, so a reader that needs it longer copies it.
Reading, like everything else on this path, is frame-thread only.

Before the session's first commitment the sample is the default snapshot --
nothing held, no edges, zero deltas, sequence zero -- and never uninitialized
memory. It is committed and readable during any frame, including one in which no
World is playing, and interpreting it requires nothing from a World.

The session interprets none of it. `sampleSequence` is carried through
unchanged, so a frame running on a sample the producer did not refresh presents
it as exactly the sample it is and never as a newer one.

## Accepted target and implementation status

Feature011 implements the Engine-owned IGameInstanceSource seat (borrowed across
a session), post-BeginPlay OnWorldReady and checked World/session cleanup.
GameCleanupResult separates the result from releaseReady. Incomplete cleanup
retains the candidate/current World, adapter and protected native owners; it
denies ticking, extraction, replacement, ordinary native flush and DestroyAll.
Retries do not invent author-hook replay. Completed failures remain reported
through Terminated. Legacy defaults preserve their original callback counts.

The Launcher owns an optional checked application source across full resets and
selects exactly one source or Legacy game factory. The source owns no Runtime,
World or graphics device. Source creation exceptions/null success/provisional
failure preserve caller ownership. Runtime owns failed-open candidates before
callbacks, settles again after ready, and publishes only completed candidates.

GameContentStatus supplies read-only scope-qualified feedback through an
Engine-owned service; lower RenderCore/Renderer values have no upward dependency.
Queries verify owner thread, session/World and Asset scope before reading matching
device/surface/frame observations. They trigger no IO, upload or demand. Headless
feedback is Unavailable. The private Framework adapter consumes these seats;
EngineRuntime includes and links no Framework module.

Implemented in feature010: restricted `ObjectAccess` session values, owner-only
apply, callback-expiring `ObjectCloseAccess`, domain-scoped object identity,
wait-before-renderer-unload and NV1 numeric rejection. Closing callbacks receive
the same capability in transition, failed-open cleanup and shutdown; requests
drain before the World disappears. Admission closes before shutdown and rejects
constructor/factory side effects during apply/close. World:Object remains deferred.

Input commitment now copies the complete fixed event/contact snapshot, including
while simulation is paused. Count violations and an input epoch older than the
committed epoch reject the tick before commitment, transitions or game delivery.
The private producer owns normalization; the runtime does not interpret controls
or advance sample sequences. Native producer/consumer acceptance remains a
separate feature010 device gate.

For production-source acceptance, an explicitly supplied IGameDiagnosticSink can
observe game-authored diagnostics synchronously until final shutdown. The host
keeps it alive longer than the session and logs only selected developer records;
no callback is queued and neither string pointer is retained. This reuses the
existing diagnostic seat without enabling desktop filesystem/report storage on
Android or changing trace retention.

Runtime owns AssetSessionService, initialized before OnInit, and lends scoped
AssetAccess through game/session/World update contexts. World scopes close
admission and delivery before close callbacks; cancellation drains before Asset
or byte-source destruction. Pump applies checked IO completions before game Tick.
Failed OnInit/open, delayed IO across replacement, scope generations and shutdown
are exercised by the integrated service tests. Renderer/cache shutdown precedes
Asset destruction. World storage and parenting remain unchanged.

Authority: Constitution4.0.0 and accepted ADR0012–0018; [migration and PC/Android gates](../../../../specs/010-architecture-remediation/plan.md). Source/tests/owning docs must co-land in each contribution; later audits cannot defer the first contract update.

Read-only extracted/rendered item counts distinguish an empty/loading frame
from a complete submitted content frame. Automation waits for the latter;
this does not block the asynchronous service or alter normal gameplay flow.

<!-- module-contract-v1 -->
## Module ownership

EngineRuntime owns session/World sequencing, phase fences, the64-record private executor and three leased publication slots.

## Module contract

The owning [contract source](Public/EngineRuntime.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Invalid time leaves committed state unchanged. Scope/revision mismatches discard preparation; full packets report counted backpressure and oversized packets return CapacityExceeded.

## Module compatibility

Preparation workers default to0 and accept only0/1/2. Variable-step time and existing input tick edges remain unchanged. Snapshot/GPU pins drain before teardown. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0021-schedule-private-work-with-owner-thread-apply.md).

## ADR0021-0023 implementation checkpoint

EngineRuntime owns a64-record private executor with at most8 declared memory
ranges per record and selectable0/1/2 workers (constructor default0). Capture
and apply stay on the owner. Fence joins every admitted preparation before game
Tick for Asset and before Extract for World; worker completion order does not
change apply order. Overlapping writes/read-write ranges serialize in admission
order. No fixed-step accumulation, input edge replay or worker gameplay callback
is introduced. Capacity pressure uses bounded owner-thread fallback.

Three private packet slots publish copied RenderScene values with release/acquire
state transitions and move-only leases. Each packet including metadata/pin costs
is admitted under8 MiB, with no partial publication. Full slots count backpressure;
oversized allocation returns CapacityExceeded and discards the acquired graphics
frame. Initial consume stays on the native owner thread. Returned GPU/cache pins
are collected by that owner; shutdown refuses while a lease is outstanding.
Surface/device epoch mismatch discards recording rather than submitting stale
work. Packet CPU age, byte storage and missed-publication counts are observable.

Residency pins refer to RenderCore-owned cache scopes, independent of a closing
World. They retain CPU requests/uploads/native-resource ownership until owner
collection; actual GPU completion still governs native destruction in the backend.
See feature010/p2-policy-implementation.md for oracles, measurements and limits.

T098 adversarial tests cancel during active fences for0/1/2 workers and run a
slow consumer thread through1000 packets with forced saturation, out-of-order
lease return and exact immutable item/frame/surface oracles. Thread joins precede
final storage/pin assertions. This does not enable a production render thread.

## Feature013 technical extension (ADR-0026)

The accepted [Level-centric decision](../../../../Docs/Architecture/Decisions/0026-level-centric-management.md)
adds default-compatible ContentRootKind/ContentOpeningRequest values and owner-thread
AdvanceOpeningPreparation/FinishOpeningPreparation callback borrows. Explicit Level
roots carry .level and an invalid authored .world; old World/eager fields and callback
delegation keep their meanings. The operational native RequestOpenLevel seat creates
a fresh World, including same-main reopen, and decodes no Framework schema.

The existing single 64-record ledger now belongs to the session independently of
World membership reset. Pending records cannot be evicted; terminal kind/asset/
outcome snapshots survive travel until bounded eviction. History owns no preparation
and cannot release its charges. Generic root finish/cancel preserves exact attempt
qualification; releaseReady and reported errors are independent. A fully published
World can remain playable after certified plan release reports an error, but the
operation/startup code retains that error rather than fabricating success.

Both actual project-owned v1 provider proofs precede this shared history increment.
They use fixed bounded entries and existing groups; full AssetId admission, Level-v2
schemas, the ordinary manager and production migration remain later Feature013 tasks.
See [foundation evidence](../../../../specs/013-level-centric-management/foundation-validation.md)
for incremental versus final native/platform verification. Identity, scope/packet/
fence ownership, aggregate caps and the one native World remain unchanged.

## Feature012 foundation seats and publication ownership

Default-compatible LevelTransitionTypes and optional IGameInstance preparation,
opening/checked-close/status seats carry values and AssetAccess only. Native Level
apply authority stays with the WorldContext owner. SourceResourceRequirements and
SourceBootOptions are graphics-free; old sources declare zero plan reservation
and keep eager StartupWorld behavior. Deferred Initialize creates services and
admits preparation, with CurrentWorld null and GetStartupStatus=Preparing.
WorldTransition polls only data preparation, then reserves all required groups/
managed scopes before construction, calls native BeginPlay once, settles Start
and every initial Ready notification, and publishes atomically. Safe failure
latches Failed and permits worldless session frames without automatic retry.
Unsafe cleanup retains owners and blocks ordinary traversal. SourceBootOptions
borrows an immutable catalog owned by the application root.

FramePacketPool owns explicit move-only RenderCore pins. Publication transfers a
pin, leased packets keep it through consumption, and owner collection releases
pins only after atomic lease return. Drain/backpressure/three packet slots remain
unchanged; no shared_ptr store ownership, new render thread or job policy is added.
Actual GPU submission/fence retention remains lower-owned. Bounded per-slot content request queues and selective managed close are
implemented alongside initial atomic multi-population startup. Preparation/close
run at WorldTransition; object/entity/transform/CPU-scope release completes at
DeferredRelease. Additive work never repeats World BeginPlay. World recovery and the cancellation/fault matrix are implemented;
preload remains a later increment. The nine frame phases and pre-Tick
Asset completion apply point are unchanged.

## Feature012 request recovery

The AssetId overload of RequestOpenWorld queues a saved World attempt. Its
preflight runs without a second simulation World and rejects old-World Level
requests until failure or commit. Preflight failure preserves the old population;
explicit retry receives a fresh token. Initial failures remain worldless and
continue safe session frames. World and Level attempts share 64 bounded records;
only terminal records can be evicted. Token domains never alias a reset session.

Preparation uses a distinct Asset scope, drained on cancellation, rollback or
commit. Per-slot latest revisions retain cancelling ownership through provider
acknowledgement. A rotating cursor skips blocked slots. Candidate intents commit
after publication, then wait until a later transition.

Uncertified selective cleanup retains all backing owners and makes CurrentWorld
unavailable. Tick/Render cannot traverse or apply native releases. The owner calls
RetryContentCleanup to certify cleanup, flush native members and release the
group; author hooks are latched and do not repeat. Session shutdown drains
provider/config/CPU/IO work before game destruction, with GPU/fence obligations
still handled by their existing lower-layer owners.

Content.Operation diagnostics contain domain/World/slot/generation/attempt,
target/actual/state/code, bounded failure stage and elapsed microseconds. They
use existing diagnostic retention and emit changes rather than property dumps.

## Level resource scopes and production witnesses

Initial streamed groups and later candidates receive their own Asset scopes;
persistent/eager content uses the root World scope. The owner supplies the scope
table during extraction and validates visual queries against currently owned live
scopes. Actual graphics submitted serials extend the packet's exact tuple pins.
Definition/configuration demands drain before scope release. Aggregate source
reservation values reject over-limit preparation before population construction.

ContentResources copies current/peak/reserved pool and bounded service counters;
TrimContentCache explicitly trims renderer and unreferenced Asset cache storage.
The diagnostic-only boot resource probe retains two real frame leases using the
existing three packet slots. Both actual project games use that mode to exercise
120 cycles/81 combinations and an exact final-main retained set; ordinary sources keep
it disabled. The flag does not introduce a worker, render thread, new loop, budget
increase or gameplay lifetime authority.

## Minimum Loaded target

Preload completes at Loaded without native groups, population callbacks or draws.
A separate preparation token owns retained storage independently of evictable
terminal operation history. Loaded owners, loading work and cancellation share
the same four preparation seats until actual release. Explicit Active requests
reuse a validated Loaded plan. Active/pending Active preload never downgrades
intent; pending/committed unload rejects minimum preparation. Failure remains
latched until a fresh explicit request. World travel and shutdown drain Loaded
owners as well as running attempts.

WorldTransition also commits queued native Level visibility before simulation
and extraction. The World-owned gate does not alter per-entity flags, transforms,
update permission or selected viewpoint.

## Feature013 startup and manager integration checkpoint

The production L6 provider now consumes standalone Level-v2 roots and prepares a
bounded direct initial set. The existing generic L4 opening driver supplies fresh
World/persistent-slot sequencing and atomic startup publication, without decoding
Framework schemas. GameFramework's checked manager forwards to these existing
native open/status/staging/history seats. EngineRuntime never owns or exposes the
gameplay manager. Checked direct replacement and dynamic included-AssetId admission,
guarded migration, retained preload and final production/resource acceptance are
complete; [traceability](../../../../specs/013-level-centric-management/evidence/traceability.md)
records actual native/compiler/package/GPU/lifecycle observations.

Deferred initialization rollback can release the game before any opening exists.
Final shutdown therefore calls the opening-finish callback only while that game
owner is retained. Failed-return/throwing initialization and repeated finalization
are owning-module regressions; live retained preparation still drains normally.

RequestStreamLevel/StreamLevelStatus validate counted-catalog Level identities and
route to the same sixteen-record World table and 64-record session history. The
owner alone reclaims an association after native membership, preparation/cancellation,
CPU scope and pending/staged intents drain. Slot generations and admission ranks
never wrap. LevelDescriptor copies the logical declaration/rank for the private L6
adapter; the stored native LevelId remains the source for scopes/extraction. Failed
and cancelled token observations survive association reuse without retaining assets
or triggering retries. Publication is fair and permits one activation batch per
WorldTransition; selective native/CPU release remains at DeferredRelease.
