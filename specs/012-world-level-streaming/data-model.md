# Data Model: Authored Worlds and Additive Levels

- Status: implemented under accepted ADR-0025; feature closed 2026-11-05 in the owner-approved Windows/MuMu scope
- Owner: World/EngineRuntime and GameFramework/SceneFramework/Asset owners
- Related: [spec](spec.md), [research](research.md), [runtime contract](contracts/runtime-integration.md)

## Persistent entities

| Entity | Fields / relationships | Rules |
|---|---|---|
| Project startup | GameDefaultWorld, optional EditorStartupWorld | One game default; project-relative source path resolved by tools to AssetId. |
| World asset | AssetId in sidecar; format/version/name; persistent Level asset; ordered streamed slots; optional initial viewpoint | No object list; persistent key reserved; max 16 slots including persistent. |
| Level declaration | key, Level AssetId, startup target | Key unique in World; target active/unloaded; one distinct asset entry per v1 slot. |
| Level asset | AssetId in sidecar; format/version/name; ordered objects; declared dependencies | Empty population valid; no nested levels or foreign object links. |
| Authored object | local UUID, type key/data version, name, transform, update/visibility, optional visual, data | UUID unique inside Level; data version exact for registered codec; complete initial settings before Prepare. |
| Viewpoint selection | level key + local object UUID + projection parameters | Optional World-level initial choice; target must belong to a startup-active level. |
| Codec descriptor | persistence key/data version, ClassInfo borrow, pure decode/dependency functions, typed construction | ClassInfo remains runtime identity; descriptor adds no field reflection. |

Saved object identity is (Level AssetId, local UUID). A runtime binding also needs
the owning World and Level instance. Source names need not be globally unique.
No ObjectId, EntityId, WorldId, LevelId, generation, native pointer or GPU handle
is persisted. Moves retain sidecar identity; duplication creates a new asset ID.

## Runtime entities and owners

| Entity | Owner | Data / lifetime |
|---|---|---|
| Boot selection/catalog | Application source/composition root | Immutable AssetIds and counted catalog, outlive sessions that borrow them. |
| Scene plan pool | Application source | Unique 4 MiB bounded reservation; reusable across sessions, drained before root destruction. |
| World instance | EngineRuntime WorldContext | Existing unique WorldId/generation, phase/time and Level groups. |
| World composition | SceneFramework content session | Immutable validated slot definitions, bounded for current World. |
| Native Level slot/group | World | World-qualified index/generation, state, persistent/publication/visibility flags, entity membership. |
| PreparedLevel | SceneFramework content session | Unique plan, config blocks/noexcept destruction callbacks and Asset scope; not gameplay objects. |
| PlanDecodeContext | Borrowed from the charged plan pool for one codec call | Aligned output/scratch reservations; no uncharged allocator or escaping config/input views. |
| Level population | GameFramework session adapter | Membership records/ordered cohort referencing existing ObjectTable-owned objects. |
| PlayLevel view | Issued value borrowing application arena | World + Level validation key; never pins provider/population. |
| Authored binding map | Level population | Pre-reserved UUID -> PlayObjectRef entries; removed at logical close; no permanent tombstones. |
| Level request | EngineRuntime sequencer | Token, slot/revision, desired target, executing generation, state/error; bounded record pool. |
| CPU demand scope | Asset service, controlled by sequencer | One per admitted preparing/resident Level; objects do not own demands. |
| Residency claim / packet pin | RenderCore service / packet/submission owner | Generation-qualified values; entry retirement waits for all obligations. |

World remains the sole simulation container. Native Level groups know no
PlayObject/type/codec; ObjectTable owns native object storage for the session.
Existing ObjectId/EntityId layouts remain unchanged. A native Level handle is
qualified by full World identity/generation plus slot index/generation; zero is
invalid, counters do not wrap and exhausted slots retire. Native handles are
translated privately into inert gameplay values, not leaked as control authority.

## State machines

### Level actual state

| State | Data/objects | Public access |
|---|---|---|
| Unloaded | Declaration only | Status/requests; no instance object access. |
| Loading | Charged IO/preparation attempt | Status/cancellation only. |
| Loaded | Validated unique plan; no object construction | Status/activate/discard. |
| Activating | Candidate group + admitted Pending records | Candidate's restricted setup/hook authority; ordinary lookup gets no borrow. |
| Active | Published population | Checked gameplay access; rendering also needs visibility/resources. |
| Unloading | Ending/retiring population or cancelling data | Normal Level views expired; restricted cleanup and status only. |
| Failed | Outcome retained after failed preparation/activation | Retry requires fresh attempt/generation; owned partial cleanup may still be Unloading. |

Unloaded -> Loading -> Loaded -> Activating -> Active -> Unloading -> Unloaded.
Preload stops at Loaded. Discard/cancel Loading or Loaded drains to Unloaded with
no gameplay hooks. Failure outcome and actual retained state are separate: an
operation can be Failed while actual state remains Unloading until safe release.
No Active -> Loaded deactivation/reuse protocol exists in v1; unload/reload starts
a new generation. Visibility never substitutes for a lifecycle state.

### Requests and target reconciliation

Desired targets are Unloaded, Loaded and Active. Every slot owns one executing
attempt and one latest desired revision; independent slots are reconciled in
round-robin declaration order, with at most one activation batch per transition.
The cursor advances after each considered slot, skipping blocked/nonready slots,
so repeated work on an earlier slot cannot starve a later eligible one.

Preload is a minimum-preparation operation: Active returns AlreadyAtTarget;
pending/Activating Load-to-Active coalesces without lowering its desired target.
Only an unloaded or preparing-to-Loaded slot requests Loaded. Preload rejects
InvalidTransition while unload is pending/committed; explicit Load may request
a fresh post-unload Active generation. There is no Active -> Loaded transition.

Request states are Queued, Running, Succeeded, Failed and Cancelled. A receipt is
not commitment. Same-target pending calls coalesce to the existing token; a slot
already at target returns AlreadyAtTarget without a new operation record. A new
target may supersede queued/preparing work, but keeps its resource reservation
until acknowledgement. A new load during Unloading waits for complete retirement
and gets a fresh generation. Terminal history is bounded and may return NotFound
after eviction; observing a status never retains an owner.

The 64-record pool includes active/cancelling requests and terminal history.
Evict only terminal history; if no record can be reserved, reject atomically with
CapacityExceeded and preserve the current target. Old tokens never become new
tokens after eviction. World travel cancels all old-slot work; its separate
whole-World latest-request rule does not replace per-slot desired targets.
Terminal Failed latches its desired revision and does not automatically retry on
subsequent frames. A new explicit Load/OpenWorld, even for the same target, creates
a fresh attempt. A newer already-accepted revision may proceed after the older
cancelled attempt acknowledges, without an extra caller retry.

### Startup

Startup status is Preparing, Ready or Failed, independent of session/surface
states. For LevelStreaming, Initialize creates services/source and admits startup.
Prepare every initial plan without constructors, then activate persistent first,
followed by startup-active levels in file order. Before initial publication,
native BeginPlay occurs exactly once between Prepare and Start. Ready requires
all required populations and final settlement; startup failure cleans them all.
Later additive activation uses the already-playing World and publishes one Level.

## Access and invalidation

Use the existing 64-slot application arena with separate session, World and Level
slots. Max 16 declared Level scopes leave room for parent scopes; closed slots
clear providers before generation advance and retire at saturation. Explicit
dispatch context binds nested visitors to their outer invocation epoch; no TLS
or global current-Level authority is introduced. Reserve terminal epochs for the
entire admitted population plus per-Level close hooks before admitting normal work.

Unload receipt does not invalidate active borrows mid-callback. At WorldTransition
logical close, after outer visitors unwind, expire the affected Level slot and
bindings immediately. Existing Object RequestDestroy still marks only that object
Ending immediately under its existing rules. World lookup of removed references
returns Ending while retiring, then Expired, with no borrow. Old Level views return
Cancelled. World and surviving Level slots remain valid.

Candidate members remain Pending to ordinary lookup even after individual Start
has succeeded; the Level publication predicate gates readiness until batch commit.
On rollback, all candidate-owned members end, including hook-created Pending
members. Prepare/Start-created children keep the later cohort rule. Constructors
have no World authority; codec values are copied into object-owned state; config blocks/views never escape the plan.

## Resource and presentation relationships

Every entity/member has one Level. Effective extraction eligibility requires a
published Active Level, Level visibility and the object's own visible/drawable
state. Toggling Level visibility does not overwrite member settings or updates.
Initial viewpoint is explicit; additive activation cannot steal it. Unloading its
owner clears it before extraction; no arbitrary fallback is selected.

CPU data coalesces by catalog content across scopes. GPU resources deduplicate by
typed content key/device epoch; binding tuples refer to those resources. Level
claims, packet pins and submitted-fence obligations are explicit bounded records,
not ownership pointers. A shared resource is reclaimable only when no Level,
capture, packet or submission obligation remains. Scope/device/surface stamps
qualify status; a single World scope cannot stand in for every Level's content.

## Chosen v1 bounds

| Resource | Limit and charge |
|---|---|
| Declared slots | 16 including persistent, per World |
| Initially required active slots | 4 including persistent; additional slots activate later |
| Retained preparation/plan owners | 4 total, including activation-held plans and cancelling work until actual release |
| Operation/status records | 64 total, evict terminal history only |
| Plan/config/boot scratch | 4 MiB aggregate, unique source-owned reservation |
| One World or Level source / cooked payload | 1 MiB each |
| Per-object / aggregate encoded custom data per Level | 16 KiB / 512 KiB |
| Custom data depth / complete value depth | 8 / 16 |
| Catalog / shader records | 64 / 2 per selected package |
| Live/retiring tuples | 64 aggregate, reusable only after obligations end |
| Object/command/type/native-byte limits | Existing global PlayLimits, not per Level |

Metadata for scopes/requests/bindings/codecs is charged inside existing 4 MiB
Framework bookkeeping and existing service reservations; no per-Level duplicate
arena. Plan storage reserves 4 MiB from the current 160/60 MiB PC/Android remaining
asset/preparation allowance, leaving Asset 156/56 MiB minus byte-source metadata.
Do not add 4 MiB above the 256/96 MiB CPU profile. Alignment/allocator overhead
counts against native reservation caps. Cancelling/retiring ownership remains
charged until real acknowledgement. Counters use checked arithmetic and fail
without partial outputs or constructor side effects on admission rejection.
