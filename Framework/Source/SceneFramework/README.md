# SceneFramework

- Status: accepted ADR-0025 boundary (2026-11-03); shared implementation pending two-project proof
- Owns: scene composition and scene serialization policy — what a level contains and how it persists
- Does not own: the transform hierarchy or render-scene extraction. Both belong to the World Runtime layer (`Engine/Source/Runtime/World`), per [09-runtime-layers.md](../../../Docs/Architecture/09-runtime-layers.md) and [ADR-0009](../../../Docs/Architecture/Decisions/0009-render-scene-boundary.md)
- Allowed dependencies: public `GameFramework`, `Asset` and `Core` contracts; public lower-layer render values only when needed, never native GPU ownership
- Forbidden dependencies: native GPU objects and project-specific scene logic

## Accepted authored-World contract

[ADR-0025](../../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md)
assigns World/Level schemas, explicit type/version codecs, cooked-body semantics
and immutable prepared configuration/plans here. GameFramework owns PlayLevel,
managed membership/dispatch and the public Host content factory/provider seam.
SceneFramework implements that seam through public headers, never its private
adapter. World owns technical groups; EngineRuntime owns sequencing and Asset
scopes; L3 services own bytes and resource/fence obligations.

The application source uniquely owns the 4 MiB plan/config/boot reservation from
existing CPU limits and the content factory. Each session adapter owns a fresh
provider. Codec decode/scratch reservations and noexcept destruction are charged
through PlanDecodeContext; preparation constructs no gameplay objects. Constructor
config borrows cannot escape into objects. Checked views borrow the existing
application arena, with no RC/global provider/TLS authority.

Framework/Source/Programs/WorldLevelTool owns private host TOML/INI parsing,
source operations and definition cooking. This runtime module consumes cooked
definitions only and receives no toml++ include root. Projects own config/content
and codec registrations; AssetCooker remains an independent Engine technical tool.
Legacy/PlayObjects keep eager startup. The new deferred initial transaction and
selective close must follow the [runtime contract](../../../specs/012-world-level-streaming/contracts/runtime-integration.md),
including retained unsafe cleanup and real lower-service retirement.

No shared source or new public API is claimed by this synchronization. Both real
project-owned saved-population prototypes (T007/T008) must pass T009 before shared
SceneFramework/WorldLevelTool extraction. Phase 1 harness smoke proves setup only.
