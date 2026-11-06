# Contract: Engine-managed Worlds and dynamic Level admission

- Status: Implemented and verified under accepted [ADR-0026](../../../Docs/Architecture/Decisions/0026-level-centric-management.md) through Phase 9 (2026-11-06). [Final traceability](../evidence/traceability.md) binds direct replacement, admission, retained preload, real resources and preparation/play reload/reset/shutdown observations.
- Related: [manager](level-manager.md), [data model](../data-model.md).

T016's [observed two-consumer gate](../prototypes.md) passed using independent v1
providers and finite in-memory entries, with actual fresh/surviving identities and
no World wrappers. The planned owner/compatibility boundaries are unchanged; no
new ADR review is required. That historical proof alone did not accept dynamic
admission, Level-v2 settings, candidate/fault policy or production resources;
their later executed gates are now reconciled in final traceability.

## Responsibilities

L6 manager is a facade only. SceneFramework owns Level semantics, explicit codecs
and preparation; GameFramework owns access and managed lifecycle. L4 owns the one
World slot, request history/arbitration, IO scopes and safe-point sequencing. L5
owns native groups/membership/extraction gates. L3 owns bytes, claims and real
packet/fence retirement. No new Engine -> Framework or Runtime -> Programs edge.

## Startup and OpenLevel

The production flow below is delivered after the two-consumer gate. Earlier proof
consumers use an operational generic native callback driver and independent
project-owned v1 provider bridges with fixed in-memory proof entries; they do not
call an unimplemented production provider or prove unrestricted dynamic admission.
The public Host callbacks/root arguments must be forwarded through every factory/
application lease wrapper, including ContentSessionLease; direct provider tests
alone are insufficient to establish that the real source path works.

1. Boot supplies a selected Level AssetId, explicit Level-centric mode and counted
   catalog. Initialize services/provider before any gameplay construction.
2. SceneFramework prepares the selected root population and every declared required
   initial additive population. Validate schema, dependencies, type/configuration,
   explicit viewpoint, duplicates and all aggregate bounds before old close.
3. Keep an existing World published during preflight; cancel/drain its pending
   preparations within the shared four-owner cap and reject new old-World stream
   work while travel owns the transition. Safe preflight failure preserves it.
4. At WorldTransition, stop old admission/publication and close all populations.
   All Stop passes finish before any Release pass, reverse additive admission
   order and persistent last in each pass. Drain plans/scopes and native objects/entities.
5. Only certified close permits native World release. Unsafe close retains owners,
   blocks traversal/render/native apply/replacement and requires native-owner retry.
6. Create a fresh World, main Level in persistent slot zero and bounded initial
   streamed groups. Configure/Prepare all required cohorts before Start/publication;
   native BeginPlay runs once. Settle transforms, run Ready under candidate rules,
   then publish the complete required initial set together.
7. Release preparation only when acknowledged, record terminal request and Startup
   Ready. Main-level reopen has fresh World/object identities even for identical data.

No second live simulation is allocated for rollback. Failure after old close
cannot restore old gameplay. Initial activation failure closes every required
candidate; safe worldless OnFrame permits status/OpenLevel recovery through the
same manager. Uncertified cleanup suppresses ordinary frames/publication.

PlayGame and the session ObjectTable survive ordinary Level opens; the old
World-owned objects do not. No implicit player transfer, save state, GameMode,
camera fallback or network/seamless transition is introduced.

## Dynamic streamed targets

Resolve any included LevelDocument by AssetId, then find/admit its one per-World
slot; an authored World list is not consulted. Root slot zero cannot be selectively
unloaded. Catalog assets not admitted yet can report Unloaded without consuming
a slot. Reject capacity before IO/constructor admission without evicting survivors.
Failed/cancelled/unloaded associations are reclaimable only when no native member,
plan/cancellation/CPU-scope obligation or newer pending intent remains. A failure
does not require a permanent asset tombstone or consume a historical slot quota.
After reclamation LevelStatus(asset) reports Unloaded; the original token retains
its Failed/Cancelled terminal result in the session history until normal eviction.
Reclamation never schedules a retry; only a new explicit request may admit again.
Keep admission-table indices distinct from stored native LevelId indices: managed
bindings and Asset/extraction-scope routing must use their explicit mapping.

Reuse the existing queue's fair bounded advancement and one activation batch per
WorldTransition. Keep active content ticking/rendering while bytes prepare. Apply
completions only through existing owner-thread frame phases; no blocking import,
busy wait, new loop, incremental-construction promise or worker World pointer.

Reserve native/managed membership and aggregate bytes before constructors. Configure
and Prepare/Start only the additive cohort, settle/Ready, then publish that Level.
Do not restart World time, BeginPlay or whole-World readiness. Streamed source's
main-screen settings are validated data but not applied to the host World; its
initial set does not recursively load. A safe failure rolls back only its candidate.

## Logical unload and physical retirement

Unload requests queue intent. Logical close occurs after outer callbacks unwind
at WorldTransition, expires target access and prevents admission/update/extraction.
Run restricted once-only Stop/Release and native deferred destruction. Group/slot
reuse waits for ObjectTable/entity flush, transforms, preparation and CPU-scope
acknowledgement at DeferredRelease.

Old GPU resources can remain under generation-qualified L3 packets/fences after
Level/World logical teardown. No old World/Level pointer is retained for GPU safety.
Opening a new World does not mean every old physical allocation disappears instantly.
Do not rewrite the GPU backend simply to change Level authoring/API routing.

## Request/context safety

Admission captures the current World qualification for stream intent and the
candidate transaction for staged commands. Never reinterpret an old request against
a newly current World. Request history belongs to the session, not the resettable
World slot table. Cancel all pending old-World operations to terminal outcomes before
discarding membership; retain terminal results until bounded history eviction.

Candidate intent may reserve tokens but cannot cancel/supersede committed intent
until publication. Commit makes it eligible at a later boundary; rollback cancels
it without executing. No command runs in the middle of an author callback.

Surface unload/load changes only presentation qualification and retains gameplay.
Session reset drains work/providers, expires manager/session slots, clears native
pointers before recycling and creates a fresh session/domain. Root destruction is
last, after cancellation, cleanup and outstanding lower-service obligations drain.
