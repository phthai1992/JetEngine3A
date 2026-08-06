# 0006: Expose pinned Forge math through one Core gateway

- Status: Accepted
- Date: 2026-08-06
- Decision owners: Core, Foundation integration, Launcher/FoundationHost, Framework, Projects, Windows build, Android build, and architecture/test infrastructure owners
- Scope: Core public math contract and every Engine, Framework, Project, program, test, and generated build-graph consumer
- Supersedes: ADR-0002, ADR-0004, and ADR-0005 only where they absolutely prohibit every public Forge type; all graphics, host, lifecycle, platform, Android-native, resource, and ownership decisions remain active
- Superseded by: none

> Governance gate satisfied: the Codex task requester approved this actual ADR
> and the actual Constitution 3.0.0 amendment for every affected-owner scope with
> the explicit response `approve` on 2026-08-06. That approval is the recorded
> review evidence that changed this ADR to `Accepted` and made Constitution 3.0.0
> authoritative; dependent work remains ordered by `tasks.md`.

## Approval gate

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

## Context

JetEngine needs vectors, quaternions, matrices, and transforms for later Core
Engine work. The pinned The Forge revision already supplies the required
header-only math implementation, but Constitution 2.0.0 and accepted ADRs permit
Forge headers only in two private integration trees and prohibit all Forge types
in public contracts. Creating parallel JetEngine storage would duplicate the
representation and require routine conversions, while broad direct access to the
foundation would weaken the existing graphics and platform boundary.

The requested source-level reuse therefore requires a deliberately narrow public
exception, a major constitution amendment, explicit affected-owner approval, and
mechanical enforcement before any gateway or build-manifest implementation.

## Decision drivers

- Reuse the math implementation pinned at The Forge commit
  `7443530ef7e888771f307de74b7872becfd64450` without modifying the submodule.
- Provide type identity and direct interoperability without wrapper storage,
  allocation, or conversion.
- Keep one auditable JetEngine-owned public entry and a finite supported surface.
- Preserve every graphics, renderer, resource, command, swapchain, window,
  Android-native, application-host, and lifecycle containment rule.
- Keep Core independent of other JetEngine runtime modules, Framework, Projects,
  graphics devices, platform hosts, and game projects.
- Make Windows/SSE and Android/NEON behavior, generated build inputs, and future
  foundation revision changes repeatably verifiable.

## Considered options

1. Add one Core-owned alias gateway over the pinned foundation types.
2. Create JetEngine-owned math storage wrappers and conversion functions.
3. Permit direct `MathTypes.h` includes throughout Engine, Framework, and Projects.
4. Extract or fork the upstream math implementation into JetEngine-owned source.
5. Keep the current boundary unchanged and defer the math foundation.

## Decision

Once the approval gate is satisfied, Core owns exactly one public gateway:

`Engine/Source/Runtime/Core/Public/Math.h`

That exact file alone may directly include:

`Common_3/Utilities/Math/MathTypes.h`

The gateway exposes exactly these same-type aliases and no other public math
names, helper API, implementation, storage, or conversion layer:

| `JetEngine::Math` name | Pinned global foundation type |
|---|---|
| `Vec2` | `::vec2` |
| `Vec3` | `::vec3` |
| `Vec4` | `::vec4` |
| `Quaternion` | `::Quat` |
| `Mat3` | `::mat3` |
| `Mat4` | `::mat4` |
| `MatrixTransform` | `::Transform3` |
| `Transform` | `::AffineTransform` |

All public consumers include the Core gateway and use only the
`JetEngine::Math` names. Transitive visibility of another upstream declaration
does not make it supported. Direct `TheForge`, any `Common_3/**`, or bare
`MathTypes.h` includes remain forbidden outside the exact gateway and the two
separately accepted private trees:

- `Engine/Source/Runtime/ForgeBackend/Private/**` for graphics translation; and
- `Engine/Source/Programs/Launcher/Private/FoundationHost/**` for application
  entry and host lifecycle adaptation.

Forge renderer, render-target, resource, command, swapchain, descriptor,
application, operating-system/window, Android-native, and other non-math types
remain forbidden in general JetEngine public contracts. This ADR does not create
another private adapter or authorize another public Forge subsystem.

### Dependency direction and lifetime

The dependency direction is consumer -> Core public gateway -> pinned foundation
math header. Core gains no dependency on another JetEngine runtime module,
Framework, Projects, ForgeBackend, FoundationHost, FoundationRenderer,
FoundationOS, a graphics device, a native window, or application startup.

The aliases are ordinary values owned by their consumers and have exactly the
underlying foundation value lifetime. The gateway introduces no borrowed
resource, retained pointer, callback, thread affinity, startup/shutdown ordering,
allocation, or transfer of ownership. Source compatibility is deliberately
coupled to the pinned foundation revision; no cross-revision binary-layout or ABI
guarantee is made.

### Convention profile

- Angles are radians.
- Matrices contain columns and multiply column vectors as `matrix * vector`.
- Local TRS composition is `translation * rotation * scale`; the rightmost
  operation applies first.
- Hierarchy composition is `parentWorld * childLocal`.
- Bounded calculated scalars are compared with absolute epsilon `1e-5f`.
- Values are explicitly initialized; default construction is never assumed to
  produce zero or identity.
- No public contract or test guarantees exact `sizeof`, alignment, packing, or a
  compact three-scalar SIMD layout.
- Persistent scene, save, and network formats must encode named scalar fields,
  never raw math-object memory.

Authored Windows and Android manifests grant the foundation math include-root
capability only to targets that compile the gateway or an approved consumer.
Generators reproduce the platform projects; generated Visual Studio, CMake,
Gradle, Ninja, binaries, and intermediates never become authored inputs.

## Rationale

Option 1 is the smallest surface that reuses the pinned implementation while
keeping inclusion and supported names reviewable. Type aliases preserve exact
type identity and eliminate routine conversion. The exact-file rule prevents the
exception from becoming a Core-wide or repository-wide Forge escape hatch.

Option 2 duplicates representation and makes conversion a normal cost. Option 3
broadens coupling beyond auditability. Option 4 creates new implementation,
licensing, maintenance, and update ownership. Option 5 blocks the planned math
foundation and defers later transform work without resolving the underlying
reuse decision.

## Consequences

### Positive

- Engine, Framework, Projects, programs, and headless tests share the pinned
  implementation through one Core spelling.
- Approved values pass directly to foundation inline operations with no wrapper
  or conversion.
- Graphics, host, platform, Android, and lifecycle knowledge stays in the
  existing private integration boundaries.
- Exact boundary fixtures, compile contracts, and shared convention cases make
  the exception repeatably auditable on both platforms.

### Negative

- Public source compatibility and incidental layout remain coupled to the pinned
  upstream revision.
- `MathTypes.h` transitively declares unsupported global names that C++ cannot
  hide without wrappers or upstream changes; repository policy must reject their
  use in public contracts.
- Every foundation revision change incurs cross-platform revalidation.
- Constitution 3.0.0 and synchronized architecture documentation are required
  before implementation may begin.

### Follow-up work

- [x] Record approval from every affected owner for this actual proposal and the
  actual proposed Constitution 3.0.0 diff.
- [x] Accept this ADR and make Constitution 3.0.0 authoritative only after that
  approval is recorded.
- [ ] Synchronize all affected architecture, module, foundation, framework,
  roadmap, build, and test documentation.
- [ ] Implement the exact gateway, authored build capabilities, boundary policy,
  public-contract compilation, and shared convention tests only after the
  governance checkpoint passes.

## Validation

- A governance audit verifies recorded affected-owner approval, Constitution
  3.0.0 metadata and amendment rationale, this ADR, lineage-only updates to
  ADR-0002/0004/0005, the ADR index, and every affected architecture/module
  document describe the same gateway, header, aliases, and prohibitions.
- `verify-foundation-boundary.ps1 -RequireProductionEntry -RunFixtureTests`
  accepts the exact gateway, rejects every other direct foundation include,
  rejects raw/non-allowlisted upstream spellings in public consumers, preserves
  graphics/platform/Android-native fixtures, and retains exactly one production
  entry.
- Windows Debug, Release, and Automation compile the public contract and run the
  shared convention suite without graphics or application-host initialization.
- Android Debug and Release compile a Core-only native test executable, keep it
  outside both APKs, and an explicitly authorized API-31+ ARM64 device runs the
  same named convention cases with NEON.
- Generated-output and source-control audits prove the dependency exists only in
  authored manifests/generators and introduces no generated project, binary, or
  intermediate as source.

## Revision compatibility and revalidation

The decision applies only to commit
`7443530ef7e888771f307de74b7872becfd64450`. Any change to the pinned foundation
revision moves the gateway to revalidation-required state. Before acceptance of
that revision, maintainers must rerun alias identity/public-contract compilation,
the shared convention suite on Windows and an explicitly authorized Android
device, boundary and governance audits, generated-output validation, the Windows
regression matrix, Android Debug/Release builds, package-only inspection, and
device lifecycle validation. A revision that changes the eight mappings,
semantics, or supported contract requires a new reviewed architecture change.

## Migration or removal strategy

To replace the upstream math implementation, add a superseding ADR, migrate all
consumers atomically to the replacement Core contract, update the constitution
and authoritative architecture, and remove the authored include capabilities and
exact gateway exception only after no consumer depends on them. The aliases do
not promise an ABI-compatible library swap; a breaking source migration may be
required.

To remove the feature without replacement, first remove consumers and platform
test/build wiring, then remove `Math.h`, restore the absolute constitution and
boundary prohibition through the amendment process, and record the superseding
decision. Rollback while this ADR is merely proposed may delete the unapproved
proposal and Constitution diff; after acceptance, accepted ADR history must not
be rewritten semantically.

## Revisit conditions

- The pinned foundation revision, mappings, initialization behavior, layout, or
  optimized platform selection changes.
- A ninth math type or any non-math Forge capability is requested publicly.
- Core would need graphics, platform, host, Framework, Project, allocation,
  ownership, or conversion responsibilities.
- Physical Windows/SSE or Android/NEON evidence contradicts the convention
  profile or `1e-5f` tolerance.
- JetEngine adopts an engine-owned math implementation or a stable serialization
  format for these values.

## References

- [JetEngine Constitution](../../../.specify/memory/constitution.md)
- [ADR-0002](0002-isolate-the-forge-behind-a-backend.md)
- [ADR-0004](0004-use-foundation-application-host.md)
- [ADR-0005](0005-foundation-android-host.md)
- [Forge Math Foundation specification](../../../specs/003-forge-math-foundation/spec.md)
- [Forge Math Foundation plan](../../../specs/003-forge-math-foundation/plan.md)
- [Forge Math public contract](../../../specs/003-forge-math-foundation/contracts/forge-math-public-contract.md)
- [Foundation boundary contract](../../../specs/003-forge-math-foundation/contracts/foundation-boundary-contract.md)
- [Cross-platform validation contract](../../../specs/003-forge-math-foundation/contracts/math-validation-contract.md)
