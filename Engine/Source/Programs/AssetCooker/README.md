# AssetCooker

Scope: implemented module contract. Owner: AssetCooker. Reviewed: 2026-11-12.

AssetCooker is an implemented standalone Windows host tool for technical asset cooking.
It depends on Asset/Core, never Framework semantic tooling. Deterministic selected asset
sets and shader recipes retain existing technical IDs/keys; outputs are transactional
and ignored.

Malformed inputs reject before replacing successful output.

Detailed behavior: [maintained contract](../../../../Docs/Architecture/Contracts/cooked-content.md).

## Module ownership

AssetCooker owns offline deterministic cooking and dependency-key generation; runtime never imports source content.

## Module contract

The owning [contract source](Private/Main.cpp) defines the callable surface and lifetime.

## Module errors

Invalid source/schema/platform selections fail the CLI and do not publish a successful partial package. Host-tool errors are separate from Runtime residency.

## Module compatibility

Cooked scalar wire encoding, content hashes and platform shader variants remain v1. No
Forge dependency or runtime importer/compiler is added. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).

Optional `--asset-set <key>` namespaces payload paths as `<Project>/<key>/...` and
manifest/index names as `<Project>.<key>.*`. Keys match `[a-z][a-z0-9_]{0,63}`. The
namespace does not participate in AssetId, ContentKey, digest or payload bytes.

Omitting it preserves the original three-file paths/encoding. Framework/build tooling
merges schema-2 technical sets and World/Level definitions; this tool never links
SceneFramework.

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in AssetCooker (`Main.cpp`) alongside preserved `JETSCENE1` support.**

`AssetCooker` adds `JETMESH2` parsing, canonical section/slot encoding (`JETCOOK3`), and validated technical dependency-catalog emission (`--emit-technical-catalog`) while keeping `JETSCENE1` bytes and `ContentKey`s unchanged. Model semantics remain in `WorldLevelTool`; no `Framework` dependency, runtime importer, or new shader feature is added.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [us5](../../../../specs/015-mesh-model-composition/evidence/us5.md) and [traceability](../../../../specs/015-mesh-model-composition/evidence/traceability.md).
