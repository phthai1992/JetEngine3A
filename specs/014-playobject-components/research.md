# Research: Extensible PlayObject Components

Date: 2026-11-07. Status: design research complete. ADR-0027 was subsequently
accepted by the repository owner for all listed scopes on this date; no component
runtime, budget fit or platform execution is claimed.

Inputs: [spec](spec.md), [Accepted ADR-0027](../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md).
Three read-only research tracks examined lifetime/access, spatial/content
integration and validation/budgets. The decisions below consolidate their findings.

## R1 — Placement and reuse

**Decision:** C++17 component authoring belongs to existing GameFramework L6;
SceneFramework owns persistent semantics/codecs. Reuse ObjectRuntime identity,
World slot storage, Asset claims and extracted RenderScene.

**Rationale:** Existing module edges already allow these owners. The request is
user extension and runtime composition, not an ECS/storage replacement.

**Alternatives considered:** fixed capability switches, per-owner ObjectTables,
reflection/GC and a new component runtime module add either insufficient
extensibility or unnecessary ownership/dependency changes.

## R2 — Admission must include the automatic root

**Decision:** Reserve owner/root metadata and requested bytes together, admit
their native objects sequentially and return an owner ref only after both bind.
Never create the root inside the owner's initialized-create binder.

**Rationale:** ObjectTable holds its admission guard through the binder and
rejects nested admission. Root failure after native owner publication must retain
a provisional retiring record/charges until certified native disposal.

**Alternatives considered:** nested root creation fails the existing guard;
erasing the provisional owner leaks ownership/accounting.

Evidence: [PlayAdmission](../../Framework/Source/GameFramework/Private/PlayAdmission.cpp),
[Object admission tests](../../Engine/Source/Runtime/ObjectRuntime/Tests/ObjectAdmissionTests.cpp).

## R3 — Runtime mutation uses the existing managed boundary

**Decision:** Freeze component cohorts/apply topology at the beginning of
PlaySessionAdapter OnTick, alongside BeginFrame/Prepare/Start, before game/frame
and owner/component updates. Initial composition remains in the existing required
population transaction.

**Rationale:** This is the actual managed admission seam. Component-created work
must not join a cohort already being dispatched.

**Alternatives considered:** adding EngineRuntime phases or synchronously invoking
hooks inside Add/Remove introduces redundant sequencing or reentrancy.

Evidence: [session adapter](../../Framework/Source/GameFramework/Private/PlaySessionAdapter.cpp),
[dispatcher](../../Framework/Source/GameFramework/Private/PlayDispatcher.cpp).

## R4 — Component and owner authority must both survive validation

**Decision:** Extend callback origin and checked views with a tagged, qualified
component issuer plus owner identity. Validate both captured issuer and current
outer callback origin, including World/Level/input/manager/owner-borrow access.

**Rationale:** Manager Resolve currently searches only PlayObject records.
Using a component ID would reject all calls; substituting only owner ID would
let a self-removed component keep authority through owner/game getters.

**Alternatives considered:** a global current component, TLS, per-component arena
slots or checking only the first getter do not preserve existing borrow ceilings.

Evidence: [scope implementation](../../Framework/Source/GameFramework/Private/PlayApplication.h),
[manager validation](../../Framework/Source/GameFramework/Private/PlayLevelManager.cpp).

## R5 — Ready is scoped during startup

**Decision:** Prepared is Pending to ordinary lookup. A started component can be
borrowed inside its own owner's initial Start, or from a later component's
same-owner Start after the target has started, before publication. Outside observers remain
Pending; ordinary owner borrows remain Ready-only.

**Rationale:** Owner Inspect currently additionally requires streaming publication.
Reusing it unchanged would prevent the coordination required by FR-016.
The exception applies to started components observed during permitted callbacks;
a component currently entering Start is not yet Ready.

**Alternatives considered:** publishing early violates atomic startup; granting
all candidate observers mutable access broadens authority.

Evidence: [lookup predicates](../../Framework/Source/GameFramework/Private/PlayWorldState.cpp).

## R6 — Compact storage and measured bounds

**Decision:** A compact ComponentRecord holds identity/key/owner/phase/order and
Entity binding; per-scene mutation records are bounded. Configuration/final
spatial values live in charged native component payloads/World, and diagnostics
use bounded shared witnesses rather than a full FailureSummary per component.

**Rationale:** The current owner Record contains 242 bytes of diagnostic strings
before its other data. Cloning that record 8192 times cannot be assumed to fit
the unchanged 4 MiB Framework budget.

**Alternatives considered:** silently raising budgets, per-component scopes or
unaccounted heap maps would invalidate existing resource contracts.

Implementation must calculate aligned sizeof totals on MSVC and Android clang
before adoption. The design is resolved by compact storage and fail-closed
admission; the actual future layout measurement remains a required implementation
gate, not an observed research result.

Evidence: [state allocation](../../Framework/Source/GameFramework/Private/PlayWorldState.cpp),
[application accounting](../../Framework/Source/GameFramework/Private/PlayApplication.cpp),
[profile](../../Docs/Validation/resource-budgets.md).

## R7 — Scene ownership and root teardown

**Decision:** Only SceneComponents have Entity bindings. The automatic @root
borrows the owner's existing Entity; owner detach alone destroys that Entity.
Other scene components own their technical Entity until certified teardown.

**Rationale:** Wrapping a root is not allocating a second root or transferring
Entity lifetime to two owners. Parent links do not transfer PlayObject ownership.

**Alternatives considered:** component-owned root destruction double-releases
the same Entity; one Entity for all spatial components cannot represent their
independent transforms.

## R8 — KeepWorld must reject shear

**Decision:** Preserve TRS local storage and implement checked atomic reparenting
in World using approved math aliases/scalar arithmetic. Reject ill-conditioned
parents or a local result that cannot be represented as TRS without shear.
Use the precise checks in [spatial contract](contracts/scene-rendering.md).

**Rationale:** Inverse(parentWorld) * childWorld may contain shear after rotated
non-uniform scale even when the parent is invertible.

**Alternatives considered:** general affine local storage broadens the feature;
silently discarding skew moves geometry incorrectly. Upstream free decompose
helpers are outside the exact math gateway and have unsuitable unchecked paths.

Evidence: [TRS composition](../../Engine/Source/Runtime/World/Public/EntityTransform.h),
[existing checked view numerics](../../Engine/Source/Runtime/RenderCore/Private/ViewMatrices.cpp).

Review refinement: classify zero-length columns exactly before normalization;
tiny nonzero axes are not silently collapsed. Normalized dot tests apply only
to nonzero axes; missing bases are completed deterministically.

## R9 — Reuse the render boundary and restore hidden selections

**Decision:** Each mesh writes existing RenderContent/drawable state on its own
Entity. Aggregate tuple accounting includes both compatibility visuals and mesh
components. Keep asset selection when hidden and restore it before showing.

**Rationale:** SetDrawable(false) clears technical render content. Renderer
already batches extracted entities and need not know any component types.

**Alternatives considered:** traversing components in Renderer reverses ownership;
counting only legacy owner visuals bypasses the 64-tuple ceiling.

Evidence: [visual accounting](../../Framework/Source/GameFramework/Private/PlayVisuals.cpp),
[World extraction](../../Engine/Source/Runtime/World/Private/World.cpp).

## R10 — Camera selection needs a default-compatible host seat

**Decision:** Add a startup selection value/PopulateWithViewSelection hook that
defaults to the existing Populate owner/lens path. Component targets carry owner
ref + key and resolve only after component startup, inside candidate authority.
Native EngineRuntime ViewpointDesc stays Entity + lens.

**Rationale:** Current provider output is only PlayViewpoint, so a camera
component cannot be selected from saved composition by owner UUID alone.

**Alternatives considered:** casting component identity to owner identity or
changing the native render seat is unnecessary and loses semantics.

Evidence: [host content seat](../../Framework/Source/GameFramework/Public/Host/PlayLevelContent.h),
[prepared population](../../Framework/Source/SceneFramework/Private/PreparedLevel.cpp).

## R11 — Level-v3 uses existing envelopes and explicit codecs

**Decision:** Add Level semantic v3; definitions retain JETCOOK2, technical
mesh/texture/material retain JETCOOK1. Keep ClassInfo layout, AssetKind, project
schema 3, counted catalogs and the current version-qualified ContentKey recipe.
Custom component dependencies must be explicitly declared in Level.dependencies;
use the same explicit rule for new component mesh references.

**Rationale:** Asset validates generic DVAL/DEPS, not gameplay type/version
semantics. The semantic guard is in SceneFramework, and the cooker already hashes
the passed semantic version. No new container format is needed.

**Alternatives considered:** teaching Asset project component types or replacing
old golden vectors would violate ownership or erase compatibility evidence.

Evidence: [semantic decoder](../../Framework/Source/SceneFramework/Private/CookedLevelDocument.cpp),
[cooker](../../Framework/Source/Programs/WorldLevelTool/Private/WorldLevelCooker.cpp),
[wire oracle](../../Tests/Integration/WorldLevelWireOracle.py).

Review refinement: existing host migration schema 1 is specifically World-to-
Level, requiring fresh IDs/destinations. In-place Level-v3 upgrade therefore gets
typed operation/schema-2 plans/receipts/journals and a separate candidate helper,
not weaker old validators.

## R12 — Host normalization is version/type-specific

**Decision:** Normalize component scene TRS and the built-in jet.camera lens
values to exact binary32-as-binary64 source numbers. Do not blanket-round custom
component data. Version-dispatch viewpoint parsing and allow main initial streams
for v2/v3.

**Rationale:** Current host Normalize assumes lens fields in every viewpoint and
only normalizes top-level transforms; nearPlane=0.1 otherwise fails the exact
runtime float rule.

**Alternatives considered:** runtime source parsing or globally rounding custom
values either duplicates host work or changes project-defined data semantics.

Evidence: [source parser](../../Framework/Source/Programs/WorldLevelTool/Private/SourceDocumentParser.cpp),
[validation helpers](../../Framework/Source/SceneFramework/Private/DocumentValidation.h).

## R13 — Existing validation catalogs plus component-specific evidence

**Decision:** Extend explicit source/test catalogs and existing suites; add
separate component production witnesses/assessors and negative controls.
Do not reuse old 011–013 production reports as component acceptance.

**Rationale:** New cpp files are not discovered automatically. Native, compile,
fixture and observed graphics/device results have different declared coverage.

**Alternatives considered:** a parallel build/test stack or synthetic-only
production claims would lose the existing provenance guarantees.

See [quickstart](quickstart.md) and [validation contract](contracts/validation.md).
All research questions have concrete design choices. Actual approval is recorded
in ADR-0027; measured implementation evidence remains an explicit execution gate.
