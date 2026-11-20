# Architecture decisions

Scope: decision index. Owner: repository maintainer. Reviewed: 2026-11-20.

Records 0001–0032 are Accepted. ADR-0027 records the owner's explicit full-scope
approval on 2026-11-07. Its component/Level-v3 implementation, aligned layout
and selected Windows/MuMu observations are recorded in
[Feature 014 evidence](../../../specs/014-playobject-components/evidence/traceability.md).
Each linked decision contains its own approval/status and validation
scope. Acceptance authorizes a boundary; implementation and device acceptance are
separate evidence. Only accepted supersessions change current authority; partial
supersession leaves all unnamed clauses binding. The constitution governs
conflicts; never shorten or reinterpret accepted bodies to fit current source.

ADR-0028 records the repository owner's review-and-finalize acceptance on
2026-11-12 for all listed scopes. Its Feature 015 mesh/model implementation,
aligned Windows/Android layout census, dual-consumer proof, and scoped
Windows D3D12 / selected MuMu Vulkan acceptance are recorded in
[Feature 015 traceability](../../../specs/015-mesh-model-composition/evidence/traceability.md).

On 2026-11-20 the repository owner accepted
[Constitution 5.0.0](../../../.specify/memory/proposals/0002-filament-platform-core-math.md)
and ADR-0029 through ADR-0032 for all affected owner scopes as the authoritative
**target architecture** (Platform L1, pure C++ Core math & Right-Handed
convention, ISP RenderBackend & Vulkan-only FilamentBackend, and offline
`.mat`/`.filamat` + `DerivedData` build cache). M2–M6 source implementation and
Windows/Android Vulkan device acceptance remain separate gates; until M2–M6
retire them under Constitution 5.0.0's transitional sunset clause, current source
still builds against the predecessor Forge math gateway, `GraphicsRHI`/
`ForgeBackend`, and `FoundationHost` paths.

| ADR / acceptance record | Current status and exact supersession scope | Subject |
| --- | --- | --- |
| [0001](0001-separate-engine-framework-and-projects.md) | Accepted | Separate Engine, Framework, and game Projects |
| [0002](0002-isolate-the-forge-behind-a-backend.md) | Accepted; partially superseded by 0004 (host), 0006 (math), 0031 (target RenderBackend/FilamentBackend; transitional until M6.2) | Isolate The Forge behind a backend |
| [0003](0003-document-architecture-before-implementation.md) | Accepted | Document architecture before implementation |
| [0004](0004-use-foundation-application-host.md) | Accepted; partially superseded by 0006 (math), 0016 (read-only cooked bytes), 0019 (native entry/input), 0029 (target Platform Win32 host and Launcher Composition Root; transitional until M6.1) | Use The Forge application host at a private Launcher boundary |
| [0005](0005-foundation-android-host.md) | Accepted; partially superseded by 0006 (math), 0019 (native entry/input), 0029 (target Platform Android NDK host, NativeActivity and libJetEngine.so; transitional until M6.1) | Reuse the foundation Android host with late-bound presentation surfaces |
| [0006](0006-public-forge-math-gateway.md) | Accepted; superseded by 0030 (target pure C++ Core math; transitional until M2.1 completes) | Expose pinned Forge math through one Core gateway |
| [0007](0007-engine-owned-world-lifetime.md) | Accepted; partially superseded by 0025 (deferred opening) | Move the World container into engine ownership |
| [0008](0008-handle-based-entity-core.md) | Accepted; partially superseded by 0009 (drawable replaces proposed viewpoint record), 0011 (object tier; stage 3 gated), 0027 (L6 component deferral only) | Adopt a handle-based entity core in the Engine World, reserving Actor semantics for Framework |
| [0009](0009-render-scene-boundary.md) | Accepted; partially superseded by runtime layers (extraction owner L5), 0015 (bindings/retirement), 0016 (content), 0018 (checked view), 0031 (target RenderBackend ISP submission; snapshot/extraction preserved) | Add the RenderCore and Renderer modules and cross the render boundary with an immutable scene snapshot |
| [0010](0010-depth-buffer-reverse-z.md) | Accepted; partially superseded by 0030 (target Right-Handed OpenGL NDC [-1, 1] projection with Filament-managed depth; surface depth buffer preserved) | Give the render surface a device-owned depth buffer and adopt reverse-Z as the engine's one depth convention |
| [0011](0011-object-runtime-and-owned-object-model.md) | Accepted; partially superseded by 0012 (authority), 0013 (domain identity) | Add an L2 Object Runtime, make World an engine object with one identity, and keep entity storage slot-based |
| [0012](0012-restrict-object-mutation-authority.md) | Accepted; partially superseded by 0024 (initialized admission/checked cleanup) | Restrict object mutation authority to the owning sequencer |
| [0013](0013-scope-object-identities-to-registry-domains.md) | Accepted | Scope object identities to nonreused registry domains |
| [0014](0014-normalize-input-events-for-pc-and-android.md) | Accepted; partially superseded by 0019 (acquisition/revision gate) | Normalize input events for PC and Android |
| [0015](0015-gpu-resource-retirement-and-binding-contracts.md) | Accepted; partially superseded by 0031 (target scene/resource RenderBackend ISP, BufferDescriptor uploads and Filament Fence retirement; epochs/fences/budgets preserved) | Separate GPU retirement from CPU handles and declare shader bindings |
| [0016](0016-versioned-cooked-assets-and-async-residency.md) | Accepted; partially superseded by 0025 (formats/catalog/scopes), 0028 (new sectioned-mesh/model formats only), 0032 (target .mat/.filamat material packages and Platform byte-source migration; AssetId/IAssetByteSource/JETCOOK3 preserved) | Version cooked content and separate asset identity from residency |
| [0017](0017-declare-module-and-validation-catalogs.md) | Accepted; partially superseded by 0032 (extended for pinned Filament revisions, DerivedData build cache, matc stage and M2–M6 module catalog transitions) | Declare module ownership and validation coverage once |
| [0018](0018-reject-invalid-runtime-time-and-view-values.md) | Accepted | Reject invalid time and view construction explicitly |
| [0019](0019-use-private-native-input-adapters.md) | Accepted; partially superseded by 0020 (physical keyboard acquisition), 0029 (target migration of Win32/Android native input into Platform/Private/**; bounds/epochs preserved) | Use private native input adapters with an unchanged upstream host |
| [0020](0020-acquire-native-physical-keyboard-input.md) | Accepted; partially superseded by 0029 (target relocation of Win32 exclusive RawInput keyboard registration into Platform/Private/Windows/**) | Acquire Windows physical keys through an exclusive native registration |
| [0021](0021-schedule-private-work-with-owner-thread-apply.md) | Accepted | Schedule private preparation with owner-thread apply |
| [0022](0022-publish-bounded-frame-packets-with-leases.md) | Accepted; partially superseded by 0028 (complete-selection entry and technical value only; leases/fences unchanged) | Publish bounded frame packets with leases |
| [0023](0023-bound-diagnostic-retention-and-export.md) | Accepted | Bound diagnostics retention and export |
| [0024](0024-playobject-and-playworld-gameplay-layer.md) | Accepted; partially superseded by 0025 (Level/publication/cleanup/resources), 0027 (D1/D4/D5/D6/D8 component extensions only) | Add a thin PlayObject and PlayWorld gameplay layer |
| [0025](0025-authored-worlds-and-additive-levels.md) | Accepted; partially superseded by 0026 (D2 roots, D3 commands/admission, D6 slot interpretation), 0027 (component non-goal and D2/D4/D6 Level-v3 composition only), 0028 (D2/D4/D6 model/Level-v4 and retained preparation only) | Author Worlds and stream independently owned Levels |
| [0026](0026-level-centric-management.md) | Accepted; partially superseded by 0027 (D2 Level-v3 component viewpoints only), 0028 (D2 Level-v4 admission only) | Open Levels into engine-managed Worlds through one checked manager |
| [0027](0027-extensible-playobject-components.md) | Accepted 2026-11-07; partially superseded by 0028 (D8/D9/D10/D11 mesh/model extensions only); Feature 014 baseline and Feature 015 extensions implemented | Extensible PlayObject components, runtime composition and Level-v3 authoring |
| [0028](0028-mesh-sections-and-model-composition.md) | Accepted 2026-11-12; exact partial supersessions recorded; implemented and verified in Feature 015 Windows/MuMu scope | Sectioned mesh selections, material slots and prepared single-owner model composition |
| [0029](0029-platform-runtime-module-and-composition-launcher.md) | Accepted 2026-11-20; partially supersedes 0004, 0005, 0019, 0020; target contract pending M3/M6 implementation | Activate Platform runtime module (Win32/Android NDK) and narrow Launcher to Composition Root |
| [0030](0030-engine-owned-core-math-and-right-handed-convention.md) | Accepted 2026-11-20; supersedes 0006 (full), partially supersedes 0010; target contract pending M2 implementation | Adopt engine-owned pure C++ Core math and Right-Handed coordinate convention |
| [0031](0031-scene-resource-render-backend-and-filament.md) | Accepted 2026-11-20; partially supersedes 0002, 0009, 0015; target contract pending M5/M6 implementation | Replace GraphicsRHI/ForgeBackend with ISP RenderBackend and Vulkan-only FilamentBackend |
| [0032](0032-filament-material-pipeline-and-derived-build-cache.md) | Accepted 2026-11-20; partially supersedes 0016, 0017; target contract pending M4/M6 implementation | Compile Filament .mat materials to .filamat packages and cache Filament foundation builds in DerivedData |

**Transitional boundary (pre-M2/M6 implementation) vs accepted Constitution 5.0.0 target:**
Until M2.1 completes, `Engine/Source/Runtime/Core/Public/Math.h` temporarily remains
a transitional gateway including only `Common_3/Utilities/Math/MathTypes.h` and
exposing `JetEngine::Math` aliases `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`,
`Mat4`, `MatrixTransform` and `Transform`. Graphics, renderer, resource, command,
swapchain, window, Android-native, application-host, Filament, Vulkan, and Win32
types remain forbidden from general public contracts. Under accepted Constitution
5.0.0, M2.1 transitions `Core/Public/Math.h` to pure C++ STL-only math, M3 locks
OS/NDK headers strictly inside `Engine/Source/Runtime/Platform/Private/**`, and
M5–M6 lock Filament/Vulkan headers inside `Engine/Source/Runtime/FilamentBackend/Private/**`
while retiring The Forge completely.

## Adding a decision

Use the next unused four-digit number and the project ADR template. Begin Proposed,
record affected-owner approval before implementation, and retain numbers forever.
Semantic changes require a superseding ADR; spelling/link edits preserve meaning.
World:Object stage 3 remains a future consumer/decision gate, not a delivered identity change.
