# WorldLevelTool

Scope: implemented module contract. Owner: WorldLevelTool. Reviewed: 2026-11-12.

WorldLevelTool is an implemented Windows host program. It parses pinned TOML 1.0 and
narrow INI, validates/cooks semantic definitions, manages source identities and guarded
migrations. It does not link project gameplay or certify real codecs by structural
parsing.

Isolated per-project checkers bind validation receipts before apply. Journaled
publication has explicit resume/rollback conflict guards; no implicit runtime import or
source deletion.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/cooked-content.md).

## Module ownership

WorldLevelTool owns host-only strict TOML/INI/sidecar parsing, identity-preserving
source edits and deterministic World/Level cooking. It consumes public SceneFramework
and Asset contracts and never owns runtime gameplay, GPU resources or a project
registry. Pinned toml++ v3.4.0 and MIT notices remain a private Windows host capability.

## Module contract

The [CLI](Private/Main.cpp) accepts checked project/output roots and returns nonzero
failures with source/field provenance. WorldLevelTool validates the complete dependency
closure before staged package publication. [Wire semantics](../../../../specs/012-world-level-streaming/contracts/cooked-content.md)
specify canonical DVAL, exact direct DEPS and length-prefixed SHA-256 components,
including DEPS bytes. Repeated identical cook outputs preserve bytes and timestamps.

Source pairs publish their sidecar last; canonical save preserves identity and array
order, and move updates World/config/root referencers.

## Module errors

Unknown/duplicate keys, invalid UTF-8, unsupported source versions, malformed
identity/path, case collisions, invalid defaults, wrong dependency kinds and incomplete
pairs reject without fallback. A failed cook preserves the previous successful package.
Interrupted temporary/backup directories require inspection.

Structural host checks do not replace project-linked codec preflight or actual
GPU/device evidence.

## Module compatibility

[Accepted ADR-0025](../../../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md)
authorizes this Framework host program after the two project proofs. Engine AssetCooker
remains independent; optional technical namespaces do not change v1 keys or bytes. No
parser/library types enter Runtime or ordinary gameplay headers.

## Level-v3 parsing and cooking (T071, T078-T079)

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
authorizes component source parsing, graph/data/dependency validation, canonical
cooking and explicit Level-v3 authoring here. Normalize built-in scene TRS/camera
binary32 fields without rounding arbitrary custom data. Preserve v1/v2 wire/key
vectors, technical JETCOOK1 and project/manifest formats. Real project checkers
still certify codecs/configuration before gameplay construction.

Explicit `new-level` and `create-starter --schema 3` generate component source;
no-flag output remains schema 2. `migrate-level --source <relative.jetlevel>
--schema 3 --dry-run --out <ignored-plan.json>` plans an in-place upgrade.
[PrepareComponentMigration](../../../../Scripts/Build/PrepareComponentMigration.ps1)
cooks an isolated candidate and checks it with the selected project's real codecs.
Apply requires matching `--apply --plan --validation --journal` and the same source/schema;
recovery takes `--project-root` and either `--resume <journal>` or `--rollback <journal>`.

LevelUpgradeV3 plans/receipts/journals use operation-isolated schema 2. They preserve
Level AssetId/sidecar, owner UUIDs/data and opening references, convert old visual/viewpoint
records to legacy_visual/legacy_camera and materialize missing visual dependencies in
appearance order. Full preimages, checked artifact/codec hashes, guarded publication and
explicit recovery preserve user edits. Schema-1 World migration keeps its original guards.
Loading/cooking never migrates source. See the [source contract](../../../../specs/014-playobject-components/contracts/level-format.md)
and [scoped evidence](../../../../specs/014-playobject-components/evidence/authored-components.md).

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in `WorldLevelTool` (`Main.cpp`, `AuthoringOperations.cpp`, `WorldLevelCooker.cpp`).**

Owns `.jetmodel` + `.jetmodel.meta` (`jetasset/1`) parsing, `new-model`, explicit `new-level --schema 4`, `canonicalize`, identity-preserving `duplicate`/`move`, two-pass `--include-optin-models` cooking against `AssetCooker`'s technical catalog, and closed package manifests while preserving no-flag schema `2`, explicit schema `3`, old keys/bytes, transactional publication, and atomic failure preservation.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Guides & evidence: [mesh and model authoring](../../../../Docs/Guides/mesh-and-model-authoring.md) and [us5](../../../../specs/015-mesh-model-composition/evidence/us5.md).
