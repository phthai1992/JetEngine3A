<!--
Sync Impact Report
- Version change: 1.0.0 -> 2.0.0
- Modified principles:
  - II. The Forge Is Contained by ForgeBackend -> II. The Forge Is Contained by
    Approved Private Integration Boundaries
- Added sections: None.
- Removed sections: None.
- Follow-up TODOs:
  - ADR-0004 and affected architecture documents must land before any
    FoundationHost implementation.
-->

# JetEngine Constitution

## Core Principles

### I. Dependencies Flow Toward the Engine

Across the three product areas, compile-time dependencies MUST flow in the direction
`Project -> Framework -> Engine`. Engine modules MUST NOT depend on Framework or a game project,
and Framework modules MUST NOT depend on a game project. An upper layer MAY skip an intermediate
layer only to consume an approved lower-layer public contract; a dependency MUST never point
upward. Projects are consumers of Engine and Framework contracts and MUST remain removable
without changes to either product area. This direction keeps technical runtime policy, reusable
game semantics, and game-specific behavior independently understandable and testable.

### II. The Forge Is Contained by Approved Private Integration Boundaries

Only `ForgeBackend` and
`Engine/Source/Programs/Launcher/Private/FoundationHost/**` MAY include The Forge
headers directly. The latter path exists solely to adapt `IApp`, invoke the
application-entry macro, translate host lifecycle values, and use the host controls
needed by the accepted entry lifecycle; it MUST NOT define a public contract or
expose a Forge type. `ForgeBackend` remains the only graphics translation module.
The Forge types MUST NOT appear in any JetEngine public header or contract.
`GraphicsRHI` MUST expose engine-owned descriptors, identifiers, handles, and
errors. Framework and Projects MUST NOT depend on `ForgeBackend`, access native
renderer objects, or retain backend pointers. This boundary contains upstream
change and preserves an engine-owned graphics vocabulary.

### III. Core Remains Foundational

`Core` MUST remain independent of graphics and gameplay. It MUST NOT depend on another JetEngine
runtime module or own graphics, windowing, gameplay, or asset policy. Its dependencies are limited
to the standard library and explicitly approved small foundations. Code that needs a higher-level
concept MUST live in the module that owns that concept instead of expanding `Core`. A small,
one-way foundation prevents dependency cycles and keeps low-level facilities usable by every
runtime configuration, including headless tools.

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
2. confirm dependency direction and absence of The Forge leakage;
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
architecture. Approval MUST include the owners of every affected module or product area. A change
to an accepted architectural decision MUST add a superseding ADR; accepted ADR history MUST NOT
be rewritten semantically. The constitution and affected architecture documents MUST land before
or with, never after, dependent implementation.

Constitution versions use semantic versioning. A MAJOR increment removes or incompatibly
redefines a principle or governance guarantee. A MINOR increment adds a principle or materially
expands mandatory guidance. A PATCH increment clarifies wording without changing obligations.
Every amendment MUST update the Sync Impact Report, version, and Last Amended date.

Every plan, specification, task set, and pull-request review MUST include a constitution compliance
check. Noncompliance blocks merge. Where practical, dependency direction, forbidden includes,
public-header boundaries, tests, documentation, and ignored generated directories MUST be enforced
automatically; until automation exists, reviewers MUST verify them explicitly. Compliance review
MUST use the current constitution and the authority order defined above.

**Version**: 2.0.0 | **Ratified**: 2026-08-02 | **Last Amended**: 2026-08-02
