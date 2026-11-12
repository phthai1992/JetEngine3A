# 0028: Render mesh sections through complete selections and prepare reusable model graphs

- Status: Accepted
- Accepted: 2026-11-12 by the repository owner / current task requester for the listed affected scopes
- Date: 2026-11-12
- Decision owners: Asset/AssetCooker; RenderCore/Renderer; World; EngineRuntime; GameFramework; SceneFramework/WorldLevelTool; Launcher/catalog composition; Projects; Windows/Android build, validation and architecture owners
- Scope: sectioned mesh format, material selection/overrides, semantic model/Level-v4 composition, retained preparation lifetime and bounded runtime creation
- Partially supersedes: ADR-0016, ADR-0022, ADR-0025, ADR-0026, ADR-0027 — see exact scopes below
- Superseded by: none

## Approval and authority

The repository owner / current task requester instructed review and finalization
of this actual ADR after the three-round Feature 015 review. Exact instruction:

> ADR-0028 là gì, xem rồi chốt luôn

The instruction delegates finalization of the submitted decision. Following the
consistency/boundary review, acceptance is recorded on 2026-11-12 for the complete
decision-owner scope listed above. Earlier spec/plan requests and clarification
answers remain product inputs, not retroactive approval evidence.

| Affected owner scope | Approver | Date | Evidence |
| --- | --- | --- | --- |
| Asset / AssetCooker | Repository owner / current task requester | 2026-11-12 | Review-and-finalize instruction quoted above |
| RenderCore / Renderer / World | Same repository owner | 2026-11-12 | Same instruction for this submitted decision |
| EngineRuntime / Launcher catalog composition | Same repository owner | 2026-11-12 | Same instruction |
| GameFramework | Same repository owner | 2026-11-12 | Same instruction |
| SceneFramework / WorldLevelTool | Same repository owner | 2026-11-12 | Same instruction |
| Project consumers | Same repository owner | 2026-11-12 | Same instruction |
| Windows / Android build, validation and architecture | Same repository owner | 2026-11-12 | Same instruction |

Acceptance authorizes target contracts, not implementation or measured layout/
native/device acceptance. Current source still implements predecessor behavior.
Dependent work must verify authoritative synchronization and pass the remaining
two-consumer, accounting, implementation and evidence gates. No task marker or
historical review result is changed merely by this acceptance.

[Feature 015](../../../specs/015-mesh-model-composition/spec.md) and its
[plan](../../../specs/015-mesh-model-composition/plan.md) contain requirements and
proof gates, not implementation/device acceptance. No new Forge boundary or
constitution amendment is required or authorized by this decision.

### Exact accepted partial supersessions

- ADR-0016: initial one-primitive mesh encoding/kind restrictions only for the
  new JETCOOK3 Mesh and generic ModelDocument kind6. Keep JETCOOK1 bytes/key recipes,
  IDs, CPU/GPU separation, host adapter and all other clauses.
- ADR-0025 D2/D4/D6: document/catalog support for kind6, Level-v4 composition,
  package-versus-resident projection and retained prepared-model configurations
  inside the same pool. Keep one World, Level membership, budgets and certified
  rollback/close semantics.
- ADR-0026 D2: admit opt-in Level-v4 alongside existing versions. Keep Level-root/
  World-root modes, main/additive authority, viewpoint and manager semantics.
- ADR-0027 D8/D9/D10/D11: extend the first whole-mesh adapter to sectioned selections,
  new source/codec/Level semantics, new retained configuration category, bounded
  model admission and complete-selection tuple meaning. Keep component ownership,
  hooks/cohorts, checked borrows, root, no cross-owner attachment and exact ceilings.
- ADR-0022: extend resource-entry contents to whole selections and append a
  technical snapshot value only. Keep leases, exact generations, actual fence
  obligations, bounded handoff, backpressure and the current owner-thread consumer.

No unnamed predecessor clause changes. The maintained index records this exact
partial lineage; accepted predecessor bodies stay historical and unchanged.

## Context

Feature 014 delivers extensible components, transforms, mesh/camera adapters and
Level-v3. A StaticMeshComponent currently selects one whole mesh/material pair.
RenderCore shares qualified geometry and pins resources; World emits technical
items and Renderer never traverses gameplay. Users now need material regions,
independent instance overrides and repeatable multi-part model authoring.

Three existing constraints matter: legacy mesh validation requires exactly two
chunks; the resource ledger has64 entries/claims/pins; Level preparation configs
are disposed after activation. Adding chunks to old bytes, one entry/Entity per
section, or retaining pointers into old PreparedLevel would respectively break
compatibility, multiply capacity costs or dangle.

## Decision drivers

- Multiple triangle groups use named slots while each mesh component remains one
  spatial/lifecycle unit.
- A model is reusable data for one owner, with independent instance state and
  shared geometry; no game class per asset.
- Invalid graphs, materials and known expansion requirements reject before their
  corresponding constructors/publication.
- Old bytes, APIs on old inputs and historical approvals/evidence stay meaningful.
- New state fits existing budgets or fails an explicit proof gate.
- Runtime uses prepared cooked definitions and current lifecycles, no importer/GC.

## Considered options

1. Add metadata to old mesh bytes and arbitrary model callbacks.
2. Flatten every section into an Entity/RenderItem and keep one material tuple/section.
3. Introduce a full prefab/asset-object system, native backend types or general importer.
4. Extend existing owners with versioned section metadata, complete immutable
   selections and finite prepared-model composition.

Choose option4. Recorded acceptance authorizes its target contracts;
implementation and measured proof remain separate.

## Decision

### D1 — Ownership and dependency direction

Asset owns generic typed bytes/catalog/request validation. AssetCooker owns new
technical geometry cooking and no Framework dependency. SceneFramework owns
ModelDocument/Level-v4 semantics, pure expansion and retained prepared config;
WorldLevelTool owns source authoring/identity/cooking. GameFramework owns checked
user APIs, batch admission and existing component dispatch. World retains slots/
transforms/extraction; RenderCore retains technical selections/resources/pins;
Renderer consumes pinned values and issues section draws.

Use the existing GameFramework-owned host provider seat implemented above by
SceneFramework. No reverse edge/new module/Core policy or public native type.
FoundationHost stays the accepted private host/read-only byte adapter.
Separately, an injected EngineRuntime-owned writable selection facade is implemented
by an EngineRuntime-private adapter delegating to Renderer/RenderCore. Renderer has
no higher-layer include; IGameVisualStatus remains read-only.

### D2 — Separate mesh version and semantic model format

New JETMESH2 source cooks to JETCOOK3/envelope3 Mesh(kind1), five typed chunks:
vertices, indices, slots, sections, exact direct DEPS. Bound32 sections/slots,
stable1..64-byte ASCII keys, contiguous triangle-index partition. Mesh default
material keys participate in direct dependencies even for unused slots; only used
effective slots require render residency. Every used authored slot requires a
valid nonzero mesh default even if an instance will override it; unused slots may
have no default. Preserve all old source/byte/key paths.

ModelDocument(kind6) uses unchanged JETCOOK2/DVAL1 with semantic1; Level-v4 references
one model per object and optional node overrides, preparedModels and runtimeMaterials.
Model source uses its .jetmodel.meta sidecar with jetasset/1 format and kind=model. Scene/mesh nodes reuse @root,
have unique owner-local keys and form a finite tree. Existing legacy one-material
meshes can be model nodes with explicit material and virtual singleton slot;
their payload is not reinterpreted. No nested model or new material shader feature.

Exact wire/key/grammar contracts:
[mesh content](../../../specs/015-mesh-model-composition/contracts/mesh-content.md)
and [model authoring](../../../specs/015-mesh-model-composition/contracts/model-authoring.md).

### D3 — Complete material selections and technical snapshots

The existing64-tuple capacity becomes64 complete mesh selections across legacy/
new variants. Distinguish GF's64 logical desired reservations from L3's64 resident/
pinned entries: hidden choices can persist after safe GPU cache eviction. Each
immutable resident selection owns one shared geometry use and each
distinct used material use. Mesh/material/texture record caps, claim cap and pin
cap remain64 independently; asset-byte/native GPU budgets do not increase.
Retain exact complete selections through existing generation-qualified pin masks.

Append a16-byte technical selection ID to RenderContent, preserving legacy fields/
initializers. Validated encoding chooses the nonempty variant: JETCOOK1 keeps the
legacy pair even inside a prepared model; JETCOOK3 uses the checked ID. All-zero
None remains nondrawable clear/unbind with no resident entry; partial/mixed/stale
values reject before native access. Identical legacy pairs share one resident
selection across plain/model producers. A cold legacy request validates encoding
before drawing without adding eager IO to old startup paths. Keep one item per Entity. Renderer resolves pinned immutable metadata,
groups instances by complete selection, preflights all materials/pipelines, then
uses existing indexed draw first/count and128-instance upload batches.
Component display readiness requires every required section. No subset pin/render
counts as the complete component and no new RHI/backend API is needed.

### D4 — Per-instance mutation and settings

Resolve instance > model node > mesh default by key. Copy keys, base materials,
model-node presence and instance override/presence into charged native mesh
payloads; equal IDs do not erase origin. ComponentRecord remains<=160 B.
Mutation validates, reserves the full candidate, applies the World value and then
commits copied state. Rejection preserves the old selection; accepted loading/
failure belongs to the new one without implicit fallback. Old packets retain old
immutable bindings. Plain legacy whole-mesh operations keep old-input behavior.
Fixed-layout prepared-model/direct-sectioned components reject SetVisual/SetMesh/
ClearVisual whole-selection replacement; use hide/show/removal instead. A legacy
model's SetMaterial targets its one compatibility binding, while sectioned material
changes name the slot explicitly.
Synchronous reservation covers logical/selection/claim/resource-table credits;
CPU/GPU bytes and per-frame upload admission remain bounded later work.

Hidden/Ending members retain logical choices/reservations. Render claims/cache
follow existing visibility/reconciliation rules; show restores complete content
and may reload after safe eviction. No new scope per component/section/model.

### D5 — Retained preparation and finite runtime admission

One uniquely provider/source-owned PreparedModelStore uses the existing4 MiB pool,
sharing it with transient configs/scratch/maps and pending overlays. Up to64 model
and64 layout records,16-Level claims, four preparation owners, exact generations.
Transfer Level claims at commit; public refs are non-owning and invalidate on close.
Keep private composition leases until callbacks/cancellation/cleanup drain.
This is an explicit new retention category, not the old transient-plan lifetime.

GameFramework owns PreparedModelRef and checked PlayLevel lookup/CreateModel.
The host provider describes exact finite requirements and supplies the registered
SceneObject factory without exposing SceneFramework types downward. Reserve owner/
root/all initially expanded component counts/native bytes, commands and copied
overlays before the factory. Existing builder admission consumes batch credits
once. Model nodes and explicit source members compose in order, bind forward
parents, then owner OnCompose; existing finite cohorts/hooks/rollback apply.
CreateModel starts no IO and rejects until required model/mesh metadata validation
is complete. Its runtime path composes the spatial graph only; project behavior
is added through a Ready owner in later existing cohorts, unlike source-declared
initial extras. Later material/texture payloads still validate before delivery/
upload and may fail after owner admission without falsely claiming zero constructors.

Details: [runtime/rendering](../../../specs/015-mesh-model-composition/contracts/runtime-and-rendering.md).

### D6 — Package membership, residency and tooling

Separate exact direct package dependencies from preparation metadata and effective
population/preload demand projection. Do not feed the new package union to old
HoldLevel. Runtime-only alternatives/unused defaults remain packaged without
unconditional CPU/GPU residency. Preserve v1-v3 behavior.

Host cooking remains transactional and source guarded. New mesh cooking consumes
a validated technical dependency catalog; build integration cooks independent
material sets before sectioned mesh sets and deduplicates only identical shared
dependency descriptors. Existing three-output assumptions remain for old sources
only. WorldLevelTool gains explicit model operations/schema4 opt-in; no-flag
schema2, explicit schema3 and old migration receipts stay intact.
No bulk migration/source hot reload is required.

### D7 — Bounds and safe failure

Keep all existing profile/count ceilings. New bounds32 slots/sections,63 nodes,
64 retained definitions/layouts and native mesh target<=4096 B require actual
aligned compiler proofs. Retained configs compete for the same pool. Include
future reserved components, pending maps, hidden/Ending state, packet fields and
GPU retirement in their owning accounting domains.

A failed fit stops implementation for representation correction under the same
ceilings. It does not authorize raising a budget, lowering8192/64 or omitting
parts. See [limits/proof gates](../../../specs/015-mesh-model-composition/contracts/lifetime-and-validation.md).

### D8 — Observation and evidence

Expose bounded copied per-content hold reasons: Level/preload, preparation/
cancellation, reusable cache, packet and incomplete fence; several can coexist.
Zero PlayObjects is not zero allocation. Safe trim requires actual obligations
drained and must preserve survivor state.

Two real project consumers must be implemented before new shared model extraction.
New Feature015 protocols demonstrate12 instances/two Levels,100 settled cycles,
per-section pixels/mapping, override isolation, sharing, reload and certified drain.
Use the applicable full matrix with explicit device/config/profile provenance.
Do not relabel Feature014 component logs, synthetic controls or MuMu as physical
ARM64/Release callback/performance evidence.

## Consequences

### Positive

- User-authored multi-material/multi-part models use current ownership and resource
  sharing rather than one class or asset copy per instance.
- Compatibility/version/capacity failures are explicit and testable.
- Runtime APIs remain lower-owned and ordinary headers keep native integration out.

### Negative

- Three content generations and old semantic versions must remain covered.
- A complete selection can contain many materials;64 entries do not guarantee
  every selection/material/native pool maximum can coexist.
- Retained config competes with preparation inside4 MiB and can reject earlier.
- New native/World/packet layouts and producer/assessor protocols require real proof.
- No importer, graphical editor, lighting, nested prefabs or automatic batching
  guarantee follows.

## Validation

Headless typed/corrupt bytes, exact key/dependency, graph/constructor/admission,
scope/issuer/generation, override, capacity and packet/fence tests come first.
Compile public contracts/layouts on MSVC and Android clang. Retain old golden
fixtures and full compatibility profiles. Then run both real consumers, fresh
cooking and the agreed matrix/production/visual observations with full provenance.
Documentation checks passing do not prove implementation or device acceptance.

## Migration or removal strategy

Keep old assets/Levels readable and old CLI defaults stable. New authoring opts
into formats; every supplied migration is explicit/guarded and preserves IDs.
Acceptance must synchronize maintained contracts, owners/layers/module catalog
constraints, resource terminology, test inventory and user guides before dependent
implementation. Do not semantically rewrite accepted predecessor bodies.

Rollback before shipping removes new consumers after draining all preparation/
selection/packet/native work, then removes formats/APIs under a superseding
decision. Once new content ships, removal needs explicit conversion/recook,
consumer migration, retained old reader strategy and a successor ADR. Never
reinterpret new bytes as old data or dispose a service with live pins/leases.

## Revisit conditions

A need for nested models, editable runtime whole-graph replacement, new material/
texture capabilities, cross-owner attachment, higher capacities, worker/render
threads or importer/editor changes requires separately scoped design/approval.
Failure of the same-budget aligned proof stops implementation for a documented
representation correction. A change to an accepted contract or limit requires a
superseding ADR; do not edit this accepted record to waive the failed gate.

## References

- [Constitution](../../../.specify/memory/constitution.md)
- [Module map](../02-module-map.md), [dependency rules](../03-dependency-rules.md),
  [runtime layers](../09-runtime-layers.md), [lifecycle](../04-runtime-lifecycle.md)
- [ADR index](README.md) and accepted records0015/0016/0022/0025/0026/0027
- [Feature research](../../../specs/015-mesh-model-composition/research.md),
  [data model](../../../specs/015-mesh-model-composition/data-model.md)
