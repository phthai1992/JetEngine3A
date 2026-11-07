# Level authoring and migration

Scope: host-only source workflows. Owner: project/Framework tools. Reviewed: 2026-11-07.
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
