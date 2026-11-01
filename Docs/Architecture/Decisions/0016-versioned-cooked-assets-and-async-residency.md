# 0016: Version cooked content and separate asset identity from residency

- Status: Accepted
- Date: 2026-10-31
- Decision owners: Repository owner; Asset, AssetCooker, RenderCore, Renderer, EngineRuntime, Launcher, project content, Windows and Android build/test owner scopes
- Scope: Initial cooked mesh/texture/material path, content byte access, stable identity, async loading and explicit CPU/GPU residency
- Supersedes: ADR-0009's temporary built-in geometry/project-shader arrangement only; its World-to-render boundary is preserved
- Superseded by: None
- Acceptance prerequisite: Satisfied on 2026-10-31 by the accepted [cooked-content byte-source amendment](../../../.specify/memory/proposals/0001-cooked-content-byte-source.md), authoritative in Constitution 4.0.0. Implementation/fixture verification remains pending.

## Acceptance record

- Accepted: 2026-10-31 by the repository owner / task requester for every listed affected-owner scope.
- Evidence: `Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.`
- Confirmation: the requester subsequently authorized correction of all seven analysis findings and synchronization of the decisions/Constitution, while explicitly excluding production implementation.
- Implementation status: not implemented by this documentation change. Historical conditional/proposal wording below describes the reviewed design; the Accepted status governs authority. Native builds, capability proofs and device acceptance remain required tasks.
- Constitution II approval is recorded before this ADR takes effect; its scope is exactly the read-only cooked-byte adapter, not a general IO boundary.
- Result mapping is specified by the approved follow-up clarification [Error outcomes EO1](../../../specs/010-architecture-remediation/contracts/error-outcomes.md); no runtime enum/API is implemented here.

## Context

[Review R06–R08](../Reviews/2026-10-31-aaa-architecture-review.md) identifies no engine-owned content path, demo geometry in Renderer and a fixed upload limit. `Asset` and `AssetCooker` exist as planned boundaries only. PC and Android need the same asset identity and loading behavior, while their cooked payloads, packaging and device limits may differ. An Android APK asset is not an ordinary path that `std::ifstream` can open.

FoundationHost already includes public `IFileSystem.h` for existing host/capture setup. That does not authorize it as a general content service: Constitution principle II limits it to the accepted application/lifecycle adapter. Supplying cooked bytes through that boundary is a deliberate capability expansion that must be accepted in a narrow amendment before implementation. No direct foundation access is added to Asset, RenderCore or a project.

## Decision drivers

- Stable content identity survives source rename, World transition and GPU device reset.
- Versioned deterministic cooker output is reproducible, disposable and platform-specific without becoming authored source.
- Loading, cancellation and shutdown do not call back into closed Worlds or reset sessions/devices.
- Both platforms exercise real packaged content; the renderer and launcher contain no hard-coded Sandbox content.

## Considered options

1. Continue compiling geometry and shader filenames into Renderer.
2. **Introduce a narrow typed content path, then extract a reusable Asset service after two implemented consumers require it.**
3. Parse arbitrary DCC formats and compile shaders in the playing runtime.
4. Introduce a general object/asset/package reflection system and distributed cache immediately.

## Decision

Choose option 2, conditional on acceptance and the constitution prerequisite. This ADR authorizes no source changes while Proposed. It does not introduce GC, object-property reflection, dynamic plugins, general component storage, a generic job scheduler, or a new foundation include boundary.

### Owners and dependency edges

`Asset` at L3 owns stable IDs, typed cooked-content validation, load requests, CPU payloads and CPU residency records. It depends on Core and declares the engine-owned `IAssetByteSource` contract in its public surface; it never depends on World, Renderer, GraphicsRHI, Launcher or The Forge. Launcher implements/injects that byte source and depends downward on Asset. A service does not depend on the program implementing its interface.

`AssetCooker` is a Program depending on Asset's format/identity contract and Core; runtime modules never depend on the cooker. Its source/output file access uses the standard host filesystem, with no Forge include. It uses an engine-authored typed source interchange for the first mesh/texture/material fixtures, not a general DCC importer. External DCC conversion can produce this interchange later. `RenderCore -> Asset/GraphicsRHI`; `Renderer -> RenderCore/GraphicsRHI`; `EngineRuntime -> Asset` to own session demand scopes. Projects consume public Asset/RenderCore/World contracts. ForgeBackend receives resource bytes/descriptors, never asset-loading policy.

The first two concrete consumers are Sandbox and a separately implemented `Projects/ContentValidation` game that supplies distinct content and can open/close its own scene. Implement the narrow content consumers before extracting a general registry/cache/request service; until both exist, keep shared helpers limited to the exact typed format/validation they already use. A test double alone does not satisfy the two-consumer rule. The new project type/build target and service edges require accepted architecture and module-map updates before source appears.

### Stable identities and cooked schema

- `AssetId` is an authored 128-bit UUID stored in a sidecar manifest; zero is invalid. Rename preserves it; duplicate IDs fail cook. It is independent of ObjectId, EntityId, paths and GPU handles.
- `ContentKey` is SHA-256 over canonical source bytes, import settings, cooker/schema version, platform profile and ordered dependency content keys. It names disposable derived data, not authored identity. Dependency cycles are rejected.
- A version-1 manifest maps AssetId to kind, ContentKey, relative cooked location, dependency AssetIds, declared byte size and a SHA-256 digest of the complete cooked payload bytes. ContentKey identifies build inputs; the separate payload digest permits runtime integrity verification without source assets and avoids a self-hashing header. Ordering is canonical; paths are package-relative and reject traversal/absolute paths.
- Every binary payload has explicit little-endian magic, schema version, kind, content key, total length, bounded table counts, and 64-bit offsets/lengths. Parsers check overflow, overlap and bounds before allocation. No C++ struct dump, native pointer, runtime ID, or SIMD-layout assumption is permitted.
- Initial mesh payloads contain one static indexed primitive: explicitly encoded IEEE-754 float32 positions, normals and UVs plus uint16/uint32 indices. Non-finite vertex values, invalid indices and declared counts above the configured budget fail validation. Skinning, morphs and compression are excluded.
- Initial texture payloads are immutable RGBA8 2D data with explicit colour-space flag, dimensions and mip offsets/row lengths. The mandatory common path supports this baseline on both platforms; compressed platform variants require a declared format/capability and separately validated payload, never an assumed Android GPU format.
- Initial material payloads describe a fixed unlit textured or vertex-colour material, shader variant key, versioned binding-layout key and texture AssetIds. Shader bytecode/FSL outputs are cooker/build outputs for the platform. Arbitrary C++ class factories or runtime shader compilation are not asset formats.

Schema compatibility is exact for version 1: unsupported versions or layout keys are rejected with AssetId and reason. A schema change requires a version bump and recook; runtime does not guess old layouts. Only immutable CPU payloads cross from decode work to the owning service.

### Concrete packaged byte access

The byte-source interface supports opening a manifest-approved relative cooked locator, reading a bounded range into caller-owned bytes, closing the request and reporting not-found/short-read/cancelled/IO errors. Asset sees engine-owned descriptors/tokens and byte arrays only. It does not know `FileStream`, resource-directory enums, APK managers or native paths.

After the narrow constitution amendment and this ADR are accepted, the implementation remains inside `Launcher/Private/FoundationHost` and uses only the existing public `Common_3/Utilities/Interfaces/IFileSystem.h` interface. It mounts a dedicated read-only cooked-content resource directory using the generated path statement. Windows staging supplies ordinary cooked files; Android packaging places the same logical tree under APK assets and reads it through the foundation's APK-aware file IO. Use uncompressed stored entries for the initial range-readable payloads; the package validator checks entry placement/compression. No extraction-to-writable-path shortcut, authored Java/JNI logic or Android-private include is introduced.

The host owns the adapter and one bounded read worker until all outstanding streams/read operations have completed or been cancelled and joined. Each request owns its own stream; stream use is confined to that worker. Thread-safety of the pinned file IO implementation, with request-local streams and a mount table fixed before the worker starts, must be proved before worker reads are enabled. Read completions are queued and applied on the main thread; the worker never calls main-thread-only graphics or gameplay APIs. A sequential pump may exercise the same request contract during the first consumer stage but must report its blocking IO cost; asynchronous acceptance requires the measured worker-backed implementation. This proposal does not create a generic job system.

The amendment must authorize this exact cooked-byte capability and public file-system interface at the existing private boundary, while preserving every other non-math containment restriction. If it is not accepted, the content IO work remains blocked; a dedicated Platform/file service needs a replacement ADR and cannot be silently substituted.

### Requests, scopes and residency

Requests carry AssetId, request generation, opaque demand-scope generation and expected session generation. CPU load states are `Queued -> Reading -> Validating -> Ready`, with terminal `Failed`/`Cancelled`; cancellation can also detach a demand from an already-ready shared payload. Completion is applied by the session/main-thread pump only after validating all generations and that the scope is still open. Workers never hold a World pointer or invoke gameplay callbacks.

Asset owns immutable CPU payloads; explicit demand tokens record which scopes need them. Closing a scope cancels its outstanding demands and suppresses later completions. Payload eviction is an owner decision after outstanding reads/demands end, not an implicit smart-pointer assignment side effect. Partial decode/allocation failure releases its owned buffers exactly once. Session shutdown stops new requests, cancels and awaits its outstanding reads, and drains completion records before destroying the session service. The host-owned byte source outlives those services; final host shutdown joins its worker and destroys streams/adapter only after all request owners are quiescent. A later session may use the surviving host source without inheriting old completions.

RenderCore owns GPU residency per device epoch: `Absent -> Uploading -> Resident`, or `Failed/Cancelled -> Retiring`. Upload tickets use [ADR-0015](0015-gpu-resource-retirement-and-binding-contracts.md); CPU readiness is not GPU readiness. A committed render snapshot pins the resident resources it uses until its frame lease ends and device retirement tracks submitted uses. Releasing a World demand cannot free submitted GPU resources. Device reset discards residency for the old epoch while AssetId and retained CPU payloads remain meaningful within the content-service lifetime.

The current same-frame snapshot contract remains. Multi-frame render-thread handoff requires a later ADR. A loading or failed material uses a declared project-supplied placeholder; mandatory startup content failure can reject World open with an AssetId-specific error. Missing optional content cannot be mistaken for success or silently reduce a scene to the first 128 items.

## Rationale

Typed cooked data and explicit owner scopes make loading testable without native types or an object graph. The exact mesh/texture/material path earns the abstraction through two consumers; full package/reflection systems and a distributed cache would add unrelated policy before demand exists.

## Consequences

### Positive

- PC and Android share identity/error/cancellation semantics and use platform-appropriate cooked outputs.
- Renderer loses its built-in geometry/project-name dependency; another game supplies content through contracts.
- Content rebuilds are deterministic and isolated to changed dependencies.

### Negative

- Asset, cooker, IO adaptation and project integration create cross-module work that must be sequenced independently.
- UUID sidecars, schema compatibility, explicit demand scopes and worker shutdown are new maintenance contracts.
- The exact private content-IO expansion needs constitution approval; an existing include alone is insufficient authority.

### Migration and removal

Accept the narrow amendment and this ADR, synchronize ownership/dependencies, then implement typed formats/cooker and the two consumer paths. Introduce shared Asset service only after both consumers exist. Add CPU loading before GPU upload; integrate accepted ADR-0015; migrate Sandbox's geometry and shaders to project content; add project-selected bootstrap inputs so Launcher implementation does not name either game. Keep generated cooked bytes under ignored build/derived/staging roots.

Before shipping content, rollback can remove both consumer integrations and the new service after cancelling requests and retiring GPU work. Removing a shipped format requires a superseding ADR, a content migration/recook and removal of the exact IO capability through the amendment process. Never reinterpret a shipped schema or rewrite accepted ADR history.

### Follow-up work

- [ ] Record affected-owner acceptance and the required constitution amendment before implementation.
- [ ] Define version-1 schema fixtures, deterministic cook inputs/outputs, dependency keys and malformed-payload tests.
- [ ] Implement both real game consumers, approved byte adapter, cancellation and CPU/GPU residency separately.
- [ ] Remove Renderer/Launcher references to Sandbox-specific geometry, shader paths and bootstrap selection.

## Validation

Headless tests cover rename/duplicate identity, dependency cycles, deterministic recook, unknown schema, wrong kind/hash, bounds/overflow, unsupported texture variant, missing files, short reads, partial failure, cancellation at every state, closed-scope completion and late completion after session/device reset. One unchanged asset must retain its ContentKey when an unrelated asset changes; dependent keys must change when an imported dependency changes.

Build/test on MSVC Debug/Release/Automation and NDK arm64 Debug/Release. Package inspection must verify cooked payloads and shader variants for each APK. On PC and physical ARM64 Android, run both game consumers with more than 128 drawables, cold/warm load, scene unload during IO/upload, surface recreation during loading, and repeated World open/close. Verify no late callbacks, leaks, invalid GPU use or shared-content path edits to engine code. Record native ARM64, graphics validation availability and lifecycle evidence; unavailable hardware or inconclusive recreation remains open acceptance.

## Revisit conditions

- General DCC import, compressed/streamed textures, skinned meshes, patch distribution, or production content scale requires additional schema/capabilities.
- Streaming budgets require a generic job scheduler, multi-queue uploads or multi-frame snapshots; those get their own ADRs.
- A persistent cache spans sessions/processes or networking/serialization wants to store runtime object handles.

## References

- [Constitution](../../../.specify/memory/constitution.md), principles I–VII; [sequencing](../07-implementation-sequencing.md).
- [ADR-0009](0009-render-scene-boundary.md), [ADR-0010](0010-depth-buffer-reverse-z.md), [ADR-0015](0015-gpu-resource-retirement-and-binding-contracts.md).
- [Module ownership](../02-module-map.md), [dependency rules](../03-dependency-rules.md), [runtime layers](../09-runtime-layers.md).
- [Review](../Reviews/2026-10-31-aaa-architecture-review.md), [existing host](../../../Engine/Source/Programs/Launcher/Private/FoundationHost/JetEngineApp.cpp).
