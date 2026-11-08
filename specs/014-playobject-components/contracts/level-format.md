# Level-v3 Component Authoring Contract

## 1. Version and ownership

SceneFramework owns semantic Level v3; WorldLevelTool parses/canonicalizes/cooks
host source. Existing Level v1/v2 stay readable and keep their original meaning.
Definition envelopes remain JETCOOK2 with DVAL/DEPS; technical assets remain
JETCOOK1. Do not teach Asset component types or bump unrelated project/manifest
formats. ContentKey includes actual semanticVersion=3 through the existing recipe.

## 2. Object and component grammar

V3 retains object id/type/dataVersion/name/updateEnabled/visible/transform/data.
An optional ordered components array contains:

| Field | Meaning |
| --- | --- |
| key | required owner-local key, data-model C01; no reserved @ keys |
| type | required stable codec type key, C11 |
| dataVersion | required supported positive version |
| updateEnabled | optional false by default |
| data | required table, per-block/aggregate custom-data limits C15 |
| scene | optional parent/local TRS; valid only for spatial registered types |

Scene parent defaults to @root; transform defaults to identity. If supplied, each
transform has complete translation/rotation/scale arrays under current finite,
normalized and exact scalar rules. Custom behavior cannot acquire a transform
merely by adding a scene table.

V3 rejects object.visual; component-authored and legacy root visuals must not be
mixed implicitly. Empty objects/components arrays are valid. Unknown fields,
duplicate keys, non-scene/dangling parent and cycles reject. Forward parent keys
are resolved over the complete finite owner graph, without constructor order tricks.

~~~toml
format = "jetlevel"
version = 3
name = "Components"
dependencies = [
  "71b70d5a-30b8-49dc-bb48-97cc3c300001",
  "71b70d5a-30b8-49dc-bb48-97cc3c300003"
]

[viewpoint]
object = "2eba226f-5fd7-4d1f-8314-5ea9f8c13fd8"
component = "camera"

[[objects]]
id = "2eba226f-5fd7-4d1f-8314-5ea9f8c13fd8"
type = "jet.scene.object"
dataVersion = 1
name = "Rig"
[objects.data]
[objects.transform]
translation = [0.0, 0.0, 0.0]
rotation = [0.0, 0.0, 0.0, 1.0]
scale = [1.0, 1.0, 1.0]

[[objects.components]]
key = "body"
type = "jet.mesh"
dataVersion = 1
[objects.components.scene]
parent = "@root"
[objects.components.scene.transform]
translation = [0.0, 0.0, 3.0]
rotation = [0.0, 0.0, 0.0, 1.0]
scale = [1.0, 1.0, 1.0]
[objects.components.data]
mesh = "71b70d5a-30b8-49dc-bb48-97cc3c300001"
material = "71b70d5a-30b8-49dc-bb48-97cc3c300003"
visible = true

[[objects.components]]
key = "camera"
type = "jet.camera"
dataVersion = 1
[objects.components.data]
verticalFovRadians = 1.0
nearPlane = 0.1
farPlane = 1000.0
~~~

T070-T085 implement v3 parse/cook/runtime syntax, explicit starter generation,
guarded migration and real project checker integration. Host normalization
turns built-in binary32 fields into exact canonical values; source 0.1 is valid.
Viewpoint remains main-only and local to this Level's owner graph. Initial
streaming declarations retain v2 rules and also work in v3; no recursive/nested
stream activation is introduced.

## 3. Built-in codecs and project extension

Built-ins: jet.scene (empty data), jet.mesh (optional mesh/material pair, optional
visible=true), jet.camera (required FOV/near/far). Built-ins use dataVersion=1.
Both mesh IDs must be present and valid together, or both absent.

Add ComponentTypeCodec to WorldTypeRegistry: stable key/version/ClassInfo,
pure decode(context,out settings), dependencies(out ids), and construction
through an owner/component builder. Existing owner codecs stay supported.
Register a component codec in both the real project content checker and the
application; runtime type registration is a distinct matching step.

The descriptor follows the existing explicit owner-codec pattern:

~~~cpp
struct ComponentTypeCodec {
    const char* key;
    std::uint32_t version;
    const ObjectRuntime::ClassInfo* type;
    Core::RuntimeResult (*decode)(WorldValue, PlanDecodeContext&, const void*&);
    Core::RuntimeResult (*dependencies)(WorldValue, const void*, CodecDependencies&);
    GameFramework::PlayComponentCreateResult (*construct)(
        GameFramework::ComponentBuilder&,
        const GameFramework::ComponentSpawnDesc&, const void*);
};
~~~

Functions/ClassInfo are process-lifetime borrows; decode/dependencies have no
gameplay authority. Construct borrows settings only for that call and copies them.
The Host checks each construct result against its descriptor and builder scope:
exactly one new member, matching owner/key/ClassInfo and no reserved root. Success
with an invalid, pre-existing, foreign or wrong-type ref, extra admissions, or
failure after an admission rejects and rolls back the initial composition.
This detects codec implementation faults; it is not a claim that pure data
preflight can predict arbitrary constructor code.

All component asset references, including jet.mesh, must be present in explicit
Level.dependencies. Project codecs own additional dependency semantics; generic
WorldLevelTool does not inspect arbitrary project fields. Preserve old visual
dependency handling for v1/v2. Material texture transitives use existing catalogs.

## 4. Host normalization and pure validation

SourceDocumentParser dispatches by version: old viewpoint lens fields for v1/v2,
owner/component target for v3. Normalize nested component scene TRS and known
jet.camera lens values using the existing finite float policy.

Do not blanket-round custom component data. Custom codecs decide their own
scalar interpretation. Unknown fields/type versions and custom-data depth/bytes
retain their failure semantics.

Generic host parse/cook validates structure/canonical bounds. The selected
project's real codec checker and runtime preflight validate project semantics
with gameplayConstructors=0. A generic successful cook is not a claim that a
project's arbitrary configuration has passed the real-codec checker.

Preserve canonical limits: 1 MiB envelope/body admission, depth 16, 131072 nodes,
16 KiB/depth 8 per custom data block, 512 KiB owner+component custom data per Level.
Prepared descriptors/configuration/graph scratch and destructor/alignment
overhead share the existing 4 MiB source pool.

## 5. Startup selection and publication

Extend IPlayLevelContentSession with default-success
ComposeObject(PlayLevel,PlayObjectRef,ComponentBuilder&). The private dispatcher
calls it during the owner's limited Compose scope, before owner OnCompose.
PreparedLevel retains a charged mapping from created owner refs to immutable
component plans. Code-created owners absent from that mapping get no declared
members. No public Pending-owner borrow is needed.

Admit authored members in source order initially under @root, record their refs,
then use builder SetScenePlacement in a second pass to bind all declared parent
refs (including forward references). Finally run owner OnCompose and validate the
complete graph before any Prepare. All mapping/scratch bytes are pool charged.

Add default-compatible CompositionRequirements(slot,out) reporting owner count,
declared component count excluding roots, owner native bytes and declared
component native bytes. Its default converts old PopulationRequirements with zero
declared components; GameFramework adds mandatory root counts/bytes exactly once.
Declared counts do not pretend to predict arbitrary owner OnCompose additions.

PopulateWithViewSelection can return owner ref + component key while components
are Pending. Bind the selected camera only after composition/Start through the
private adapter under the main's candidate scope. No author borrow bypass is
created. An invalid/non-camera/missing target rejects required startup; no partial
publication or implicit fallback camera.
The v3 saved target must name an explicitly declared camera component of that
owner; a key created only by opaque OnCompose code is not a valid saved target
in this feature's first version. Pure real-codec preflight checks this before any gameplay constructor.
Code-created/default cameras can be selected later through the normal published
World operation. Runtime startup still rechecks the prepared graph before publish.

Declared expansion can be preflighted before constructors. User OnCompose can add
bounded members only after owner construction; its arbitrary behavior is not
predicted by a source-only checker. Failure after old close follows the existing
worldless recovery rule.

## 6. Authoring and explicit conversion

Extend new-level/create-starter with optional --schema 3, leaving no-flag defaults
and existing source output unchanged. No source is rewritten by load/cook.

Provide explicit migrate-level --source <project-relative-level> --schema 3
with the existing dry-run/plan/validation/preimage/journal discipline. It upgrades
that Level in place only after reviewed matching apply inputs. Preserve AssetId,
owner UUIDs and original preimages/history; never delete unrelated source.
Map a legacy visual to user key legacy_visual and a legacy viewpoint to
legacy_camera with identity local placement and copied lens. Existing/conflicting
keys reject, not auto-rename. Runtime state is not serialized by this conversion.
Materialize dependencies that old root visuals inferred: preserve existing
explicit dependencies and append missing mesh/material IDs in first object
appearance order, mesh before material, deduplicating exact IDs. Otherwise the
new explicit jet.mesh records would fail v3 real-codec validation. Keep owner
custom data and opening references unchanged.

Reuse migration transaction primitives; require isolated fixtures/real-codec
receipt before apply, explicit resume/rollback and conflict detection. Actual
production source migration is not an automatic implementation task.

Do not reuse or relax the old schema-1 World/Project migration validators:
they require World inputs, a distinct new Level ID and a nonexistent destination.
Introduce an operation-isolated protocol for this in-place upgrade:

- Plan SchemaVersion=2, Operation=LevelUpgradeV3, ProjectRoot, source path,
  SourceSemanticVersion=1 or 2, TargetSemanticVersion=3, unchanged AssetId,
  full input hashes and exact output preimage/after-image hashes/bytes.
- Validation receipt SchemaVersion=2 and the same Operation/PlanHash/source
  selection, Passed real-codec checker exit, checker/codec/artifact hashes.
- Journal SchemaVersion=2 and the same Operation, sealed plan/receipt, existing
  Prepared/Validated/Applying/Committed/RecoveryRequired semantics, completed and
  in-flight output records. Cross-operation/version replay rejects.

Add Scripts/Build/PrepareComponentMigration.ps1 to materialize an isolated ignored
candidate, cook/check it with the real selected codecs and emit the v2 receipt.
The old PrepareLevelMigration script and v1 receipts retain their old meaning.
Share only verified file/hash/locking/publication primitives after operation-
specific validation; do not make an existing World migration overwrite a source.
Sidecar bytes/AssetId and untouched owner IDs must be checked unchanged.

## 7. Compatibility oracles

Keep v1/v2 golden wire/hash vectors unchanged and add v3 vectors to
Tests/Integration/WorldLevelWireOracle.py. Update the old schema-3-unsupported test
to reject schema 4 while retaining 1/2 acceptance.
Asset envelope tests cover generic nested DVAL/corruption only; SceneFramework
owns component keys/types/dependencies. Preload Loaded constructs zero gameplay
objects/components; activation consumes the retained validated graph.
