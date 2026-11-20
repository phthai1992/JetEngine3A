# Level authoring and migration

Scope: host-only source workflows. Owner: project/Framework tools. Reviewed: 2026-11-08.
Authority: [ADR-0026](../Architecture/Decisions/0026-level-centric-management.md).

Author `.jetlevel` TOML 1.0 plus sibling `.meta` with stable AssetId. Schema 1 keeps
leaf populations; schema 2 adds optional local viewpoint and 0..3 distinct
`initialStreamingLevels` project-relative paths. An empty main needs no World wrapper:

```toml
format = "jetlevel"
version = 2
name = "Main"
dependencies = []
objects = []
```

For populated files use `[[objects]]` instead of `objects=[]`. Each record has
local UUID, registered type/data version, finite placement, flags and logical
visual IDs. Viewpoint fields are object, verticalFovRadians, nearPlane and farPlane;
the object belongs to this population. No implicit viewpoint/cross-Level attachment.
Reject unknown/mixed fields, duplicates, cycles and path/case collisions.

Project.psd1 schema 3 retains checked factories and optional AdditionalLevelRoots.
Config/DefaultEngine.ini uses `[Levels] GameDefaultLevel`; EditorStartupLevel is
optional and independently validated, not an automatic shipping root. Include all
manual runtime targets in package roots/closure. Schema-2 `[Worlds]` mode is explicit
compatibility; never mix fields or reinterpret World IDs as Level IDs.

Use [WorldLevelTool](../../Framework/Source/Programs/WorldLevelTool/README.md) and
the generator/cook path. Host-only codecs validate settings before constructors;
Runtime receives immutable cooked catalogs. Direct DEPS, transitive package closure
and resident demands differ; see [cooked content](../Architecture/Contracts/cooked-content.md).

## Guarded migration

Preserve source Worlds/Common/leaf identities. Each old World maps to a distinct new
entry Level with a new AssetId; shared Common does not merge Default and Alternate.

1. WorldLevelTool `migrate-world` or `migrate-project` with source/destination or
   mapping uses `--dry-run --out <plan.json>` to produce a structural plan.
2. [PrepareLevelMigration](../../Scripts/Build/PrepareLevelMigration.ps1) materializes
   an isolated ignored candidate, cooks it and runs the selected project's real
   codec checker without gameplay construction. Inspect `-?` for exact arguments.
3. Apply with matching `--plan`, `--validation` receipt and original selection.
   Recheck all inputs/preimages/prospective output hashes before source publication.
4. Inspect committed journal/package. Structural success is not native/API/APK
   acceptance; build both graphs for public/format changes.

States are Prepared, Validated, Applying, Committed or RecoveryRequired. Publication
is per-file; interrupted writes require explicit mutually exclusive `--resume` or
`--rollback` journal modes. Verify published/preimage bytes; user edits cause named
conflicts. Refuse overlap, existing destinations, stale receipts, ambiguous viewpoints
and partial-success claims. Never delete source Worlds or silently undo committed
journals. Both project checkers/host tests are in the shared build catalog.

## Explicit component schema and in-place upgrade

[ADR-0027](../Architecture/Decisions/0027-extensible-playobject-components.md) adds
Level semantic schema 3. Use `--schema 3` with `new-level` or `create-starter`;
omitting the flag retains schema 2. V3 declares keyed components and selects a
camera by owner UUID/component key. Declare every component asset explicitly in
Level.dependencies. See the [complete syntax](../../specs/014-playobject-components/contracts/level-format.md).

For a v1/v2 Level, use `migrate-level --project-root <root> --source <relative.jetlevel>
--schema 3 --dry-run --out <ignored-plan.json>`. Review the exact before/after bytes,
then run [PrepareComponentMigration](../../Scripts/Build/PrepareComponentMigration.ps1)
with `-Project`, `-ProjectRoot`, `-Plan` and a fresh ignored `-OutputDirectory`.
The helper certifies an isolated candidate using the real selected codecs. Apply
with the same source/schema plus `--apply --plan <plan> --validation <receipt>
--journal <ignored-journal.json>`. For an interrupted transaction, pass only
`--project-root` and `--resume <journal>` or `--rollback <journal>` to migrate-level.

LevelUpgradeV3 schema-2 records cannot replay schema-1 World migrations. The Level
AssetId/sidecar, owner UUIDs/data and opening references stay stable. Old visuals
become legacy_visual with inferred assets materialized as explicit dependencies;
the old viewpoint becomes legacy_camera with identity local placement. Conflicting
keys or changed preimages/checker/codec artifacts reject. Apply never starts from
load/cook, and this implementation's fixtures migrate only isolated source copies.

## Model-v1 and opt-in Level semantic schema 4

[ADR-0028](../Architecture/Decisions/0028-mesh-sections-and-model-composition.md)
adds `.jetmodel`/`.jetmodel.meta` assets (`format = 'jetmodel'`, `version = 1`) and
opt-in Level semantic schema `4` (`new-level --schema 4`). Schema `4` adds
`preparedModels`, `runtimeMaterials`, placed model components, and optional
`[objects.components.nodeOverrides]` while leaving no-flag schema `2`, explicit
schema `3`, and `LevelUpgradeV3` unchanged (no bulk v4 migration). `WorldLevelTool`
also supports `new-model`, `canonicalize`, `duplicate`, `move`, and `--include-optin-models`
two-pass cooking; see [mesh and model authoring](mesh-and-model-authoring.md).
