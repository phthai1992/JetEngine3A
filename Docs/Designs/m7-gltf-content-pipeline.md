# Design Note: M7 — Content Pipeline 3D (glTF 2.0 + Self-Contained Assets)

- **Status**: Implemented
- **Date**: 2026-11-30
- **Owning Module(s) & Layer**: `Asset` (L3), `HostAssetFormat` (Engine Host), `AssetCooker` (Engine Host), `WorldLevelTool` (Framework Host), `SceneFramework` (L6 Host preflight only), `Sandbox` (Project)
- **Related ADRs / Contracts**: [ADR-0033](../Architecture/Decisions/0033-self-contained-assets-and-gltf-pipeline.md), [ADR-0028](../Architecture/Decisions/0028-mesh-sections-and-model-composition.md), [ADR-0025](../Architecture/Decisions/0025-authored-worlds-and-additive-levels.md), [ADR-0016](../Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md), [resource-budgets.md](../Validation/resource-budgets.md)

---

## 1. Goal & Non-Goals

**Goals**
- Import glTF 2.0 (`.glb`/`.gltf`) and standalone images (`.png`/`.jpg`) into self-contained authored assets (`.jetmesh`, `.jettex`, `.jetmat`, `.jetmodel`) under `Content/` with **zero `.meta` files** and idempotent `reimport`.
- Author `.jetlevel`/`.jetmodel`/`.jetworld` using **100% `Content/...` paths** with auto-discovery, auto-inferred `dependencies`/`preparedModels`, and `WorldLevelTool move` updating both TOML files and binary `.jetmesh` default material slot paths.
- Lift the fixed 64-file project catalog cap to `Asset::kMaxProjectCatalogAssets = 16384` across runtime `Asset`, host tools, and build scripts.
- Migrate `Projects/Sandbox/Content/` cleanly off `.meta` (16 files) and `.jetsrc` (13 files) preserving exact UUIDs, and verify single-mesh + multi-node glTF assets end-to-end on Win64.

**Non-Goals**
- PBR shaders, lights, shadows, or `.jetenv` (M8); upgrading cooked `JETCOOK3` meshes to 48B or modifying `RenderBackend`/`World`/`FilamentBackend` (M8).
- GPU-compressed textures (KTX2/BC7/ASTC, M12); Draco/BasisU/Meshopt decompression; skeletal skins, animations, morph targets, glTF cameras, or `KHR_lights_punctual`.
- GUI Editor (M10); lifting the per-document `deps.count <= 64` wire cap on `WorldDocument`/`LevelDocument`/`ModelDocument`.

---

## 2. Layer & Ownership

| Module / Tool | Platforms | Ownership & Boundary |
| :--- | :--- | :--- |
| `Asset` (L3 Runtime) | Win64 + Android | Dynamic `ProjectContent` catalog (`kMaxProjectCatalogAssets = 16384`) + `O(N log N)` dependency verification. Zero authoring formats or host libs. |
| `HostAssetFormat` (Engine Host `StaticLibrary`) | Windows only | `Engine/Source/Programs/HostAssetFormat/`, `PublicDependencies=@('Asset', 'Core')`. **Pure C++17 (zero `HostCapabilities`)**: binary `.jetmesh`/`.jettex` codec, `RewriteMeshMaterialSlotPath`, `JetMaterialDesc` struct/validator, deterministic pure-C++ `.jetmat` TOML serializer. |
| `AssetCooker` (Engine Host `Application`) | Windows only | `import`, `reimport`, `cook-content`. Holds `HostCapabilities=@('TomlPlusPlus', 'Cgltf', 'StbImage', 'MikkTSpace')` and explicit `References=@('HostAssetFormat', 'Asset', 'JetEngineCore')`. Emits `.jetmodel` as plain TOML conforming to `SceneFramework/Public/ModelDocument.h` (zero `SceneFramework` include; cross-checked by `WorldLevelTool validate`). |
| `WorldLevelTool` (Framework Host `Application`) | Windows only | `validate`, `move`, `new-level`, `new-model`, `duplicate`, `canonicalize`, `cook`. Links `HostAssetFormat` + `SceneFramework` with `HostCapabilities=@('TomlPlusPlus')`. |
| `SceneFramework` (L6) | Win64 + Android | Runtime wire decode unchanged; host-only `Public/Host/ContentCheck.h` lifts its 64-file array to `kMaxProjectCatalogAssets`. |

`TomlPlusPlus` remains pinned at `Framework/ThirdParty/tomlplusplus/v3.4.0`; `cgltf`, `stb_image`, and `mikktspace` are vendored under `Engine/ThirdParty/` with SHA256 pins in `Scripts/Build/JetEngineModules.psd1`.

---

## 3. Public API, File Formats & CLI Changes

### 3.1 Self-Contained Binary & TOML Source Formats (Little-Endian)
- **`.jetmesh` (`JETMESH1` v1)**:
  - Header: `magic[8]="JETMESH1"`, `version=1`, `assetId[16]`, `flags`, `sourceMeshIndex` (`u32`, `0xFFFFFFFF` if single-mesh baked), `boundsMin[3]`, `boundsMax[3]`, `vertexCount`, `indexCount`, `indexStride` (`2|4`), `slotCount` (`1..32`), `sectionCount` (`1..32`), `importSource` (`u32 len` + UTF-8 normalized `/`, ≤1024B).
  - Slot table (sorted strictly ascending by `slotKey`, ASCII `0x21..0x7E`): `slotKey[64]` + `defaultMaterialPath` (`u32 len` + UTF-8 `Content/.../*.jetmat`, ≤260B).
  - Section table (contiguous, non-overlapping covering `[0, indexCount)`): `firstIndex`, `indexCount`, `slotIndex`, `reserved=0`.
  - Vertex buffer: 48B interleaved `pos3 + normal3 + tangent4 + uv2` (`float32` finite). Index buffer: `u16` or `u32`.
- **`.jettex` (`JETTEX01` v1)**:
  - Header: `magic[8]="JETTEX01"`, `version=1`, `assetId[16]`, `width`, `height` (`1..16384`), `colorSpace` (`0=Linear|1=sRGB`), `generateMipmaps` (`0|1`), `filterMode`, `wrapS`, `wrapT`, `sourceEncoding` (`1=PNG|2=JPEG|3=RGBA8`), `payloadBytes`, `importSource` (≤1024B).
  - Payload: original compressed PNG/JPEG bytes (or raw RGBA8 bytes). M7 Cook decodes, generates sRGB-aware box-filter mipmaps (`1..32`) into `JETCOOK1` texture; `filterMode`/`wrapS`/`wrapT` are validated/preserved in `.jettex` and deferred to M8+ at runtime.
- **`.jetmat` (TOML v1)**:
  - `format='jetmat'`, `version=1`, `assetId`, `importSource`, `masterMaterial='StandardPbr'|'Unlit'`, `alphaMode='OPAQUE'|'MASK'|'BLEND'`, `alphaCutoff`, `doubleSided`, `[parameters]` (`baseColorFactor`, `metallicFactor`, `roughnessFactor`, `normalScale`, `occlusionStrength`, `emissiveFactor`), `[textures]` (`baseColorMap`, `metallicRoughnessMap`, `normalMap`, `occlusionMap`, `emissiveMap` as `Content/.../*.jettex`).
  - M7 Cook validates all paths/ranges, projects to `UnlitTextured` (if `baseColorMap` present) or `UnlitColor` (otherwise), and packs only `baseColorMap` into M7 cooked closure.
- **`.jetlevel` / `.jetmodel` / `.jetworld` (TOML)**: add top-level `assetId = '<uuid>'`, delete `.meta` sidecars, author all asset refs (`mesh`, `material`, `materials.<slot>`, `preparedModels`, `runtimeMaterials`, `dependencies`) as `Content/...` paths.

### 3.2 Import, Re-Import & Edge-Case Rules
- **Single-mesh vs multi-node**: A single mesh referenced once (even under a linear parent chain) bakes its parent transform into vertices (flipping index winding on negative determinant) and emits `<Stem>.jetmesh` + `M_*.jetmat` + `T_*.jettex` (no `.jetmodel`; placed via `jet.mesh`). `>= 2` mesh nodes or instanced meshes emit `<Stem>.jetmodel` + `<Stem>_<MeshName>.jetmesh` + `M_*.jetmat` + `T_*.jettex`.
- **Naming & collision**: Flat in `--dest` (subfolders only with `--create-subfolders`), sanitized ASCII names with deterministic index fallback (`<Stem>_Mesh<i>`, `M_<Stem>_<i>`, `T_<Stem>_<i>`), error on filename collision unless `--overwrite`.
- **Geometry & materials**: RH Y-up and `v=0` top match glTF 2.0 directly. Synthesize missing `NORMAL`, `UV0=(0,0)`, MikkTSpace `TANGENT` (orthogonal fallback if no UV), sequential indices if non-indexed, `TRIANGLE_STRIP`/`TRIANGLE_FAN` → `TRIANGLES`. Primitive without material creates `M_<Stem>_Default.jetmat` (required by `JETCOOK3`). `KHR_materials_unlit` → `masterMaterial='Unlit'`.
- **Warn & ignore**: `POINTS`/`LINES` (error if mesh empty), `skins`, `animations`, `morph targets`, glTF `cameras`, `KHR_lights_punctual`, `TEXCOORD_1+`, `COLOR_0`.
- **Hard-reject**: `KHR_draco_mesh_compression`, `KHR_texture_basisu`, `EXT_meshopt_compression`, external URI escaping source dir (`..`/remote URLs), `>32` slots/sections per `.jetmesh`, `>63` nodes or `>64` unique direct deps per `.jetmodel`, textures `>16384px`.
- **`reimport`**: Preserves `assetId`, `.jetmat` edits and existing `.jetmesh` slot bindings (creates new `.jetmat` only for new slots), `.jettex` `colorSpace`/mipmap/sampler settings, and `.jetmodel` unless `--update-model`. Uses `sourceMeshIndex` to re-import individual multi-node `.jetmesh` files.
- **Raw files in `Content/`** (`.glb`/`.gltf`/`.png`/`.jpg`): `WorldLevelTool validate` warns with `AssetCooker import` hint; `cook` ignores them.

### 3.3 Public API & CLI Hand-Off
- **`Asset/Public/ProjectContent.h`**: Add `inline constexpr std::size_t kMaxProjectCatalogAssets = 16384;`; update `ValidCatalog()` and `SetProjectCatalog()`; change `LoadedProjectContent::payloads` from `std::array<LoadedCookedPayload, 64>` to `std::vector<LoadedCookedPayload>` (keeping `count` in sync).
- **CLI & Cook Hand-Off**:
  - `AssetCooker import --source <file> --dest <Content/...> [--project-root <dir>] [--create-subfolders] [--overwrite]`
  - `AssetCooker reimport --asset <Content/...> [--project-root <dir>] [--source <override>] [--update-model]`
  - `AssetCooker cook-content --project-root <dir> --platform <Windows|Android> --material-root <dir> [--shader-root <dir>] --out <technicalDir>` — auto-discovers `Content/`, cooks `.jettex` → `.jetmat` → `.jetmesh`, emits `<technicalDir>/manifest.json` + `.jec` + `Materials/*.filamat`.
  - `WorldLevelTool cook --project-root <dir> --platform <Windows|Android> --asset-manifest <technicalDir>/manifest.json --out <outDir> [--include-optin-models]` — cooks `.jetworld`/`.jetlevel`/`.jetmodel` and copies only the transitive closure from Level roots.

---

## 4. Memory, Threading & GPU Budget Impact

- CPU/GPU streaming pools (`Docs/Validation/resource-budgets.md`: 256/96 MiB CPU, 256/128 MiB GPU) and worker-thread / owner-thread apply contracts are **unchanged**.
- `LoadedProjectContent::payloads` allocates only `files.size()` slots (bounded by `16,384`); `ProjectContentLoader::LoadProject` upgrades dependency lookup from `O(N²)` to `O(N log N)`.

---

## 5. Vertical Slices (4 Independent Phases)

### Slice 1 (Phase 1) — Dynamic Project Catalog (`Asset`) & Pure-C++ Binary/TOML Codec (`HostAssetFormat`)
- **Files**:
  - `Engine/Source/Runtime/Asset/Public/ProjectContent.h`, `Engine/Source/Runtime/Asset/Private/ProjectContent.cpp`
  - `Engine/Source/Runtime/Asset/Tests/WorldLevelEnvelopeTests.cpp`, `Engine/Source/Runtime/Asset/Tests/ProjectContentLoaderTests.cpp`
  - `Engine/Source/Programs/HostAssetFormat/{Public,Private,Tests}/*` (new: `.jetmesh`/`.jettex` codec, `RewriteMeshMaterialSlotPath`, `JetMaterialDesc` validator & pure-C++ TOML writer, `HostAssetFormatTests`)
  - `Scripts/Build/JetEngineModules.psd1` (add `HostAssetFormat` module + `StaticLibrary` + `HostAssetFormatTests` in Windows `ExpectedTargets` & `ExpectedNativeSuites` only)
- **Tests**:
  - `AssetFormatTests`: catalog accepts `>64` and `16384` files, rejects `16385`, preserves 3-file compatibility, verifies `O(N log N)` dep resolution.
  - `HostAssetFormatTests`: `.jetmesh` 48B + `sourceMeshIndex` + sorted slots + contiguous sections roundtrip, `.jettex` roundtrip, `.jetmat` validation + deterministic TOML emit, corrupt magic/bounds/slots/paths rejection, `RewriteMeshMaterialSlotPath`.
- **Verify**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module Asset
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module HostAssetFormat
  powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-architecture.ps1
  ```

### Slice 2 (Phase 2) — Build Graph `HostCapabilities`, Vendored Libs & glTF/Image Importer (`AssetCooker`)
- **Files**:
  - `Engine/ThirdParty/{cgltf,stb,mikktspace}/*` (new, with `LICENSE` files)
  - `Scripts/Build/JetEngineModules.psd1` (add `Cgltf`, `StbImage`, `MikkTSpace` SHA256 pins; grant `HostCapabilities` to `AssetCooker` & new `AssetCookerTests` in Windows `ExpectedTargets`/`ExpectedNativeSuites`)
  - `Scripts/Build/ResolveJetEngineBuildGraph.ps1` (generalize `HostCapabilities` pins including optional `Sources`/`SourceSha256`, allow `Engine/Source/Programs/*` Windows `HostTool` targets)
  - `Scripts/Build/BuildAssetCooker.ps1`
  - `Engine/Source/Programs/AssetCooker/Private/{GltfImporter,ImageImporter,Reimporter,MaterialTomlParser,Main}.{h,cpp}`
  - `Engine/Source/Programs/AssetCooker/Tests/*` (new `AssetCookerTests`)
- **Tests**:
  - `AssetCookerTests`: single-mesh `.glb` with linear parent chain & negative scale → baked `.jetmesh` + no `.jetmodel`; multi-node `.glb` → `.jetmodel` + `.jetmesh` (`sourceMeshIndex`) + `M_*.jetmat` + `T_*.jettex` (sRGB/Linear); standalone `.png`/`.jpg`; missing normal/UV/tangent MikkTSpace synthesis; non-indexed & `STRIP`/`FAN`; untitled/material-less primitive defaults; `KHR_materials_unlit`; duplicate collision guard + `--overwrite`; `reimport` preserving `assetId`, `.jetmat` edits, `.jetmesh` slot bindings, `.jettex` settings, and `.jetmodel` unless `--update-model`; warn-and-ignore skins/animations/morphs/cameras/lights/points/TEXCOORD_1/COLOR_0; hard-reject Draco/BasisU/Meshopt, `..` URIs, `>32` slots, `>63` nodes, `>64` direct deps, `>16384px`.
- **Verify**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module AssetCooker
  powershell -NoProfile -ExecutionPolicy Bypass -File Tests/Architecture/verify-architecture.ps1
  ```

### Slice 3 (Phase 3) — Self-Contained Cooking (`AssetCooker cook-content`) + No-`.meta` & Path Authoring (`WorldLevelTool`)
- **Files**:
  - `Engine/Source/Programs/AssetCooker/Private/{ContentCooker,MipmapGen,Main}.{h,cpp}`
  - `Engine/Source/Programs/AssetCooker/Tests/*` (expand `AssetCookerTests` with `cook-content` coverage)
  - `Framework/Source/Programs/WorldLevelTool/Private/{SourceDocumentParser,AuthoringOperations,WorldLevelCooker,StartupConfigParser,Main}.{h,cpp}`
  - `Framework/Source/Programs/WorldLevelTool/Tests/*`
  - `Framework/Source/SceneFramework/Public/Host/ContentCheck.h` (lift 64-file catalog array to `kMaxProjectCatalogAssets`)
  - `Scripts/Build/JetEngineModules.psd1` (link `HostAssetFormat` to `WorldLevelTool` & `WorldLevelToolTests`)
- **Tests**:
  - `AssetCookerTests`: `cook-content` auto-discovery (`.jettex` → `.jetmat` → `.jetmesh`), 48B→32B `JETCOOK3` projection, PNG/JPEG decode + sRGB-aware mipmap chain, `.jetmat` PBR validation + Unlit projection packing only `baseColorMap`, ignoring raw `.glb`/`.png`.
  - `WorldLevelToolTests`: embedded `assetId`, stray `.meta` rejection, 100% `Content/...` path resolution & auto-inferred `dependencies`/`preparedModels`, `move` rewriting TOML + binary `.jetmesh` slot paths, raw-file warning with `AssetCooker import` hint, cross-check `AssetCooker`-emitted `.jetmodel` passes `validate`, closure cook `>64` assets.
- **Verify**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module AssetCooker
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module WorldLevelTool
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module SceneFramework
  ```

### Slice 4 (Phase 4) — Sandbox Migration, Build Script Unification & End-to-End Win64 glTF Smoke
- **Files**:
  - `Projects/Sandbox/Content/**` (delete 16 `.meta`, embed `assetId` in `.jetlevel`/`.jetmodel`/`.jetworld`, convert 13 `.jetsrc` bundles into individual `.jetmesh`/`.jettex`/`.jetmat` preserving exact UUIDs, 100% `Content/...` path refs, add 2 glTF test fixtures: single-mesh + multi-node)
  - `Projects/Sandbox/Project.psd1` (remove manual cook source lists)
  - `Scripts/Build/{CookLevelStreamingContent,CookProjectContent,VerifyCookedClosure,GenerateLevelStreamingComposition}.ps1` (chain `AssetCooker cook-content` → `WorldLevelTool cook`, lift `64` catalog caps to `16384`)
  - `Tests/Architecture/verify-object-access-contracts.ps1`, `Tests/Integration/prepare-level-startup.ps1`
  - `Docs/Architecture/CAPABILITY-MAP.md`, `Docs/Guides/authoring.md`
- **Tests**: Full Windows native suite, architecture gates, glTF single-mesh & multi-node `import` → `reimport` → `cook` → Win64 `JetEngineSandbox` render smoke.
- **Verify**:
  ```powershell
  powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier PR
  ```
