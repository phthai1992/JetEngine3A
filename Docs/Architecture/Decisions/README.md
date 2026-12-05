# Architecture Decisions

Index of the **32 active Accepted ADRs** governing JetEngine under [RULES.md](../RULES.md) (Constitution 5.0.0). Accepted ADR files are immutable historical records; changing an accepted decision requires adding a new superseding ADR.

> **Archived superseded ADRs:** Five Forge-era ADRs fully superseded by Constitution 5.0.0 (`0002`, `0004`, `0005`, `0006`, `0010`) are permanently archived under git tag `archive/pre-streamline-filament-m6` (`git show archive/pre-streamline-filament-m6:Docs/Architecture/Decisions/<file>`).

## Core & Math

| ADR | Status | Subject |
| --- | --- | --- |
| [0001](0001-separate-engine-framework-and-projects.md) | Accepted | Separate Engine, Framework, and game Projects |
| [0018](0018-reject-invalid-runtime-time-and-view-values.md) | Accepted | Reject invalid time and view construction explicitly |
| [0023](0023-bound-diagnostic-retention-and-export.md) | Accepted | Bound diagnostics retention and export |
| [0030](0030-engine-owned-core-math-and-right-handed-convention.md) | Accepted | Adopt engine-owned pure C++ Core math and Right-Handed OpenGL NDC convention (supersedes archived 0006, 0010) |

## Platform & Input

| ADR | Status | Subject |
| --- | --- | --- |
| [0014](0014-normalize-input-events-for-pc-and-android.md) | Accepted; partially superseded by 0019 (acquisition/revision gate) | Normalize input events for PC and Android |
| [0019](0019-use-private-native-input-adapters.md) | Accepted; partially superseded by 0020 (physical keyboard), 0029 (Win32/Android input in Platform/Private/**) | Use private native input adapters with bounded queues and epochs |
| [0020](0020-acquire-native-physical-keyboard-input.md) | Accepted; partially superseded by 0029 (relocation into Platform/Private/Windows/**) | Acquire Windows physical keys through exclusive native RawInput registration |
| [0029](0029-platform-runtime-module-and-composition-launcher.md) | Accepted; partially superseded by 0036 (SubsystemRegistry composition root) | Activate L1 Platform runtime module (Win32/Android NDK) and narrow Launcher to Composition Root (supersedes archived 0004, 0005) |

## Rendering & Filament

| ADR | Status | Subject |
| --- | --- | --- |
| [0009](0009-render-scene-boundary.md) | Accepted; partially superseded by 0015 (bindings/retirement), 0016 (content), 0018 (checked view), 0031 (RenderBackend ISP submission), 0034 (RenderScene/RenderView lights, skylight, exposure), 0035 (DrawableStorage channel) | Add RenderCore and Renderer and cross the render boundary with an immutable scene snapshot |
| [0015](0015-gpu-resource-retirement-and-binding-contracts.md) | Accepted; partially superseded by 0031 (RenderBackend ISP, BufferDescriptor uploads, Filament Fence retirement), 0034 (multi-frame GPU upload scheduling), 0037 (decoupled ledger + typed GPU pools) | Separate GPU retirement from CPU handles and bound upload/retirement budgets |
| [0022](0022-publish-bounded-frame-packets-with-leases.md) | Accepted; partially superseded by 0028 (complete-selection entry; leases/fences unchanged) | Publish bounded frame packets with leases |
| [0031](0031-scene-resource-render-backend-and-filament.md) | Accepted; partially superseded by 0034 (EnvironmentHandle, RenderQualityProfile, RenderSceneSubmission) | Adopt ISP RenderBackend and Vulkan-only/NOOP FilamentBackend (supersedes archived 0002) |
| [0034](0034-pbr-lighting-and-environment-pipeline.md) | Accepted | PBR 48B mesh/material v2 wire upgrade, Lights/CSM, SkyLight/.jetenv IBL, and multi-frame GPU upload contract |
| [0039](0039-backend-neutral-shader-packages-and-draw-params.md) | Proposed | Multi-backend shader packages (.jetshd), modular RenderBackend headers, and zero-alloc per-draw material parameters |

## Assets & Cooking

| ADR | Status | Subject |
| --- | --- | --- |
| [0016](0016-versioned-cooked-assets-and-async-residency.md) | Accepted; partially superseded by 0025 (formats/scopes), 0028 (sectioned-mesh/model formats), 0032 (.mat/.filamat & Platform byte-source), 0033 (16384 catalog cap), 0034 (AssetKind::Environment & CookedMaterialV2), 0037 (open AssetTypeId FourCC & payload registry) | Version cooked content and separate asset identity from residency |
| [0032](0032-filament-material-pipeline-and-derived-build-cache.md) | Accepted; partially superseded by 0034 (PBR .mat master set & cmgen host staging) | Compile Filament .mat materials to .filamat packages and cache Filament foundation builds in DerivedData |
| [0033](0033-self-contained-assets-and-gltf-pipeline.md) | Accepted; partially superseded by 0034 (48B cooked JETCOOK3 vertices & .jetenv authored asset), 0037 (IAssetCookerRegistry) | Self-contained 3D source assets, glTF 2.0 host pipeline, and dynamic project catalog |
| [0037](0037-open-asset-type-registration-and-typed-gpu-pools.md) | Accepted | Open AssetTypeId (FourCC) registration, cooker registry, and decoupled typed GPU/Filament resource pools |

## Object, Runtime & World

| ADR | Status | Subject |
| --- | --- | --- |
| [0007](0007-engine-owned-world-lifetime.md) | Accepted; partially superseded by 0025 (deferred opening), 0036 (runtime coordinator split) | Move the World container into engine ownership |
| [0008](0008-handle-based-entity-core.md) | Accepted; partially superseded by 0009 (drawable), 0011 (object tier), 0027 (L6 component deferral only), 0035 (typed WorldStorage channels) | Adopt a handle-based entity core in Engine World, reserving Actor semantics for Framework |
| [0011](0011-object-runtime-and-owned-object-model.md) | Accepted; partially superseded by 0012 (authority), 0013 (domain identity) | Add L2 ObjectRuntime with explicit typed ownership and slot-based entities |
| [0012](0012-restrict-object-mutation-authority.md) | Accepted; partially superseded by 0024 (initialized admission/checked cleanup) | Restrict object mutation authority to the owning sequencer |
| [0013](0013-scope-object-identities-to-registry-domains.md) | Accepted | Scope object identities to nonreused registry domains |
| [0021](0021-schedule-private-work-with-owner-thread-apply.md) | Accepted | Schedule private preparation with owner-thread apply |
| [0036](0036-runtime-subsystem-registry-and-narrow-game-contracts.md) | Accepted | Pluggable fixed-capacity Runtime SubsystemRegistry and ISP-segregated IGameInstance contracts |

## Gameplay & Levels

| ADR | Status | Subject |
| --- | --- | --- |
| [0024](0024-playobject-and-playworld-gameplay-layer.md) | Accepted; partially superseded by 0025 (Level/cleanup/resources), 0027 (component extensions), 0035 (PlayWorldState domain coordinator), 0036 (narrow IGameInstance) | Add a thin PlayObject and PlayWorld gameplay layer |
| [0025](0025-authored-worlds-and-additive-levels.md) | Accepted; partially superseded by 0026 (Level roots/admission), 0027 (Level-v3), 0028 (model/Level-v4), 0033 (embedded assetId, zero .meta), 0034 (Level Schema 5 & Environment dependencies), 0036 (optional level/additive capability contracts) | Author Worlds and stream independently owned Levels |
| [0026](0026-level-centric-management.md) | Accepted; partially superseded by 0027 (Level-v3 viewpoints), 0028 (Level-v4 admission) | Open Levels into engine-managed Worlds through one checked manager |
| [0027](0027-extensible-playobject-components.md) | Accepted; partially superseded by 0028 (mesh/model extensions), 0035 (IComponentDomain registration) | Extensible PlayObject components, runtime composition and Level-v3 authoring |
| [0028](0028-mesh-sections-and-model-composition.md) | Accepted; partially superseded by 0033 (Content/... path authoring), 0034 (Level Schema 5 dependency closure) | Sectioned mesh selections, material slots and prepared single-owner model composition |
| [0035](0035-horizontal-component-domains-and-world-storages.md) | Accepted | Horizontal IComponentDomain registry (L6) and fixed-slot typed WorldStorage channels (L5) |
| [0040](0040-canonical-simplified-gameplay-api.md) | Proposed | Canonical simplified Unreal-inspired GameFramework API (unified levels, 1-line With borrow, fluent ComponentBuilder, PlayInputBindings) |

## Build & Governance

| ADR | Status | Subject |
| --- | --- | --- |
| [0003](0003-document-architecture-before-implementation.md) | Accepted | Document architecture before implementation |
| [0017](0017-declare-module-and-validation-catalogs.md) | Accepted; partially superseded by 0032 (Filament pin, DerivedData cache, matc stage) | Declare module ownership and validation coverage once |
| [0038](0038-embedded-code-graph-and-doc-governance.md) | Proposed | Embedded SQLite Code Property Graph (je-query v2), header @je-contract/@je-adr governance, and parallelized architecture gates |

## Adding a New ADR (1-Page Template)

Create `NNNN-short-slug.md` (next unused number) starting as `Proposed`, index it above, and obtain owner approval before merging cross-module changes:

```markdown
# ADR-NNNN: <Title>
- Status: Proposed
- Date: YYYY-MM-DD
- Owners: <Affected modules>
- Supersedes: none

## Context
<Problem, constraints, and boundary affected.>

## Decision
<Exact ownership, allowed edges, lifetime/threading rules, and invariants.>

## Consequences & Verification
<Trade-offs, migration/removal path, and automated verification gate.>
```
