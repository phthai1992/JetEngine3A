# ADR-0033: Self-Contained 3D Source Assets, glTF 2.0 Host Pipeline, and Dynamic Project Catalog
- Status: Accepted
- Date: 2026-11-30
- Owners: `Asset`, `HostAssetFormat`, `AssetCooker`, `SceneFramework`, `WorldLevelTool`, `Sandbox`
- Supersedes: partially ADR-0016 (64-file project catalog ceiling only), ADR-0025 (sidecar `.meta` identity files only), ADR-0028 (UUID-only mesh/material source references only)

## Context
Authoring 3D content currently relies on hand-written `.jetsrc` text bundles, sidecar `.meta` files, raw UUID references inside `.jetlevel`/`.jetmodel`, manual cook lists in `Project.psd1`, and a fixed 64-file project catalog ceiling. Importing real glTF 2.0 assets with textures and PBR materials requires self-contained source assets, path-based authoring, a shared host-only binary codec, host-only third-party importer libraries, and a scalable catalog cap—without leaking authoring formats or third-party dependencies into runtime or Android targets.

## Decision
1. **Self-Contained Authored Assets (Zero `.meta`)**: Every authored asset under `Content/` embeds its own stable 16-byte/UUID `assetId` and `importSource`:
   - Binary `.jetmesh` (`JETMESH1` v1, little-endian): 48-byte interleaved vertices (`pos3 + normal3 + tangent4 + uv2`), AABB, `sourceMeshIndex`, sorted `1..32` material slots (`slotKey[64]` + `Content/.../*.jetmat` path), contiguous `1..32` sections, and `u16`/`u32` indices.
   - Binary `.jettex` (`JETTEX01` v1, little-endian): metadata (`width`, `height`, `colorSpace` `0=Linear|1=sRGB`, `generateMipmaps`, `filterMode`, `wrapS`, `wrapT`, `sourceEncoding` `1=PNG|2=JPEG|3=RGBA8`) + original compressed/raw image bytes.
   - TOML `.jetmat` (v1 PBR schema), `.jetmodel`, `.jetlevel`, and `.jetworld`: embed top-level `assetId`. Stray `.meta` files fail `WorldLevelTool validate`.
2. **Path-Based Authoring & Auto-Discovery**: Authored documents reference assets by portable `Content/...` paths. `AssetCooker cook-content` auto-discovers `.jettex`/`.jetmat`/`.jetmesh` under `Content/` and emits a technical `manifest.json`; `WorldLevelTool cook` resolves paths to `AssetId`, auto-infers `dependencies`/`preparedModels`, rewrites TOML and binary `.jetmesh` slot paths on `move`, and packs the transitive closure from Level roots.
3. **Runtime Boundary Preserved in M7**: Cooked `JETCOOK3` meshes remain 32-byte (`pos3 + normal3 + uv2`), cooked `JETCOOK3` textures carry mipmaps + `colorSpace` (retaining default Filament sampler until M8+), and cooked materials remain `UnlitColor`/`UnlitTextured`. `RenderBackend`, `World`, and `FilamentBackend` contracts are unchanged; M8 upgrades cooked mesh/material for PBR without re-importing `.jetmesh`/`.jetmat`/`.jettex`.
4. **Dynamic Project Catalog Ceiling (`16,384`)**: `Asset::ProjectContentDesc`, `LoadedProjectContent`, `AssetSessionService`, `WorldLevelCooker`, `SceneFramework/Public/Host/ContentCheck.h`, and build closure/composition scripts replace the fixed 64-file project catalog cap with dynamic storage bounded by `Asset::kMaxProjectCatalogAssets = 16384`. Runtime CPU/GPU streaming pools (`Docs/Validation/resource-budgets.md`) and per-document `deps.count <= 64` limits (`WorldDocument`/`LevelDocument`/`ModelDocument`) remain unchanged in M7.
5. **Host-Only Module & Vendored `HostCapabilities`**:
   - Add Windows-only `HostAssetFormat` (`Engine/Source/Programs/HostAssetFormat/`, `StaticLibrary`, `PublicDependencies=@('Asset', 'Core')`, pure C++17 with **zero** `HostCapabilities`) shared by `AssetCooker` and `WorldLevelTool` for binary `.jetmesh`/`.jettex` I/O and `.jetmat` validation/serialization. TOML parsing stays inside `HostTool` `Application` targets.
   - Vendor `cgltf`, `stb_image`, and `mikktspace` under `Engine/ThirdParty/` pinned by SHA256 in `HostCapabilities` (`Scripts/Build/JetEngineModules.psd1`), and extend `Scripts/Build/ResolveJetEngineBuildGraph.ps1` to permit `Engine/Source/Programs/*` Windows `HostTool` applications (keeping `TomlPlusPlus` at `Framework/ThirdParty/tomlplusplus/v3.4.0`). `AssetCooker` emits `.jetmodel` as plain TOML matching `SceneFramework/Public/ModelDocument.h` with zero `SceneFramework` compile edge.

## Consequences & Verification
- **Trade-offs**: Clean-sweep migration removes all 16 `.meta` files and converts all 13 `.jetsrc` files in `Projects/Sandbox/Content/` preserving exact UUIDs; `.jetmodel`/`.jetlevel` direct dependencies stay capped at 64 until a future runtime document revision.
- **Verification**: Enforced by `Tests/Architecture/verify-architecture.ps1` (module DAG, `HostCapabilities` SHA256 pin & Windows-only containment, zero runtime/Android leakage) and `Scripts/Verify.ps1 -Tier PR`.
