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

## Accepted mesh/model target (ADR-0028)

**Accepted target on 2026-11-12; implementation and verification pending.**

The successor adds JETMESH2 parsing, canonical section/slot encoding and a validated technical dependency-catalog input while preserving the JETSCENE1 encoder/keys. Model semantics remain in WorldLevelTool; no Framework dependency, runtime importer or new shader feature is authorized here. The current CLI does not yet implement the new path.

Authority: [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Detailed [Feature 015 contracts](../../../../specs/015-mesh-model-composition/contracts/README.md) and [implementation plan](../../../../specs/015-mesh-model-composition/plan.md) define the new target and remaining gates.
