# Data Model: Level-centric Management

- Status: Implemented and verified under ADR-0026 through Phase 9 (2026-11-06),
  including roots/history, manager access, replacement/dynamic admission, guarded
  migration, preload/presentation and final Windows/MuMu resource/lifecycle gates.
  See [closure](closure.md) and [traceability](evidence/traceability.md).
- Authority gate: [ADR-0026](../../Docs/Architecture/Decisions/0026-level-centric-management.md).
- Baseline: [Feature 012](../012-world-level-streaming/data-model.md).

## Entities and ownership

| Entity | Fields / relationship | Owner and lifetime |
|---|---|---|
| Level asset | AssetId, schema version, ordered object definitions/config/dependencies, optional main-screen settings | Authored by Project; immutable cooked catalog/definition at runtime |
| Main-screen settings | Optional explicit viewpoint and bounded initial additive list | SceneFramework Level data; applied only to the OpenLevel root |
| Open descriptor | Main Level AssetId plus bounded initial descriptors/viewpoint | SceneFramework preparation; lower-owned copied values cross into L4; no simulation/provider pointers |
| Runtime World | Fresh WorldId/generation, main asset, persistent slot zero and streaming slots | EngineRuntime WorldContext uniquely owns one L5 World |
| Dynamic Level slot | AssetId, slot generation, actual/desired state, operation/preparation identity, native LevelId and Asset scope | L4 owns fixed 16-slot table; L6 stores matching managed membership; no L3 Level semantics |
| Prepared Level | Decoded/configured data, scoped demands, charged bytes and noexcept destructors | Existing source-owned pool/provider; max four retained owners through release acknowledgement |
| Manager access | Session domain/generation, invocation anchor/epoch, outer callback issuer, optional getter-object identity, World/Level origin, inherited ceiling and candidate transaction | Small copied L6 borrow of application arena; invocation-bound, never owns World/provider |
| Request record | Kind, target asset, qualified token, state/code/stage/timing | L4 session-owned 64-record ledger; terminal records survive World table reset until eviction |
| Live object | Existing ObjectId and owning World-qualified Level membership | Existing session ObjectTable/managed dispatcher; no identity-layout change |
| Residency obligation | Existing lower-owned claim, packet pin and submission/fence qualification | Asset/RenderCore/Renderer; may outlive logical Level removal without retaining World pointers |
| Migration plan | Project/root mode, source/destination mapping, planned new IDs, input/preimage hashes and prospective output hashes | Host-only validated projection; generated output is not a replacement for authored source authority |
| Migration validation receipt | Plan/input/staged package hashes and real checker/codec build identity | Host orchestration result; required before source apply, not native/APK acceptance |
| Migration journal | Scoped owned paths, preimage backups, expected applied hashes and transaction/recovery state | Host writer; explicit resume/rollback stops on unowned/concurrently changed bytes |

## Identity rules

- Stable AssetId identifies source/cooked content, not a live World or object.
- Native WorldId/LevelId, EntityId, ObjectId and ClassInfo layouts stay unchanged.
- One asset has at most one live/preparing/cancelling slot in a World. Slot zero is
  the main Level; at most 15 additive slots are admitted dynamically from the catalog.
- Opening an existing main/additive asset creates a new World and fresh object/Level
  identities. It never promotes or rebinds the old live population.
- Slot reuse increments generation only after native/member/CPU-scope/cancellation
  acknowledgement. Saturated generations retire instead of wrapping.
- An L4 admission-table index is not assumed equal to a native LevelId index.
  Route managed membership, Asset scopes and extraction-scope mapping through the
  stored qualified native handle. Reused slots carry a nonwrapping admission rank
  for deterministic reverse close; rank exhaustion rejects new admission safely.
- Descriptor/status eviction does not permit token reuse or remove preparation charges.
- Drained failed/cancelled/unloaded associations with no newer pending intent may
  release their asset mapping. Current unadmitted status becomes Unloaded; terminal
  request history preserves the old outcome until eviction, without an asset tombstone
  or automatic retry. Generation saturation retires the slot rather than rebinding it.
- A manager is not a persistent service reference. A later callback obtains a new
  value from the same getter; a stored request token remains an inert session-qualified value.

## State transitions

### Open request

`Queued -> Preparing -> ClosingOld -> Activating -> Succeeded`

Preparing/ClosingOld/Activating are internal progress stages. Public request
terminal state remains the common Queued/Running/Succeeded/Failed/Cancelled
contract, with copied stage/target metadata rather than conflicting state enums.

- Pure preflight failure: `Preparing -> Failed`; old published World survives.
- Supersession before irreversible close: `Queued/Preparing -> Cancelling -> Cancelled`
  only after acknowledgement; newer admitted open then advances.
- After close begins, finish certified old close before the latest destination can
  construct. Do not retain another simulation World as a rollback copy.
- Activation failure: unpublished replacement closes; safe outcome is worldless
  Failed with session recovery. Uncertified close retains owners and blocks progress.
- Candidate-request states remain provisional until its transaction publishes.

### Streamed slot

`Unloaded -> Loading -> Loaded -> Activating -> Active -> Unloading -> Unloaded`

Load targets Active; preload targets minimum Loaded; unload also discards Loaded.
Preload never demotes Active/pending Active and rejects while unloading.
Safe preparation/activation failure is latched; a fresh explicit request may retry.
The empty descriptor slot becomes reusable only after actual ownership drain.

### Access

`Issued for invocation -> checked use/nested visitor -> expired at outer return`

World/issuer logical close may expire object-origin access earlier. Session close
invalidates all values; application-root destruction ends supported borrow use.
No manager copy, lookup result or request token pins storage or rebinds after reset.

## Limits retained from Feature 012

| Bound | Required treatment |
|---|---|
| 16 World slots | One persistent plus at most 15 simultaneously admitted streamed assets; no historical visitation quota |
| Four initial populations / retained preparation owners | Main plus at most three initial streams; count old cancellation and destination preparation together |
| 64 request records | Shared across open/stream/preload/unload; no separate multiplying ledgers |
| 4 MiB source plan/config/boot pool | Existing reserved pool; decoded/scratch/destructor charges unchanged |
| 2048 objects/pending, 4096 commands, 128 types | Aggregate PlayLimits, never per Level |
| 4 MiB Framework metadata, 8 MiB requested native object bytes, 64 KiB/object | Actual reservations and new facade/history/slot metadata stay charged |
| 64 catalog nodes/files, two shaders | Every runtime-selectable asset must fit and be staged; no implicit runtime source import |
| 32 Asset scopes, 1024 demands | World/Level preparation/cancellation remain within existing profile |
| 64 live/retiring tuples and existing GPU/IO/packet bounds | Claims, held packets and incomplete fences stay charged through actual completion |

The 4 MiB source reservation still comes out of the existing 160/60 MiB CPU asset
allowances (156/56 MiB minus metadata). No new pool, heap exception, per-manager
allocation or backend ownership mechanism is proposed.
