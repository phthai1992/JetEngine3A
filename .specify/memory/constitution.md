<!--
CONSTITUTION 4.0.0 AMENDMENT -- APPROVED AND AUTHORITATIVE

Sync Impact Report
- Motivation: read packaged cooked bytes through one explicit private adapter on PC and Android.
- Version change: 3.0.0 -> 4.0.0 (major amendment).
- Approval: repository owner / task requester, 2026-10-31, for all affected
  scopes; explicit evidence is recorded in Amendment Record below and in the
  accepted amendment at memory/proposals/0001-cooked-content-byte-source.md.
- Modified principle: II, lifecycle-only FoundationHost capability expanded by
  one exact read-only cooked-content adapter through public IFileSystem.h.
- Compatibility impact: MAJOR because the previously lifecycle-only role is
  incompatibly broadened; public non-math Forge types remain prohibited.
- Added section: current amendment record; prior math amendment retained as history.
- Removed principles/sections: none.
- Required synchronization: ADR0012-0018 status/index and predecessor lineage;
  architecture overview, module map, dependency rules, lifecycle/layer contracts;
  Foundation/Launcher/Asset/cooker and affected module READMEs; feature010
  spec/plan/tasks/contracts; math-governance version/approval validation.
- Runtime implementation, module-catalog migration, boundary fixtures and native
  PC/Android acceptance remain implementation tasks, never claimed complete by
  this documentation synchronization. No template change is required.
-->

# JetEngine Constitution

> **CONSTITUTION 4.0.0 -- AUTHORITATIVE.** On 2026-10-31 the repository owner
> accepted the actual Constitution II amendment and ADR0012-0018 for all affected
> owner scopes. Acceptance is recorded; implementation and PC/Android evidence
> are separate gates and have not been completed by this documentation change.

## Amendment Record

- **Status**: Approved and authoritative as of 2026-10-31.
- **Approver**: Repository owner / current task requester, acting for the affected scopes.
- **Evidence**: `Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.`
  The same requester subsequently instructed: `đồng bộ ADR 0012–0018 và Constitution II theo chấp thuận của tôi`.
- **Motivation**: Read packaged cooked bytes on both Windows and Android without
  exposing foundation/native IO to Runtime, Framework or Projects.
- **Affected principle**: II only; exact private role/header authorization above.
- **Compatibility impact**: Major role expansion. The proposed 3.1.0 label was
  provisional; the existing governance rule requires 4.0.0 for this incompatible
  redefinition. No additional permission is inferred beyond the accepted text.
- **Migration**: Record approval, synchronize accepted architecture, then perform
  task-scoped governance/fixture verification before implementing the adapter.
  No pending approval must be requested again for this accepted scope.
- **Required authoritative-architecture updates**: The sources named in the Sync
  Impact Report must distinguish accepted target contracts from implemented behavior.
- **Removal**: Migrate consumers and remove the adapter before withdrawing its
  authorization through a superseding decision and constitution amendment.

| Affected owner scope | Approver | Approval date | Evidence |
|---|---|---|---|
| Constitution and architecture policy | Repository owner / task requester | 2026-10-31 | Explicit acceptance of Constitution II amendment in this chat |
| Launcher/FoundationHost and foundation containment | Repository owner / task requester | 2026-10-31 | Same explicit acceptance for the submitted amendment |
| Asset byte source and request lifetime | Repository owner / task requester | 2026-10-31 | Same explicit acceptance for the submitted amendment |
| Windows and Android packaged-content flow | Repository owner / task requester | 2026-10-31 | Same explicit acceptance for both primary platforms |
| Project consumers and verification | Repository owner / task requester | 2026-10-31 | Same explicit acceptance for the submitted amendment |

## Amendment history

### Constitution 3.0.0 math gateway amendment of 2026-08-06

The following approval record remains historical and preserves ADR0006 authority;
4.0.0 changes only the additional private cooked-byte role.

- **Status**: Approved and authoritative as of 2026-08-06
- **Motivation**: JetEngine should reuse the pinned The Forge math implementation
  through one Core-owned public gateway instead of creating duplicate math
  storage and conversion layers, while keeping all graphics, resource, host,
  window, Android-native, and lifecycle capabilities contained.
- **Affected principles**: Principle II changes from an absolute public-Forge-type
  prohibition to one exact alias-only math exception. Principle III names that
  pinned math header as an approved small Core foundation without expanding
  Core's ownership. Review gate 2 changes accordingly.
- **Compatibility impact**: This is a major, incompatible narrowing of a 2.0.0
  governance guarantee. Public contracts may expose only the eight approved
  aliases through `Engine/Source/Runtime/Core/Public/Math.h`; no other Forge
  public surface becomes compatible or authorized.
- **Migration plan**: After all approvals are recorded, accept ADR-0006 and make
  this amendment authoritative; update every source listed in the Sync Impact
  Report; implement and pass the governance/boundary audit; only then introduce
  the gateway and authored build capabilities. A future removal or replacement
  requires a superseding ADR, consumer migration, removal of authored build
  capabilities and the exact-file exception, and another constitution amendment.
- **Required authoritative-architecture updates**: ADR lineage and index,
  architecture overview, module map, dependency rules, Core roadmap, Foundation,
  Core/runtime, Framework, and test documentation listed in the Sync Impact
  Report must agree before the gateway checkpoint can pass.

| Affected owner scope | Approver | Approval date | Evidence |
|---|---|---|---|
| Core public contract | Codex task requester | 2026-08-06 | Explicit response `approve` in the Codex task after both actual proposals were presented |
| Foundation integration and ForgeBackend containment | Codex task requester | 2026-08-06 | Explicit response `approve` in the Codex task after both actual proposals were presented |
| Launcher/FoundationHost lifecycle containment | Codex task requester | 2026-08-06 | Explicit response `approve` in the Codex task after both actual proposals were presented |
| Framework consumers | Codex task requester | 2026-08-06 | Explicit response `approve` in the Codex task after both actual proposals were presented |
| Project/product consumers | Codex task requester | 2026-08-06 | Explicit response `approve` in the Codex task after both actual proposals were presented |
| Windows authored build graph | Codex task requester | 2026-08-06 | Explicit response `approve` in the Codex task after both actual proposals were presented |
| Android authored build graph | Codex task requester | 2026-08-06 | Explicit response `approve` in the Codex task after both actual proposals were presented |
| Architecture and test policy | Codex task requester | 2026-08-06 | Explicit response `approve` in the Codex task after both actual proposals were presented |

## Core Principles

### I. Dependencies Flow Toward the Engine

Across the three product areas, compile-time dependencies MUST flow in the direction
`Project -> Framework -> Engine`. Engine modules MUST NOT depend on Framework or a game project,
and Framework modules MUST NOT depend on a game project. An upper layer MAY skip an intermediate
layer only to consume an approved lower-layer public contract; a dependency MUST never point
upward. Projects are consumers of Engine and Framework contracts and MUST remain removable
without changes to either product area. This direction keeps technical runtime policy, reusable
game semantics, and game-specific behavior independently understandable and testable.

### II. The Forge Is Contained by Explicit Integration Boundaries and the Exact Core Math Gateway

Direct The Forge includes are permitted only at three explicitly reviewed
boundaries. `Engine/Source/Runtime/ForgeBackend/Private/**` MAY include the
graphics implementation headers required for backend translation.
`Engine/Source/Programs/Launcher/Private/FoundationHost/**` MAY include the
application-host headers required to adapt `IApp`, invoke the application-entry
macro, translate host lifecycle values, and use the controls required by the
accepted entry lifecycle. Inside that same private FoundationHost boundary, a
cooked-content byte-source adapter MAY use only the public
`Common_3/Utilities/Interfaces/IFileSystem.h` interface to read read-only,
platform-packaged cooked content. It MUST implement an engine-owned Asset public
byte-source contract injected by the composition root. Native file objects,
mounts, paths, errors and callbacks MUST remain private. The adapter MUST NOT own
asset identity, decode/import/cook policy, residency, gameplay or GPU resource
creation. This authorization MUST NOT expand to another Forge include directory,
general public IO APIs, source-content writes or Runtime-to-Programs dependencies.
The exact file
`Engine/Source/Runtime/Core/Public/Math.h` MAY include only
`Common_3/Utilities/Math/MathTypes.h` and MAY expose only the eight same-type
aliases `JetEngine::Math::Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
`MatrixTransform`, and `Transform` authorized by ADR-0006.

Every other Engine, Framework, Project, program, and test source MUST consume
approved math through that Core gateway and MUST NOT include The Forge,
`Common_3/**`, or `MathTypes.h` directly. Public consumers MUST use the approved
`JetEngine::Math` spellings and MUST NOT expose raw or non-allowlisted upstream
math names. `ForgeBackend` remains the only graphics translation module, and
FoundationHost remains a private application/lifecycle adapter with only the
additional read-only cooked-byte role accepted on 2026-10-31. Renderer, render
target, resource, command, swapchain, descriptor, application-host,
operating-system/window, Android-native, and every other non-math Forge type MUST
NOT appear in a general JetEngine public header or contract. `GraphicsRHI` MUST
expose engine-owned descriptors, identifiers, handles, and errors. Framework and
Projects MUST NOT depend on `ForgeBackend`, access native renderer objects, or
retain backend pointers. This exact-file exception preserves an engine-owned
graphics and platform vocabulary while making the finite math coupling auditable.

### III. Core Remains Foundational

`Core` MUST remain independent of graphics and gameplay. It MUST NOT depend on
another JetEngine runtime module, Framework, Projects, ForgeBackend,
FoundationHost, graphics initialization, application startup, or own graphics,
windowing, gameplay, or asset policy. Its dependencies are limited to the
standard library and explicitly approved small foundations. ADR-0006 approves
only the pinned header-only math capability through the exact Core gateway and
does not approve wrapper storage, conversion layers, another foundation header,
or another Forge subsystem. Code that needs a higher-level concept MUST live in
the module that owns that concept instead of expanding `Core`. A small, one-way
foundation prevents dependency cycles and keeps low-level facilities usable by
every runtime configuration, including headless tools.

### IV. Cross-Module Architecture Requires an ADR

Every cross-module architecture change MUST be recorded in an Architecture Decision Record under
`Docs/Architecture/Decisions` and accepted before the change is implemented or merged. This
includes adding, removing, or reversing a module dependency; moving responsibility between
modules; changing a public lifecycle, threading model, or persistent format; exposing
backend-specific knowledge; or adding a module, program, service, or project type. The ADR MUST
identify affected owners, direction and lifetime of dependencies, alternatives, consequences,
verification, and a migration or removal strategy. A private refactor that preserves all
documented boundaries and contracts does not require an ADR.

### V. Public Contracts State Ownership and Lifetime

Every public contract MUST define who owns each resource or state object, whether references are
owned, borrowed, shared, or transferred, and when they become invalid. Contracts MUST document
creation and destruction order, shutdown and startup-failure behavior, callback lifetime, and
thread-safety or thread-affinity whenever those concerns apply. Cross-layer data MUST use stable
handles, immutable descriptors, value types, snapshots, command queues, or narrow interfaces in
preference to mutable globals, backend pointers, or gameplay object graphs. Public headers MUST
NOT expose types from another module's `Private` tree. Explicit lifetime rules make failure,
shutdown, and future concurrency behavior reviewable before implementation details harden.

### VI. Implementation Includes Proportional Verification

Every implementation change MUST include tests and documentation proportional to the affected
contract and risk. The change MUST identify the invariant or behavior it affects and add or update
the lowest effective automated coverage: module tests for local behavior, contract or integration
tests for module boundaries, and lifecycle, content, launch, or packaging tests when those paths
change. If an executable test is not practical, the review record MUST state why and provide a
repeatable alternative verification method. Documentation MUST change in the same contribution
when ownership, dependencies, public behavior, lifecycle, threading, persistent data, or generated
data rules change. Implementation without corresponding verification and documentation MUST NOT
be merged.

### VII. Generated Output Is Never Source

Generated files MUST never be treated as authored source, architectural authority, or the sole
record of behavior. Generated artifacts MUST be reproducible and disposable; contributors MUST
change their generator, configuration, schema, or authored input rather than manually editing the
output. `Binaries`, `Intermediate`, `DerivedData`, and `Saved` project directories MUST remain
generated and ignored. Cooked content, imported caches, generated textures, meshes, and shaders
MUST stay outside source-content locations. Architecture and reviews MUST reason from authored
inputs and generation rules, not from transient output.

## Architectural Constraints

`Docs/Architecture` is JetEngine's authoritative detailed architectural source. Within that
corpus, conflicts are resolved in this order: accepted ADRs; dependency rules and module ownership
documents; module-level `README.md` contracts; implementation notes and roadmap documents. No
accepted ADR or subordinate document may contradict this constitution unless the constitution is
amended in the same change.

- Engine owns technical runtime capabilities and MUST NOT own concrete game rules.
- Framework owns reusable gameplay semantics and MUST use public Engine contracts rather than
  backend implementations.
- Projects own game-specific code, content, configuration, tests, packaging metadata, and saved
  data schemas. Reusable code moves out of a project only after independence from that game is
  demonstrated.
- Compiled modules MUST separate supported `Public` contracts from hidden `Private`
  implementation. One module MUST NOT include another module's `Private` files.
- Renderer MUST consume extracted render-scene data and MUST NOT traverse gameplay objects.
  Framework graphics and asset references MUST use stable handles rather than native pointers.
- Programs MAY depend on runtime modules; runtime modules MUST NOT depend on Programs. Production
  modules MUST NOT depend on test targets or test utilities.

## Development Workflow and Quality Gates

Architecture is documented before a cross-module dependency or contract is implemented. A change
begins by identifying its owning module, allowed dependencies, public/private boundary, lifetime,
failure behavior, and verification strategy. Current accepted ADRs remain binding; in particular,
the constitution itself does not authorize implementation that an accepted phase or milestone ADR
has deferred.

Reviews of architecture-affecting work MUST:

1. cite the governing constitution principles and relevant architecture documents or ADRs;
2. confirm dependency direction; verify the exact Core math gateway/header and
   eight alias-only surface when applicable; and confirm absence of direct
   foundation includes, raw/non-allowlisted upstream math spellings, and all
   non-math Forge leakage elsewhere;
3. verify ownership, lifetime, failure, shutdown, and threading rules where applicable;
4. confirm proportional automated tests or a documented repeatable substitute;
5. update architecture, module, and user-facing documentation in the same change; and
6. confirm that generated output is not being introduced or edited as source.

An exception to a documented boundary is an architecture change, not a review waiver. It MUST
follow the ADR and constitution-amendment processes as applicable before implementation proceeds.

## Governance

This constitution governs JetEngine engineering policy. `Docs/Architecture` supplies the detailed
architecture under that policy, and accepted ADRs record architectural decisions. When code,
plans, templates, or local convention conflict with this constitution, the constitution prevails.

Amendments MUST be proposed as a reviewed documentation change that states the motivation,
affected principles, compatibility impact, migration plan, and required updates to authoritative
architecture. Approval MUST include the owners of every affected module or product area and MUST
be recorded with approver identity, date, and review evidence in the actual amendment before it
becomes authoritative. A proposed amendment has no authority to permit dependent implementation.
A change to an accepted architectural decision MUST add a superseding ADR; accepted ADR history
MUST NOT be rewritten semantically. The constitution and affected architecture documents MUST
land before or with, never after, dependent implementation.

Constitution versions use semantic versioning. A MAJOR increment removes or incompatibly
redefines a principle or governance guarantee. A MINOR increment adds a principle or materially
expands mandatory guidance. A PATCH increment clarifies wording without changing obligations.
Every amendment MUST update the Sync Impact Report, version, and Last Amended date.

Every plan, specification, task set, and pull-request review MUST include a constitution compliance
check. Noncompliance blocks merge. Where practical, dependency direction, forbidden includes,
public-header boundaries, tests, documentation, and ignored generated directories MUST be enforced
automatically; until automation exists, reviewers MUST verify them explicitly. Compliance review
MUST use the current constitution and the authority order defined above.

**Version**: 4.0.0 | **Ratified**: 2026-08-02 | **Last Amended**: 2026-10-31
