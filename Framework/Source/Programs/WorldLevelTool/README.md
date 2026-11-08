# WorldLevelTool

Scope: implemented module contract. Owner: WorldLevelTool. Reviewed: 2026-11-07.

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

Planned in-place LevelUpgradeV3 uses distinct schema-2 plans/receipts/journals and isolated
candidates; schema-1 World migration guards keep their meaning. No implicit source
migration or runtime parser is added. [V3 source syntax](../../../../specs/014-playobject-components/contracts/level-format.md)
is accepted by source parse/cook. Optional --schema 3 starter generation and
LevelUpgradeV3 migration remain T080-T082; existing default authoring output and
schema-1 migration behavior are unchanged.
