# Accepted target contract: model authoring and Level-v4

Status: Accepted target, 2026-11-12; governed by [ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).
Owners: SceneFramework/WorldLevelTool for semantics, Asset for generic envelope/
catalog checks, GameFramework for admission/lifecycle.

## Model-v1 source and identity

A .jetmodel is strict host TOML with format="jetmodel", version=1, a 1..128-byte
UTF-8 name and ordered nodes array of length1..63. Identity is in its adjacent
.jetmodel.meta sidecar (the existing SidecarPath appends .meta), using
format="jetasset", version=1, nonzero assetId,
new kind="model". Existing World/Level sidecars retain their meaning.

A node has these fields; unknown fields reject:

| Field | Required/default | Meaning |
| --- | --- | --- |
| key | Required | Existing owner-local ASCII key, 1..64 bytes, not reserved @ |
| kind | Required: scene or mesh | Built-in scene-only or sectioned-mesh node |
| parent | Default @root | Same model node key or implicit owner root |
| transform | Default identity | translation[3], rotation[4] xyzw unit quaternion, scale[3] |
| visible | Default true, mesh only | Mesh-local visibility; invalid on scene-only nodes |
| mesh | Required only for mesh kind | Technical Mesh AssetId in the supplied catalog |
| material | Required for a legacy mesh, forbidden for a sectioned mesh | Explicit legacy singleton baseline |
| materials | Optional for sectioned mesh only | Keyed material-ID table overriding actual mesh slot defaults |

Transforms use finite binary32-as-binary64 semantic normalization, like current
built-in Level data; reject invalid quaternion/unsupported transform values.
Scene-only nodes are pivots; they have no render material/visibility channel.
Model meshes may be existing JETCOOK1 geometry or new JETCOOK3 geometry. A legacy
mesh has a synthesized singleton layout covering its entire index buffer, with
virtual slot material and baseline from the required node material field. The
model node therefore works with existing one-material assets without recooking
them; its virtual slot is new model semantics, not a change to old payload bytes.
New JETCOOK3 mesh baselines come from their actual slot defaults. The legacy
virtual slot is a compatibility binding, not an authored mesh slot for FR-003/
FR-006 validation. Never accept a missing used JETCOOK3 default by routing it
through this adapter; legacy bytes stay unchanged.

materials contains at most32 unique valid slot keys, mapping to nonzero Material
AssetIds. Mesh layout metadata is validated before the node's configuration is
accepted. No node declares its own root, nested model, owner type, camera, script/
behavior factory, code symbol, ObjectId/EntityId, native handle or live state.
Author cameras/project behavior as explicit components of the owner in the Level.

## Cooked ModelDocument

AssetKind6, JETCOOK2/envelope2, DVAL encoding1, semantic version1. It uses the
existing DVAL/DEPS two-chunk layout. Source paths/debug positions are not persisted;
mesh/material fields are canonical UUID strings. Array order is significant;
table order is canonical. Model source kinds are fixed semantic data, not runtime
reflection or ClassInfo serialization.

Model direct DEPS is exactly node mesh IDs, singular legacy node.material IDs
and every value in sectioned node.materials tables,
sorted/deduplicated, with catalog ContentKeys. Default material/texture edges
remain owned by their mesh/material and are not flattened into the model.
Asset checks generic envelope/dependency integrity; SceneFramework recomputes the
exact semantic set, kinds, source grammar and graph.

Use the existing length-prefixed JetWorldLevelCook/1 recipe with kind6 and actual
semantic1. Level-v4 uses kind5/semantic4. Do not change old kind4/5/semantics1..3
recipe or bytes. Model, material and mesh edits invalidate dependent keys through
exact DEPS; path-only moves preserve identity and canonical UUID references.

## Level semantic4 additions

Keep current Level fields, explicit components and main-only camera/opening rules.
Add the following opt-in fields; old v1-v3 readers/normalizers retain exact behavior:

- objects[].model: table with asset (source project-relative .jetmodel path;
  cooked canonical ModelDocument UUID) and optional nodeOverrides array.
- nodeOverrides: at most63 rows with unique node key and optional transform,
  visible and keyed materials. Only mesh nodes accept visible/materials.
  Rows cannot change node key, parent, kind or mesh, insert/remove a node or
  reference another model. Transform overrides replace the complete local TRS.
- preparedModels: root array of unique model paths/IDs intended for runtime
  creation even when no authored instance uses them; limit64 subject to catalog.
- runtimeMaterials: root array of unique Material IDs that may be selected at
  runtime; package-only alternatives, limit64 subject to total catalog.

Each object may reference at most one model. Existing object UUID/type/dataVersion/
data/transform still belong to the owner. jet.scene.object is the ordinary data-only
owner, but registered project owners may also use a model plus their own OnCompose.
objects[].model cannot mix with legacy object.visual. Explicit camera/behavior/
mesh components may coexist when all keys are distinct. A saved camera must still
target an explicitly declared camera; models contain none.

For direct sectioned components, keep type jet.mesh but add dataVersion2 with mesh
AssetId, optional materials table and visible flag. Those materials are initial
instance overrides; reset returns to mesh default. dataVersion1 remains unchanged
and selects only legacy whole-mesh/single-material content. No new public runtime
mesh-loader seat is needed: a single-node prepared model provides runtime creation
of a sectioned mesh; layout retention is provider-internal.
Direct dataVersion2 components also receive validated/copied layouts during pure
preparation, with an internal retained-layout claim bound to that exact Level.
Their constructors copy settings; no PreparedLevel pointer survives activation.

### Pure expansion and rejection

1. Resolve all direct model references and preparedModels against the selected
   immutable catalog. Request/validate definition and mesh metadata in bounded
   prepare/poll steps; do not mark Loaded after only queueing requests.
2. Copy layouts/definition settings into the shared prepared store. Resolve each
   declared node using instance > node > mesh default; all used slots must resolve.
3. Expand model nodes in source order, then explicit owner components. Validate
   the combined keys/parents/cycles, camera target, transforms, slot/kind/dependency
   data and count/native/plan limits before the corresponding owner constructor.
4. Count one implicit root per owner exactly once. Reject duplicate keys rather
   than prefixing/overriding. OnCompose additions remain checked and use remaining
   capacity; an owner that fails composition is not published partially.
5. Construct using existing registered checked builder/codecs and lifecycle;
   construct no objects/components during data-only preload.

Models are a composition source, not opaque factory callbacks that can create an
unbounded or unrelated graph. Existing source/component codec preflight and
constructor-count witnesses remain required in both real project checkers.

## Direct package dependencies versus demands

For Level-v4, exact direct DEPS is the union of existing explicit config/technical
deps, direct object model IDs, preparedModels, node override/runtimeMaterials IDs,
direct sectioned component mesh/material IDs and initial Level refs. Transitive
model/mesh/material edges remain with their owner, and initial Level references
remain package/opening edges rather than resident population demands.

The semantic decoded structure exposes separate packageDeps, prepareDefinitions/
layouts and effectivePopulationDemands. Old LevelDocument.dependencies semantics
are unchanged on versions1..3. Never pass the new package union to old HoldLevel.

Prepare may temporarily request mesh bytes to validate metadata, then release
temporary requests after charged copies are stable. The population/preload hold
includes selected effective technical assets and explicit resident codec demands.
Unused mesh defaults, unselected node defaults and runtime-only alternatives stay
package-only. Prepared runtime-only model definitions retain config/layouts; they
do not instantiate owners or force all possible render choices resident.

An override to an unknown key, wrong kind or material outside the selected catalog
rejects without changing a live choice. Runtime alternatives must be packaged
explicitly. This feature adds no arbitrary file/path load during gameplay.

Required model documents and geometry/layout payloads must validate before the
corresponding owner constructor; until then preparation remains Preparing.
This does not eagerly load every package-only material/texture alternative.
A later read must validate its actual bytes before payload delivery/upload; IO/
integrity errors then produce Failed for the accepted choice, not a false
preconstruction-zero-constructor claim or partial Ready geometry.

## Prepared-store lifetime

One provider-owned PreparedModelStore uses the existing source-owned 4 MiB
plan/config storage. It retains immutable definitions and copied layouts after
the transient PreparedLevel is disposed. At most64 definition records and64
layout records, plus bounded Level-generation claims; actual allocated bytes can
reject earlier. Preparation owners remain at most4; populations remain16.

Startup/stream commit transfers definition claims to the resident Level binding;
rollback cancels provisional claims and waits for request/callback acknowledgement.
Level close revokes public references immediately, then releases its claims only
after pending compositions and borrows drain. Shared definitions survive a closing
Level while another Level claim exists. A failed certified close retains its
blocks/charges. No record reuses an old generation.

Mutable per-instance overlay/created-ref/batch-admission data is allocated
separately from immutable definitions but from that same pool. Components copy
their own settings, so a Ready component borrows no definition memory.

## Host operations

WorldLevelTool gains new-model --project-root --path --name; extends validate,
canonicalize, duplicate, move and cook to ModelDocument and its sidecar; accepts
new-level/create-starter --schema 4. Existing no-flag schema2 and explicit schema3
output remain unchanged. These new operations are design targets, not commands
currently available.
new-model writes a valid one-node scene/pivot scaffold (key=pivot,parent=@root),
not an empty node list. Its flags need no geometry/import parameter.

cook retains --project-root/--platform/--asset-manifest/--out and discovers
referenced models through checked project-local sources. Validate real project
codecs/combined graphs before apply/publication; a structural parser alone cannot
certify gameplay composition. Transactional output includes all direct/transitive
closure and preserves the previous package on failure/interruption.

Canonicalize preserves authored AssetId and ordered nodes. Move preserves identity
and updates known project source referencers under existing guards; duplicate
creates a new model AssetId while preserving technical references. Conflict,
path/case/symlink escape, duplicate identity and source-change protections remain.
No automatic migration or hot replacement: changed content takes effect through
a new cook/preparation and explicit instance/Level recreation. Old live instances
and frame packets retain their original copied/qualified state.

No Level-v4 bulk migration is required for this feature. If added later/in scope,
it must be a new explicit guarded operation; do not repurpose LevelUpgradeV3 or
relabel its receipts. Existing source and historical approvals/evidence stay intact.
