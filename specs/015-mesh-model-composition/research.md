# Research: mesh sections and reusable model composition

Date: 2026-11-12. Feature: [spec](spec.md).
Status: Phase 0 complete; target decisions were accepted under ADR-0028 on
2026-11-12. Alternatives/rationale remain research history, not implementation evidence. Research used read-only source inspection
by three agents (mesh/render, model/authoring, lifetime/validation) and synthesis.
No native build, device run, layout measurement or performance result was obtained.

## R01 — Extend existing modules and isolate semantics

**Decision:** Use C++17, the existing Asset/RenderCore/World/Renderer technical path,
GameFramework component lifecycle and SceneFramework semantic preparation.
WorldLevelTool owns model authoring/cooking; AssetCooker owns technical meshes.
No new module, compile edge, external package or Forge capability.

**Rationale:** Current [module map](../../Docs/Architecture/02-module-map.md)
already permits these edges. GameFramework owns the provider interface in
[PlayLevelContent.h](../../Framework/Source/GameFramework/Public/Host/PlayLevelContent.h),
implemented by SceneFramework. It can be extended without a reverse dependency.

**Alternatives considered:** A model runtime module; GameFramework including
SceneFramework; importing an Unreal object/GC system. All add ownership or edges
unnecessary for one-owner component composition.

## R02 — Preserve old bytes with a separate sectioned-mesh envelope

**Decision:** Keep JETCOOK1/schema1 and old cook recipes unchanged. Introduce
JETCOOK3/envelope3 for sectioned Mesh(kind1), with five typed chunks: vertices,
indices, slots, sections and direct DEPS. Keep JETCOOK2/envelope2 for semantic
documents. Limits: 32 sections and 32 slots per sectioned mesh.

**Rationale:** [CookedPayload.cpp](../../Engine/Source/Runtime/Asset/Private/CookedPayload.cpp)
requires exactly two legacy mesh chunks; reinterpreting them breaks compatibility.
The [current cooker](../../Engine/Source/Programs/AssetCooker/Private/Main.cpp)
also has a separate v1 key recipe that must remain intact.

**Alternatives considered:** Adding optional chunks to JETCOOK1; using a document
body for raw geometry; changing all old material/texture formats. Separate new
encoding scopes the change and preserves all unchanged old vectors.

## R03 — Stable slot keys and strict geometry partition

**Decision:** Slot keys are ASCII [a-z][a-z0-9_]{0,63}, 1..64 bytes. Sort them
lexically in cooked bytes, remap section slot indices, and sort section rows by
firstIndex. A row covers a positive multiple of three indices; rows partition the
entire index buffer without holes/overlap. Spatially disconnected triangles may
belong to the same section; several sections may select the same slot.

**Rationale:** Keys preserve overrides across source reordering. The section table
expresses rendering ranges rather than a gameplay hierarchy. A 64-byte wire key
uses zero padding only when shorter than 64; a full-length key has no terminator.

**Alternatives considered:** Slot-position overrides; semantic names such as
wall/roof interpreted by the engine; one component per section. These would make
authoring fragile or multiply identity/transform overhead.

## R04 — Complete selections are the residency/pin unit

**Decision:** Generalize the existing 64 tuples into 64 complete mesh selections.
A selection contains qualified mesh identity and resolved material IDs/keys for
used slots. A legacy mesh/material pair is the legacy single-section variant.
Each selection retains geometry once and each distinct used material once.
Mesh/material/texture tables, claims and pin records remain independently capped
at 64; scope+selection claims, not instance count, consume claim slots.

**Rationale:** [ContentPin.h](../../Engine/Source/Runtime/RenderCore/Public/ContentPin.h)
pins exact ledger entries. Pinning one whole selection naturally protects every
section. [GpuContentStore.cpp](../../Engine/Source/Runtime/RenderCore/Private/GpuContentStore.cpp)
already deduplicates geometry by AssetId+ContentKey across selections.

**Alternatives considered:** One tuple per section; an additional independent pin
ledger; binding arrays on every Entity. These consume tuple capacity per section,
split readiness, or multiply storage. The new tuple meaning needs explicit ADR
acceptance even though the numeric ceiling stays 64.

## R05 — One extracted item per mesh component

**Decision:** Keep the legacy mesh/material fields in RenderContent and append a
16-byte technical selection ID (domain u64, index u32, generation u32). Legacy
JETCOOK1, including prepared-model nodes, uses the explicit pair and zero ID;
JETCOOK3 uses nonzero ID and zero legacy fields. All-zero None is nondrawable
clear/unbind and reserves no entry. An unresolved ordinary legacy request validates
its actual encoding before drawing and never reinterprets a sectioned mesh.
Resolve only immutable, pinned metadata below the World boundary. Group render
instances by complete selection, then draw its sections with the same transforms.

**Rationale:** [World extraction](../../Engine/Source/Runtime/World/Private/World.cpp)
currently emits one item per drawable Entity. [ICommandList.h](../../Engine/Source/Runtime/GraphicsRHI/Public/ICommandList.h)
already supports DrawIndexed(count, firstIndex, vertexOffset, instances), including
nonzero firstIndex in the existing backend. Keep 128-instance upload batches and
allow multiple batches; no new graphics API is required.

**Alternatives considered:** Flattening all sections into World/packet items;
adding 32 bindings to each item; overloading AssetId bits as a tag. The selected
approach adds a bounded value, whose actual aligned World/packet cost must be
proved. Failed proof requires design correction, not a silently larger budget.

## R06 — Readiness and material changes are whole-component operations

**Decision:** Resolve instance > model-node > mesh-default by slot key.
Perform check, candidate resolution, complete capacity reservation, World-value
apply, then native-state commit. Rejection preserves old state; an accepted
loading/failed selection remains selected without automatic fallback. All required
sections/resources/pipelines must be ready before emitting any section of that
component. Independent ready components continue.

Copy slot keys/defaults/overrides into charged StaticMeshComponent native storage;
keep ComponentRecord<=160 B. Legacy ambiguous whole-material calls reject the new
variant. Hidden and Ending members retain GameFramework logical reservations
(64 distinct desired choices). Separately, RenderCore has64 resident/pinned ledger
entries; hidden entries can evict after actual claims/pins/fences drain. Copied
settings survive eviction and show reacquires a fresh exact token.

**Rationale:** [PlayVisuals.cpp](../../Framework/Source/GameFramework/Private/PlayVisuals.cpp)
already reserves before applying a visual. A packet must never observe later
edits to a component's mutable binding arrays.

**Alternatives considered:** In-place editing of a pinned binding table; drawing
ready sections only; retaining a silent old-material fallback. These make the
observed result differ from the accepted selection.

## R07 — A model is semantic data, not another simulation object

**Decision:** Add ModelDocument(kind6), JETCOOK2/DVAL1/semantic1, authored as
.jetmodel with jetasset/1 identity sidecar. Add opt-in Level semantic4 with an
object model reference, per-node overrides, preparedModels and runtimeMaterials.
Nodes are scene-only or mesh parts; root is the existing owner @root. Legacy
JETCOOK1 model nodes require an explicit material and expose virtual slot material;
new sectioned nodes use cooked slot defaults. This preserves the spec's independent
model-composition test with existing one-material assets.
No nested recipes, cameras/behavior factories in the model, ownership transfer,
runtime IDs or code names in persisted model data.

**Rationale:** SceneFramework already owns graph validation and registered
component construction. A single-node model also supplies a public runtime path
for a sectioned mesh. Project behavior/cameras remain explicit owner components.

**Alternatives considered:** A streamed Level per model instance; arbitrary prefab
inheritance; source parsing inside gameplay. Existing Level streaming permits one
instance per Level asset and is a different lifetime.

## R08 — Retain prepared definitions separately from transient plans

**Decision:** Add one provider-owned PreparedModelStore inside the same source-owned
4 MiB plan/config pool. Retain up to 64 model definitions and 64 copied mesh layouts
(subject to actual bytes/catalog capacity), with 16-Level claims and exact content/
Level generations. Mutable pending-admission maps are separate charged blocks.
Four simultaneous preparation owners and all existing aggregate ceilings remain.

**Rationale:** [LevelContentSession.cpp](../../Framework/Source/SceneFramework/Private/LevelContentSession.cpp)
disposes startup/stream PreparedLevel plans after activation. Borrowing those
configs for future runtime creation would dangle. Retention is a new lifetime
category, not existing plan behavior. Layout metadata is copied before temporary
mesh requests are released.

**Alternatives considered:** Keeping every whole Level plan alive; caching uncharged
copies; a pool per model; holding pointers in components. All retain unnecessary
data or bypass current accounting.

## R09 — Invert runtime creation through the existing host seat

**Decision:** GameFramework owns PreparedModelRef and checked PlayLevel lookup/
CreateModel operations. SceneFramework implements describe/reserve/compose through
the lower-owned provider seat. Require a prepared definition; CreateModel starts
no IO/source parsing. Reserve owner, root, all expanded components/native bytes,
commands and charged copied overrides before the owner factory runs.
A batch reservation is consumed, not charged again, by normal component admission.

Use the registered SceneObject factory and existing checked component builder.
Composition happens at the normal finite managed boundary, before owner OnCompose.
Pending construction leases retain immutable data until composition/cancellation
drains. Public refs pin nothing and never rebind after Level close.

**Rationale:** Current ComposeObject is plan-specific. A provider bridge avoids
GameFramework -> SceneFramework and avoids inventing a second lifecycle.

**Alternatives considered:** Calling a SceneFramework factory from public GF code;
running OnCompose synchronously inside CreateModel; checking capacity without
holding future component credits. The latter can overbook between callbacks.

## R10 — Package closure and residency are different sets

**Decision:** Every nonzero mesh default, model node override and declared runtime
alternative belongs to package/key dependencies. Only effective used slots and
explicit population resources form resident demands. New Level-v4 metadata
separates direct packageDeps, preparation definitions/layouts, effective population
demands and package-only choices. Do not make old v1-v3 projection change.

**Rationale:** Existing HoldLevel requests every LevelDocument.dependencies entry.
Simply unioning new model/default/runtime edges there would eagerly retain assets
for unused slots and alternatives. Asset remains generic; SceneFramework projects
semantic demand sets after pure metadata validation.

**Alternatives considered:** Loading all transitive package dependencies; omitting
unused defaults from keys; resolving slot keys only after gameplay construction.
These respectively waste residency, lose deterministic dependency tracking or
violate preconstruction validation.

## R11 — Keep tooling narrow, explicit and transactional

**Decision:** Add JETMESH2 technical source to AssetCooker, consuming an explicitly
supplied technical catalog for referenced materials. WorldLevelTool owns .jetmodel,
Level-v4, identity operations and canonical DVAL. Existing old CLI defaults remain.
No bulk migration is required: old content remains readable. A new explicit
schema4 migration, if supplied, needs its own source-change guarded operation.

**Rationale:** AssetCooker must not acquire Framework dependencies, and the current
WorldLevelTool host parser already has identity/transactional publication rules.
Reuse its TOML parser without adding a library.

**Alternatives considered:** General model import now; technical geometry parsing
inside SceneFramework runtime; automatically rewriting all old Levels.

## R12 — Evidence must be new, bounded and scoped

**Decision:** Use current native suites/matrix plus a new Feature 015 cooker and
production protocol. Test 12 model instances across two Levels and 100 settled
cycles, exact sharing, per-slot mapping, holder reasons and fixed-watermark drain.
Maintain independent real Sandbox/ContentValidation consumers before extracting
new shared model mechanisms. Retain old result meanings and all failed attempts.

**Rationale:** Feature 014 component probes certify four meshes and behavior
mutations, not multi-section models. Current statistics do not fully distinguish
Level/preload, reusable cache, preparation, packet and incomplete GPU-fence holds.

**Alternatives considered:** Relabeling old component logs; inferring visual
correctness from readiness; inferring safety from sleep/no crash; increasing caps
to make the demonstration pass.

## R13 — Writable graphics admission without a reverse edge

**Decision:** Inject EngineRuntime-owned IGameMeshSelectionAccess through
RuntimeInitializationContext before gameplay. An EngineRuntime-private adapter
implements the facade by delegating downward to Renderer/RenderCore; Renderer
does not include or implement the higher-owned interface. GF privately consumes
the facade; ordinary headers expose no service pointer.

Reserve/commit/cancel covers selection, scope-claim and resource-table credits.
Actual CPU/GPU byte and per-frame upload admission remains later bounded work,
reported as Loading/Failed. Explicit release/reacquire handles hidden eviction;
the facade/store outlive teardown and packets. Do not repurpose read-only Query.

**Rationale:** Current IGameVisualStatus only observes; atomic mutation needs a
writable seat to obtain a checked technical token before World apply.

**Alternatives considered:** Admission through Query, graphics in the semantic
model provider, or Renderer -> EngineRuntime. These break the observation boundary
or dependency direction.

## Research closure

All design unknowns identified in Technical Context have concrete accepted target
decisions above. Exact compiler layouts remain an implementation proof gate with
an explicit stop/correction rule; they are not unresolved product semantics.
The spec's Session 2026-11-12 confirms Windows/MuMu acceptance and valid mesh
defaults for used slots. These product clarifications do not accept the ADR.
Later ADR acceptance is recorded in the decision from the owner's review-and-finalize
instruction. Exact execution selections, compiler fit and actual evidence remain
separate gates. See [data model](data-model.md), [contracts](contracts/README.md)
and [quickstart](quickstart.md) for Phase 1.
