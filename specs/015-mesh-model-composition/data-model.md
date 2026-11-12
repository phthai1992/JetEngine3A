# Data model: mesh selections and prepared models

Status: accepted Phase 1 target, 2026-11-12, under
[ADR-0028](../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).
Implementation/proof is pending. Unnamed predecessor clauses remain binding.
See [contracts](contracts/README.md) for accepted target details.

## Identity domains

AssetId names authored content; ContentKey identifies the cooked recipe including
dependencies; payload digest verifies bytes. None owns residency. Object/component/
Entity IDs retain their existing domains. PreparedModelRef and RenderSelectionId
are non-owning, generation-qualified capabilities; neither is persisted.

| Entity / owner | Fields and relationships | Validation and lifetime |
| --- | --- | --- |
| SectionedMesh / Asset | AssetId, ContentKey, digest; vertex/index data; 1..32 slots; 1..32 sections; direct material dependency rows | JETCOOK3, typed ranges/counts; immutable CPU view only while bytes retained |
| MeshSlot / Asset | key[64], defaultMaterial AssetId | Unique sorted ASCII key; full 64-byte key is valid without NUL; used slot has nonzero valid material; unused may have zero |
| MeshSection / Asset | firstIndex, indexCount, slotIndex, reserved0 | Positive triangle range; sorted contiguous partition; slot index valid; no spatial/Entity identity |
| ModelDocument / SceneFramework | kind6, semantic1, AssetId/key, name, ordered 1..63 nodes | No nested recipes/code factories; source root and identity checked; own direct DEPS only |
| ModelNode / SceneFramework | owner-local key, scene/mesh kind, parent or @root, local TRS; mesh visibility/ID, legacy singular material or sectioned keyed defaults | Unique owner keys, acyclic TRS tree; legacy virtual slot material; scene-only has no material/visibility fields |
| Level-v4 model declaration / SF | existing object UUID/type/data/version/spawn; optional model asset; keyed node placement/visibility/material overrides; explicit extra components | Resolve exactly one model per owner, reject mixed model + legacy object.visual; reject duplicate keys across all declarations |
| PreparedModel / SF provider | exact model ID/key, normalized node configs, referenced copied mesh layouts, expanded counts/native bytes; Level claim mask and generation | Immutable retained block from shared plan pool; no created-component map inside definition |
| PendingModelAdmission / GF/provider bridge | checked prepared ref, copied instance overlay, batch credits, owner creation identity, separate created-ref map and composition lease | Reserved before constructor; mutable per-instance block charged once; no reuse until cancel/compose/cleanup certified |
| ModelInstance / GameFramework | one PlayObject/root, component identities/node keys; copied per-component state | Existing Pending/Ready/Ending/Retiring rules; no new object table or World |
| NativeMeshState / GF | variant, mesh ID/key/layout revision; 32 bounded copied slot keys, base materials + model-node presence mask, instance override IDs + instance presence mask; selected technical value | Native requested-byte charge; model/node defaults copied, no plan pointer; generic ComponentRecord remains compact |
| RenderSelection / RenderCore | domain/index/generation, exact mesh ID/key, used-slot mask, canonical material IDs/keys, resource indices, aggregate readiness | Up to 64 immutable complete selections per store; repeated material retained once; no Framework/Level pointer |
| ScopeSelectionClaim / RenderCore | AssetScope, selection generation, claim generation | At most 64 live claims independently of selection count; no implicit claim per instance |
| ContentPin / RenderCore | existing ledger mask, exact entry generations, submission obligation | Pin whole selections; old bindings remain immutable through retirement; service outlives pin |
| RetentionObservation / existing owners | asset/selection identity, reasons bitset, bounded counts, current/retiring bytes, submitted/completed watermark | Copied bounded observation, no raw pointer or guarantee that zero instances means freed bytes |

## Material resolution

1. Validate slot key and referenced asset kind/catalog membership.
2. For each slot: instance override if present; otherwise model-node override
   if present; otherwise mesh default. Copy a model-node presence mask alongside
   base materials and a separate instance presence mask. Equality of material IDs
   never determines origin: a node choice equal to the mesh default is ModelNode,
   and resetting an equal-valued instance choice returns to that stored base origin.
3. Rendering considers only slots referenced by at least one section. Unused
   slots still support valid declaration/query but cause no material residency.
4. A slot may be referenced by several sections; all use the one resolved material.
5. Selection identity uses mesh ID/key and used-slot material ID/key vector in
   canonical key order. Unused overrides remain native instance state but do not
   multiply GPU selections. Explicit override equal to default still has Instance
   origin in the component, even if its render selection is deduplicated.
6. Reset clears instance presence and returns to the copied base choice/origin;
   it does not mutate model/mesh data. Source edits affect a future preparation
   epoch only. The legacy model binding named material is a compatibility adapter
   with explicit ModelNode baseline, not an authored slot in old mesh bytes.

RenderContent's nonempty variant follows validated mesh encoding, not whether a
model was prepared: JETCOOK1 uses the legacy pair, JETCOOK3 the selection ID.
All-zero None is nondrawable and consumes no selection; ordinary legacy clear and
internal unbind remain supported. Identical qualified legacy pairs share one GPU
selection across plain/model producers. Fixed-layout prepared/sectioned components
use hide/show/removal rather than whole-selection replacement. Unknown encoding
on an ordinary legacy request resolves asynchronously before any draw, preserving
old startup behavior without treating JETCOOK3 as a whole-mesh material override.

## Model graph and composition order

The model root is the owner's mandatory @root; it is not counted as a model node.
Up to 63 declared nodes plus the root must fit the existing 64-component/owner
ceiling, including any explicit or OnCompose additions. Model node keys are
literal owner-local keys: no automatic namespace/prefix or implicit override.

Pure preflight expands model nodes in declaration order, then explicit object
components in declaration order; validate the combined graph and declared camera
targets. Actual admission follows that order; bind forward parents, then call
owner OnCompose. Existing duplicate-key checks apply to owner additions too.
OnCompose remains allowed to reject admission; it cannot require unbounded future
capacity or bypass held batch credits. Component Prepare/Start follows the
existing parent-first policy; owner/component cleanup ordering is unchanged.

Instance node overlays may replace local TRS on any node. Only mesh nodes accept
local visibility and keyed materials; these fields on scene-only pivots reject.
Overlays cannot rename nodes, change parents/types/meshes or remove nodes.
Use existing checked runtime component operations after Ready for supported
topology/removal changes; they do not edit the reusable definition.

## Dependency sets

| Set | Contents | Retention |
| --- | --- | --- |
| Mesh direct DEPS | Every nonzero default material ID/key, including unused defaults | Package/key edge; not automatically CPU/GPU demand |
| Model direct DEPS | Node mesh IDs, singular legacy node.material and all sectioned node.materials values | Package/key edge, generic Asset validation; SF validates exact body set |
| Level-v4 direct DEPS | Declared explicit technical/config deps, direct models, preparedModels, instance overrides/runtimeMaterials, initial Level refs | Sorted exact union; no flattening of model/default/texture transitive edges |
| Preparation set | Model documents and mesh payload validation sufficient to copy layouts and prove slot/graph/selection validity | Temporary requests; retained copies charged to prepared store |
| Effective population/preload set | Explicit resident config demands and effective used-slot mesh/material choices for declared population | Held by the Level scope; no owners/components in data-only preload |
| Package-only set | Unused defaults, declared runtime-only material alternatives and inactive model choices not selected by population | Catalog/package membership only after preparation metadata copies complete |
| Runtime render set | Effective choices of admitted live/hidden selections as required by existing selection policy | Explicit scope claims/cache/packet/fence, independent of object lifetime |

Keep Level-v1/v2/v3 dependency projection unchanged. Runtime-only preparedModels
retain immutable definitions/layouts; they do not create a population or force all
possible geometry/material selections resident.

## State machines

### Definition preparation and retention

Unlisted -> NotFound. Listed -> Preparing -> Prepared or Failed.
Preparing may enter Cancelling and remains charged until acknowledgement.
Prepared may gain claims from multiple Level generations. Lookup copies status;
CreateModel requires Prepared and valid exact-Level authority. Public handle copies
add no claim. A closing Level invalidates that Level's handles immediately.

Prepared blocks become releasable after all Level claims and internal pending
composition/callback leases drain. A record is reused only with a fresh generation.
Generation/sequence exhaustion fails; it never wraps to reuse an old capability.

### Runtime model admission

Validate ref + overlay -> reserve finite batch -> one owner/root factory ->
Pending owner -> ordinary frozen composition boundary -> construct model nodes
through checked builder -> owner OnCompose -> existing Prepare/Start/publication.
Any failure closes the finite admitted subset and cancels unconsumed credits.
No constructor is called until corresponding known requirements and overrides
have passed validation and complete initial credits have been reserved.
Required definition/mesh payload and layout validation cannot be deferred past
this boundary. Package-only material/texture alternatives may remain unrequested;
validate their actual payloads before delivery/upload when later selected.

Ready owner can later gain project components through existing independent
admission; those additions use remaining aggregate capacity, not the model batch.
CreateModel v1 copies only the spatial/mesh graph and node overlays, not a Level
object's extra behavior/camera declarations. Runtime callers wait for owner Ready,
then AddComponent in an allowed callback; the new component joins a later cohort
without restarting owner hooks. Source-declared extras keep initial composition.
Normal owner/component failure containment and certified reaping remain binding.

### Material selection mutation

Old choice -> build candidate -> validate -> reserve complete selection/resources/
claim table credits -> apply World value -> commit copied component state.
Actual CPU/GPU bytes and per-frame upload admission occur during later bounded
progress; no setter reserves a future frame's upload allowance.
Validation/capacity/apply rejection leaves old state intact and releases provisional
reservations. After commit: Loading -> Resident -> display Ready, or Failed.
The new accepted choice remains selected on load failure. There is no fallback.

Keep two independent ceilings: GF's64 logical desired-selection reservations
(including hidden/Ending members) and RenderCore's64 residency/pin-ledger entries.
Copied component choice is not an automatic GPU-entry hold. Reconciliation can
drop hidden service claims; entry retirement/eviction waits for all actual service
claims, packet pins and fences. Show reacquires a fresh generation before extraction.
Test logical capacity and residency capacity independently. Unused resident entries
may stay cached until trim; native GPU retirement still follows real fences.

## Accounting ownership

- Slot arrays are in charged native mesh payloads, with target sizeof<=4096 B;
  they never inflate every 160-B ComponentRecord.
- Prepared definitions/layouts, batch overlays, created-ref maps, destructors,
  graph scratch and retained-store metadata share the existing unique 4 MiB pool.
- Retained model/layout record maxima are 64 each; population claims reuse the
  bounded 16-Level domain. There is no per-model pool or extra preparation-owner limit.
- RenderCore shared mesh metadata and64 selection rows must fit its existing
  metadata guard, subject to exact compiler/accounting proof; data is stored once
  per qualified mesh, not per Entity/packet.
- The 16-byte appended technical value requires measured World/item/packet layout
  census on both graphs. Raw arithmetic estimates are not acceptance evidence.
- Roots, future model batch credits, Ending/Retiring components and provider leases
  count against the same existing aggregate ceilings until certified release.
