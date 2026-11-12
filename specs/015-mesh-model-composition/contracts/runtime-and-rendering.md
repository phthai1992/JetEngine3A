# Accepted target contract: checked model APIs and render selections

Status: Accepted target, 2026-11-12; governed by [ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).
Names below are API design targets, not callable APIs today. Ordinary GameFramework
headers expose no SceneFramework, World storage, RenderCore service or backend pointer.

## Ordinary checked component operations

Extend StaticMeshComponent with bounded copied slot enumeration, resolved-material
and origin query, SetSlotMaterial(key, AssetId), ResetSlotMaterial(key), and copied
slot/stage failure detail in visual status. For sectioned meshes the copied baseline
is model-node choice or mesh default. Copy both a model-node presence mask for
the base layer and a separate instance presence mask. A node material equal to
the mesh default still has ModelNode origin; an equal-valued instance override
has Instance origin, and reset restores the recorded base origin. Never infer
origin from ID equality or recover it through an expired prepared-plan pointer.

Operations use the existing checked Use visitor and invocation issuer/thread/
owner/Level rules. Lookup outputs are unchanged on rejected reads. Enumeration
reports required count with written=0 and leaves the output buffer unchanged when
capacity is insufficient. No returned string/reference borrows transient plans
or escapes a visitor; retained observations are copied values.

Legacy plain components keep existing GetVisual/SetVisual/SetMesh/SetMaterial/
ClearVisual behavior for legacy inputs. Prepared-model and direct sectioned
components reject SetVisual/SetMesh/ClearVisual whole-selection replacement:
their copied layout/baseline remains fixed in v1; hide/show or remove them through
the existing lifecycle instead. Sectioned SetMaterial also rejects Unsupported;
explicit slot APIs are required.
New dataVersion2 construction is the validated host/codec path, and runtime
creation uses a prepared model (a one-node model is sufficient). The ordinary
generic AddComponent legacy settings path remains compatible; it does not parse
mesh metadata or gain source-load authority.

Legacy meshes used inside a new model have the virtual slot material, with their
explicit model-node material as the baseline. This virtual slot is an adapter
binding, not authored slot metadata in JETCOOK1. Used-slot default validation
continues to be mandatory for every JETCOOK3 slot, including overridden slots.
Legacy bindings support named material/reset
through this new prepared-model lane; whole SetMaterial is equivalent to setting
that one instance override. Replacing their mesh is outside v1 model operations.
This adapter does not change old JETCOOK1 bytes or ordinary legacy component semantics.

### Mutation transaction

1. Validate checked capability, Ready/allowed state, key and selected mesh layout.
2. Build a finite candidate, resolve all used slots, verify material kinds/keys in
   the immutable catalog; reject missing/foreign/out-of-catalog values.
3. Reserve the new logical selection and selection/resource-table/claim credits.
   Actual CPU/GPU bytes and per-frame uploads progress later within existing bounds,
   with Loading/Failed observations. Include hidden and occupied Ending
   selections in logical capacity census. Do not mutate the previous selection.
4. Apply the complete technical World value, then commit copied component state.
   Release provisional credits on rejection. No callbacks or render submission
   may observe an intermediate subset.
5. Accepted-but-not-resident state is Loading. Load failure remains Failed for the
   new choice. No automatic return to the old binding or placeholder disguised as
   complete success. Explicit user retry/change follows existing bounded rules.

At full capacity, an otherwise valid change may reject if old pinned selections
prevent reserving the replacement. No extra 65th entry or in-place mutation of an
old pinned record is permitted.

## Prepared model public values

PreparedModelRef is a non-owning checked value identifying provider/session
domain, exact PlayLevelRef, model record index/generation and model ID/key epoch.
Its zero/default value is invalid. Copies pin nothing. There are no persisted
provider pointers, callbacks or mutable configuration references.

Accepted target PlayLevel calls (implementation pending):

- FindPreparedModel(AssetId, out): copies a prepared lookup/status; Ready only when
  model/layout/graph metadata is validated for that exact open Level.
- CreateModel(preparedRef, PlaySpawnDesc, nodeOverrides): returns the existing
  PlayCreateResult with a Pending owner on accepted admission. It constructs no
  hierarchy recursively inside the caller's callback.
- QueryPreparedModel/retention observations: bounded copied descriptions, not
  access to the provider or plan arena.

Lookup state distinguishes Preparing, Prepared and Failed. Not-listed content
returns NotFound; wrong identity/overlay returns InvalidArgument/DataInvalid;
closed/stale scope returns Cancelled; wrong thread returns ThreadViolation;
insufficient bounded storage returns CapacityExceeded. Preparing is a copied
status on a successful lookup; attempting CreateModel before Prepared yields
InvalidTransition. No new Core result-code enum is needed.

CreateModel is available only where existing Level owner creation is allowed.
Candidate/Prepare/Stop/Release and worldless contexts do not gain new permissions.
Reject nonempty PlaySpawnDesc.visual before factory/batch reservation; runtime
model creation cannot mix legacy owner visual with model components.
It starts no IO and no source parsing. Preparation lists in Level-v4 are the
explicit prerequisite. An active owner's current Level may create another model
through the checked facade, subject to its existing issuer/scope restrictions.

CreateModel v1 composes only the retained scene/mesh graph; its nodeOverrides are
not an extra-component declaration list. A Level object may declare behavior/
camera members in its initial source composition. The runtime caller instead
waits for Ready, reacquires a checked owner borrow and uses existing AddComponent;
the member is Pending until its later eligible cohort and owner hooks do not
restart. No hidden callback or initial arbitrary-behavior factory is added to
the non-template CreateModel signature.

## Host inversion and initial reservation

Extend lower-owned IPlayLevelContentSession; SceneFramework implements it:

| Seat | Input/output and lifetime |
| --- | --- |
| DescribePreparedModel | Exact ref + copied overlay -> pure normalized requirements, registered SceneObject ClassInfo/factory, no gameplay callbacks |
| ReserveModelAdmission | Validated description -> unique pending composition lease + exact held counts/bytes/commands and overlay/map storage |
| ComposePreparedModel | Existing owner + builder + exact lease -> finite checked model node admissions, forward-parent bind |
| Finish/CancelModelAdmission | Certified outcome -> release unused credits/maps/lease only after callback/constructor users unwind |

These are host seats, not ordinary user callbacks. The concrete SceneObject remains
SceneFramework-owned/registered; GameFramework never includes its implementation.
Provider function targets/descriptors outlive the application/session; per-admission
data is owned by one charged lease, not a raw call-stack argument saved for later.

Before the owner factory runs, validate the exact graph/overlay and reserve owner,
mandatory root, all initially expanded component slots/native bytes, command and
plan storage. Credits count against the same 8192/64/8MiB/4096 ceilings even while
children are unbuilt. ComponentBuilder consumes corresponding credits once; it
does not charge them a second time. Additional owner OnCompose/project components
reserve their own remaining capacity. Construction cannot smuggle a different
owner/type/count past the certified description.

The pending owner is composed only in its ordinary frozen cohort. Admit model
nodes then explicit source components, bind parents, then owner OnCompose; use the
existing checked ConstructComponent codec boundary. Any node failure cancels
unused credits, closes the finite created set, prevents partial owner publication
and follows existing Stop-before-Release/reaping rules. No hook is invoked for
unconstructed nodes; attempted hooks are not replayed.

Retain the lease if cleanup/cancellation is not certified; close must block release
and new publication as the current lifecycle requires. Source plans may be disposed
after transferring retained definitions, but no pending composition loses its data.

## Writable graphics admission seat

IGameVisualStatus.Query stays read-only and admits no content. Inject a separate
EngineRuntime-owned IGameMeshSelectionAccess facade through RuntimeInitializationContext,
privately borrowed by PlaySessionAdapter. An EngineRuntime-private adapter implements
this higher-owned interface and delegates to Renderer/RenderCore public services.
Renderer never includes EngineRuntime or implements its interface. Initialize before
gameplay; retain facade/store through component/World teardown and packet/native drain.

ReserveSelection validates owner thread, session/device domain, AssetScope,
layout/catalog keys and complete candidate; returns a provisional ticket with exact
token and reserved selection/claim/resource-table rows. It promises no future GPU
bytes or upload-frame allowance. CommitSelection consumes the ticket after World
apply without further allocation/callbacks; CancelSelection releases only its
provisional credits. The owner-thread transaction cannot transition sessions between
reserve/apply/commit. Later allocation/upload failures belong to the accepted choice.

ReleaseScopeSelectionDemand and ReacquireSelection support close/hide/show. Demand
coalesces by scope+selection, not by component: releasing one instance cannot remove
another visible producer's claim. Aggregate reconciliation and packet pins keep
their current roles. Calls use GF issuer checks plus seat thread/session/scope
validation; saved facade/ticket cannot extend rights. No ordinary GF header exposes
the service or mutable RenderCore storage.

GF retains at most64 desired logical choices through hidden/Ending state. L3
independently retains at most64 resident/pinned entries, including old packets/cache.
Hidden state keeps copied settings without automatically keeping a GPU entry.
Show reacquires a fresh token after eviction; a stale ID never revives. Test both
limits and temporary old/new-generation pressure separately.

## Technical selection value and extraction

RenderSelectionId is domain:u64,index:u32,generation:u32 (16 bytes). Append it to
the existing RenderContent mesh/material fields to preserve old aggregate source
initializers. Validated mesh encoding selects the two nonempty drawable variants:

- Legacy JETCOOK1 mesh, including a node created from a prepared model: selection
  ID zero and a nonzero explicit mesh/material pair.
- Sectioned JETCOOK3 mesh: valid technical ID and zero legacy fields.

All fields zero is None: not drawable, IsValid=false, and the valid empty value
for existing legacy clear and internal World unbind/teardown; it reserves no GPU
selection. Partial pairs, malformed IDs and mixed nonempty variants reject.
Preparation is not a render variant and PreparedModelRef never enters RenderContent.
Ordinary legacy and prepared-model nodes using the same qualified legacy pair
normalize to one resident selection; component origin does not create a GPU key.
A cold ordinary legacy request may not yet know the mesh encoding: keep it loading
until validation, then reject an unsupported JETCOOK3-in-legacy-pair request before
drawing, without reinterpretation or imposing new eager IO on old startup paths.
The ID grants no gameplay or memory ownership. Resolve it
only in the renderer-owned store for the correct device/service domain and exact
generation. A public-forged/expired token fails before native resource access.

World stores/copies one technical value and emits one RenderItem per drawable
Entity. No section/slot array is copied onto every Entity or packet; no component,
model, Level or Framework pointer enters the L3 service. Source/owner order and
settled same-Tick transform behavior remain unchanged.

RenderCore canonicalizes a complete selection by mesh ID/key plus effective
material ID/key vector for used slots, in canonical slot order. Unused overrides
do not multiply selections. Share one immutable layout per qualified mesh.
Retain geometry once per selection and each distinct material once; shared
resource tables deduplicate by exact content identities. Legacy pairs occupy
the same bounded 64-entry ledger as singleton selections.

A provisional admission must reserve every material/resource/claim slot before
publishing the selection ID. Repeated material references inside one selection do
not multiply material users; a partial failure rolls back the provisional set.
The existing ContentPinLedger pin covers the entire selection generation and its
owned mesh/material/texture obligations. No per-section pin/service scope is added.

### Draw and readiness behavior

Resolve all needed resources, compatible pipelines and bindings for a selection
before recording its first section draw. GPU Resident requires every needed upload
complete; display Ready also requires compatible current surface/pipeline and
actual successful submission. Report failing slot/section/stage separately.

Group instances by complete selection. For each 128-instance-or-smaller batch,
reuse its transform constants and issue DrawIndexed(section.indexCount,
section.firstIndex, 0, instanceCount) using each section's resolved material.
Multiple batches cover the complete population. Section draws do not require a
new RHI/backend API. Submission/record failure invalidates the affected frame's
success rather than presenting partial sections as a complete component.

Visibility remains Level/owner/local-mesh gating; setting a mesh's local flag does
not rewrite other flags or create a scene-only visibility service. Hide suppresses
extraction but keeps logical selection/default/override state. Existing render
reconciliation may drop claims for absent draws; an unused GPU cache can then trim
safely. Show restores/re-registers the complete selection and may return to Loading
if it was evicted. It never uses a stale ID or clears the copied authored choice.

## Resource hold observations

Add bounded copied observations through existing content-status/manager facades:
identity/selection generation, Level/population or preload demands, pending
preparation/cancellation, reusable cache, packet holds and incomplete submitted
fences. Reasons form a bitset because several may apply. Expose current/retiring
bytes and fixed submission/completion watermarks without native pointers.
Queries remain scope/issuer checked; global views follow current manager authority.

A category count is not a new allocation pool or a total-process heap measurement.
Zero owners/components, zero current claims and zero packet holds are distinct
facts. The record must say which actual obligations prevent reuse/trim; missing/
conflicting/lost diagnostic evidence invalidates a claimed drain observation.
