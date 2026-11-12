# Architecture decisions

Scope: decision index. Owner: repository maintainer. Reviewed: 2026-11-12.

Records 0001–0028 are Accepted. ADR-0027 records the owner's explicit full-scope
approval on 2026-11-07. Its component/Level-v3 implementation, aligned layout
and selected Windows/MuMu observations are recorded in
[Feature 014 evidence](../../../specs/014-playobject-components/evidence/traceability.md).
Each linked decision contains its own approval/status and validation
scope. Acceptance authorizes a boundary; implementation and device acceptance are
separate evidence. Only accepted supersessions change current authority; partial
supersession leaves all unnamed clauses binding. The constitution governs
conflicts; never shorten or reinterpret accepted bodies to fit current source.

ADR-0028 records the repository owner's review-and-finalize acceptance on
2026-11-12 for all listed scopes. It applies only the partial supersessions named
in that decision. Feature 015 mesh/model targets are accepted but not implemented;
layout fit, native and Windows/MuMu acceptance remain separate future evidence.

| ADR / acceptance record | Current status and exact supersession scope | Subject |
| --- | --- | --- |
| [0001](0001-separate-engine-framework-and-projects.md) | Accepted | Separate Engine, Framework, and game Projects |
| [0002](0002-isolate-the-forge-behind-a-backend.md) | Accepted; partially superseded by 0004 (host), 0006 (math) | Isolate The Forge behind a backend |
| [0003](0003-document-architecture-before-implementation.md) | Accepted | Document architecture before implementation |
| [0004](0004-use-foundation-application-host.md) | Accepted; partially superseded by 0006 (math), 0016 (read-only cooked bytes), 0019 (native entry/input) | Use The Forge application host at a private Launcher boundary |
| [0005](0005-foundation-android-host.md) | Accepted; partially superseded by 0006 (math), 0019 (native entry/input) | Reuse the foundation Android host with late-bound presentation surfaces |
| [0006](0006-public-forge-math-gateway.md) | Accepted | Expose pinned Forge math through one Core gateway |
| [0007](0007-engine-owned-world-lifetime.md) | Accepted; partially superseded by 0025 (deferred opening) | Move the World container into engine ownership |
| [0008](0008-handle-based-entity-core.md) | Accepted; partially superseded by 0009 (drawable replaces proposed viewpoint record), 0011 (object tier; stage 3 gated), 0027 (L6 component deferral only) | Adopt a handle-based entity core in the Engine World, reserving Actor semantics for Framework |
| [0009](0009-render-scene-boundary.md) | Accepted; partially superseded by runtime layers (extraction owner L5), 0015 (bindings/retirement), 0016 (content), 0018 (checked view) | Add the RenderCore and Renderer modules and cross the render boundary with an immutable scene snapshot |
| [0010](0010-depth-buffer-reverse-z.md) | Accepted | Give the render surface a device-owned depth buffer and adopt reverse-Z as the engine's one depth convention |
| [0011](0011-object-runtime-and-owned-object-model.md) | Accepted; partially superseded by 0012 (authority), 0013 (domain identity) | Add an L2 Object Runtime, make World an engine object with one identity, and keep entity storage slot-based |
| [0012](0012-restrict-object-mutation-authority.md) | Accepted; partially superseded by 0024 (initialized admission/checked cleanup) | Restrict object mutation authority to the owning sequencer |
| [0013](0013-scope-object-identities-to-registry-domains.md) | Accepted | Scope object identities to nonreused registry domains |
| [0014](0014-normalize-input-events-for-pc-and-android.md) | Accepted; partially superseded by 0019 (acquisition/revision gate) | Normalize input events for PC and Android |
| [0015](0015-gpu-resource-retirement-and-binding-contracts.md) | Accepted | Separate GPU retirement from CPU handles and declare shader bindings |
| [0016](0016-versioned-cooked-assets-and-async-residency.md) | Accepted; partially superseded by 0025 (formats/catalog/scopes), 0028 (new sectioned-mesh/model formats only) | Version cooked content and separate asset identity from residency |
| [0017](0017-declare-module-and-validation-catalogs.md) | Accepted | Declare module ownership and validation coverage once |
| [0018](0018-reject-invalid-runtime-time-and-view-values.md) | Accepted | Reject invalid time and view construction explicitly |
| [0019](0019-use-private-native-input-adapters.md) | Accepted; partially superseded by 0020 (physical keyboard acquisition) | Use private native input adapters with an unchanged upstream host |
| [0020](0020-acquire-native-physical-keyboard-input.md) | Accepted | Acquire Windows physical keys through an exclusive native registration |
| [0021](0021-schedule-private-work-with-owner-thread-apply.md) | Accepted | Schedule private preparation with owner-thread apply |
| [0022](0022-publish-bounded-frame-packets-with-leases.md) | Accepted; partially superseded by 0028 (complete-selection entry and technical value only; leases/fences unchanged) | Publish bounded frame packets with leases |
| [0023](0023-bound-diagnostic-retention-and-export.md) | Accepted | Bound diagnostics retention and export |
| [0024](0024-playobject-and-playworld-gameplay-layer.md) | Accepted; partially superseded by 0025 (Level/publication/cleanup/resources), 0027 (D1/D4/D5/D6/D8 component extensions only) | Add a thin PlayObject and PlayWorld gameplay layer |
| [0025](0025-authored-worlds-and-additive-levels.md) | Accepted; partially superseded by 0026 (D2 roots, D3 commands/admission, D6 slot interpretation), 0027 (component non-goal and D2/D4/D6 Level-v3 composition only), 0028 (D2/D4/D6 model/Level-v4 and retained preparation only) | Author Worlds and stream independently owned Levels |
| [0026](0026-level-centric-management.md) | Accepted; partially superseded by 0027 (D2 Level-v3 component viewpoints only), 0028 (D2 Level-v4 admission only) | Open Levels into engine-managed Worlds through one checked manager |
| [0027](0027-extensible-playobject-components.md) | Accepted 2026-11-07; partially superseded by 0028 (D8/D9/D10/D11 mesh/model extensions only); Feature 014 baseline implemented, successor implementation pending | Extensible PlayObject components, runtime composition and Level-v3 authoring |
| [0028](0028-mesh-sections-and-model-composition.md) | Accepted 2026-11-12; exact partial supersessions recorded; target contracts authorized, implementation/evidence pending | Sectioned mesh selections, material slots and prepared single-owner model composition |

The exact `Engine/Source/Runtime/Core/Public/Math.h` gateway includes only
`Common_3/Utilities/Math/MathTypes.h` and exposes `JetEngine::Math` aliases
`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform` and
`Transform`. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts. This is an alias-only exception, not a directory-wide Forge allowance.

## Adding a decision

Use the next unused four-digit number and the project ADR template. Begin Proposed,
record affected-owner approval before implementation, and retain numbers forever.
Semantic changes require a superseding ADR; spelling/link edits preserve meaning.
World:Object stage 3 remains a future consumer/decision gate, not a delivered identity change.
