# SceneFramework

Scope: implemented module contract. Owner: SceneFramework. Reviewed: 2026-11-12.

SceneFramework owns World/Level semantic documents, explicit type codecs and charged
prepared configuration. Host tools parse; Runtime consumes validated cooked values and
never TOML/INI. The application source singly owns one 4 MiB aggregate plan/config/boot
pool shared across retained/cancelling providers; only certified close releases the
lease.

Direct Level-v1/v2/v3 roots are supported alongside explicit
World-root compatibility. Main-only opening references differ from streamed resident
demands. Package closure is deterministic and checked before publication.

Detailed behavior: [maintained contract](../../../Docs/Architecture/Contracts/cooked-content.md).

## Module ownership

SceneFramework owns immutable World/Level document semantics, explicit codecs and
prepared configurations. The source owns its 4 MiB plan pool; a fresh uniquely owned
provider borrows it per session. Native World lifetime and managed object dispatch
remain lower/public contracts, not a second simulation.

## Module contract

[Host composition](Public/Host/LevelStreamingApplication.h) copies codec descriptors and
borrows an immutable catalog that outlives the application source.
[PlanDecodeContext](Public/PlanDecodeContext.h) reserves native configuration and
scratch bytes including block/alignment overhead. All registered noexcept destructors
run before any blocks return to the pool. Constructor calls borrow configs and copy
their values; arena-backed storage must not escape.

## Module errors

Invalid schema, canonical values, type/version, exact direct dependencies or viewpoint
fail before gameplay construction. CapacityExceeded rejects plan/native expansion
without raising budgets. Required startup failure rolls back all cohorts and never
publishes a partial World.

Unsupported schema versions report explicit failure. Additive preparation and data-only
preload are implemented; final Windows/MuMu acceptance is recorded in
[closure](../../../specs/013-level-centric-management/closure.md).

## Module compatibility

[Accepted ADR-0025](../../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md)
governs the schema and deferred transaction. Existing eager compositions,
ClassInfo/ObjectId/EntityId, technical JETCOOK1 bytes and Forge containment remain
compatible. The host parser stays outside this Runtime module.

## Level-v3 decoding and composition (T070-T079)

[ADR-0027](../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
places explicit component codecs, Level-v3 semantic validation and prepared
composition here. Pure preflight validates keys/types/graphs/dependencies and
declared camera targets before gameplay construction; preload Loaded creates no
owners/components. The single 4 MiB plan pool charges immutable config, aligned
descriptors/graph scratch/destructors and separate mutable created-ref maps.
Constructors copy settings; plan-backed storage cannot escape certified release.

V3 keeps JETCOOK2/DVAL/DEPS and the semantic-qualified key recipe, with a default-
compatible Host composition/view-selection bridge. V1/v2/eager and old owner/lens
selection retain their meanings; Asset gets no component semantics. See
[Level management](../../../Docs/Architecture/Contracts/level-management.md).
Core v3 decoding/composition and built-in codecs are implemented. Runtime and source
registrations remain separate. The Host copies project component descriptors, pure
preflight checks spatial parents and declared camera types before constructors, and
composition admits source order then binds forward parents before owner OnCompose.
Each codec result must identify exactly one fresh matching owner/key/ClassInfo
admission. Loaded preload retains charged plans without creating gameplay objects.
Host content checkers now share production PreparedLevel preflight, including
component codecs, graph/camera validation and owner/root/component admission.
Sandbox health and ContentValidation lifetime descriptors are registered by both
real applications and pure checkers. Explicit v3 authoring/migration is implemented;
current behavior is described in the [component contract](../../../Docs/Architecture/Contracts/components.md)
and [authoring guide](../../../Docs/Guides/component-authoring.md). Actual
[platform](../../../specs/014-playobject-components/evidence/platform-matrix.md) and
[production](../../../specs/014-playobject-components/evidence/production.md) scope is
separate from the earlier checkpoints. See
[authoring evidence](../../../specs/014-playobject-components/evidence/authored-components.md)
and the [foundation checkpoint](../../../specs/014-playobject-components/evidence/authored-components-foundation.md).

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in [ModelDocument](Public/ModelDocument.h), `CookedModelDocument.cpp`, `PreparedModelStore`, and `LevelContentSession`.**

Owns `Model-v1` and Level semantic schema `4` validation, package-versus-resident demand separation, and `PreparedModelStore` (`<= 64` layouts, `<= 64` models) retained inside the unique `4 MiB` `PlanPool` after transient `PreparedLevel` disposal (saturation peak `173056 B`, retained `49432 B` Win / `49440 B` And). Verified across `Sandbox` and `ContentValidation` with `gameplayConstructors=0`.

Authority: [ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md). Scoped evidence: [layout accounting](../../../specs/015-mesh-model-composition/evidence/layout-accounting.md) and [traceability](../../../specs/015-mesh-model-composition/evidence/traceability.md).
