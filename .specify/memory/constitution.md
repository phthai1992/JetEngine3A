<!--
CONSTITUTION 5.0.0 AMENDMENT -- APPROVED AND AUTHORITATIVE

Sync Impact Report
- Motivation: migrate JetEngine L0 graphics, platform host, and Core math from The Forge to Google Filament (Vulkan-only), an engine-owned L1 Platform module (Win32 + Android NDK) with Launcher narrowed to Composition Root, and pure C++ Core math (Right-Handed convention).
- Version change: 4.0.0 -> 5.0.0 (major amendment).
- Approval: repository owner / task requester, 2026-11-20, for all eight affected owner scopes; explicit evidence is recorded in Amendment Record below and in the accepted amendment at .specify/memory/proposals/0002-filament-platform-core-math.md.
- Affected principles: Principle II (redefines explicit private integration boundaries for FilamentBackend/Private/** and Platform/Private/** with an M2-M6 staged transitional sunset of The Forge), Principle III (restores Core to 100% pure C++ STL-only owning JetEngine::Math, withdrawing the ADR-0006 FoundationMath gateway exception at M2.1), and Review Gate 2 under Development Workflow and Quality Gates.
- Compatibility impact: MAJOR because it withdraws the ADR-0006 FoundationMath Core gateway exception (M2.1), replaces FoundationHost / IFileSystem.h / ForgeBaseActivity.java with L1 Platform + Launcher Composition Root (M3/M6.1), replaces Left-Handed Reverse-Z projection with Right-Handed OpenGL NDC z in [-1, 1] (M2.2), and replaces GraphicsRHI / ForgeBackend / FSL shaders with scene/resource RenderBackend (ISP), Vulkan-only FilamentBackend, and offline .mat -> .filamat packaging (M4-M6).
- Migration plan: M1 governance approval & doc synchronization -> M2 pure C++ Core math & Right-Handed convention -> M3 L1 Platform (Win32 + Android NDK) -> M4 DerivedData Filament build cache & offline matc/.filamat pipeline -> M5 ISP RenderBackend & private FilamentBackend -> M6 Launcher Composition Root, complete removal of The Forge, and full Windows/Android Vulkan acceptance.
- Added section: Constitution 5.0.0 Amendment Record; Constitution 4.0.0 cooked-byte amendment preserved verbatim under Amendment history alongside Constitution 3.0.0 math-gateway history.
- Removed principles/sections: none.
- Required authoritative-architecture updates: Constitution 5.0.0, accepted proposal 0002-filament-platform-core-math.md, ADR-0029 through ADR-0032 and ADR index lineage; architecture overview (01), module map (02), dependency rules (03), runtime layers (09); Platform, RenderBackend, and FilamentBackend module READMEs (distinguishing accepted target contracts from current transitional implementation); governance/documentation verification scripts.
- Runtime implementation across M2-M6, DerivedData/matc pipeline setup, boundary fixture updates at M6.3, and Windows/Android Vulkan device acceptance remain separate implementation and verification gates, never claimed complete by this documentation synchronization. No template change is required.
-->

# JetEngine Constitution

> **CONSTITUTION 5.0.0 -- AUTHORITATIVE.** On 2026-11-20 the repository owner
> accepted the Constitution 5.0.0 amendment (Principles II, III, Review Gate 2)
> and ADR-0029 through ADR-0032 for all eight affected owner scopes. Acceptance
> records authoritative target architecture; M2–M6 runtime implementation and
> Windows/Android Vulkan evidence remain separate gates not claimed complete by
> this documentation synchronization.

## Amendment Record

- **Status**: Approved and authoritative as of 2026-11-20.
- **Approver**: Repository owner / task requester, acting for all affected scopes.
- **Evidence**: `Tôi chấp nhận đề xuất Constitution 5.0.0 và ADR-0029 đến ADR-0032 cho toàn bộ các phạm vi owner đã nêu; hãy chạy Pha 1B để đồng bộ toàn bộ tài liệu kiến trúc.`
- **Motivation**: Replace The Forge across L0 graphics, platform hosting, and Core math with Vulkan-only Google Filament confined strictly to `Engine/Source/Runtime/FilamentBackend/Private/**`, native Win32/Android NDK OS/input/IO confined strictly to `Engine/Source/Runtime/Platform/Private/**`, `Launcher` narrowed to an L4 Composition Root, and pure C++17/20 STL-only `JetEngine::Math` owned directly in `Engine/Source/Runtime/Core/Public/Math.h` (Right-Handed convention).
- **Affected principles**: Principle II, Principle III, and Review Gate 2 under Development Workflow and Quality Gates.
- **Compatibility impact**: Major incompatible withdrawal of the ADR-0006 `FoundationMath` Core gateway exception (M2.1), `FoundationHost`/`IFileSystem.h`/`ForgeBaseActivity.java` host exceptions (M3/M6.1), Left-Handed Reverse-Z projection (M2.2), and `GraphicsRHI`/`ForgeBackend`/FSL shaders (M4–M6), phased cleanly under the M2–M6 Staged Transitional Sunset Clause.
- **Migration plan**: Execute Milestones M1 through M6 in `Docs/Plans/filament-migration-plan.md`: M1 (approve & synchronize governance) -> M2 (`Core/Math` & Right-Handed convention) -> M3 (`Platform` L1 Win32 + Android NDK) -> M4 (`DerivedData` Filament cache & `.mat` -> `.filamat` pipeline) -> M5 (`RenderBackend` ISP & `FilamentBackend` Vulkan/`NOOP`) -> M6 (`Launcher` Composition Root, complete removal of The Forge, governance lock, and Win64/Android Vulkan acceptance).
- **Required authoritative-architecture updates**: Synchronize `.specify/memory/constitution.md` (`5.0.0`), `.specify/memory/proposals/0002-filament-platform-core-math.md`, `Docs/Architecture/Decisions/0029..0032` and `README.md` lineage, `01-architecture-overview.md`, `02-module-map.md`, `03-dependency-rules.md`, `09-runtime-layers.md`, `Engine/Source/Runtime/Platform/README.md`, `Engine/Source/Runtime/RenderBackend/README.md`, and `Engine/Source/Runtime/FilamentBackend/README.md` (distinguishing accepted target contracts from pre-M2..M6 implemented behavior).
- **Removal**: Any future replacement of Google Filament or native platform backends requires migrating consumers behind `RenderBackend` or `Platform`, updating `Launcher` composition, passing boundary/parity verification, and adopting a superseding ADR and constitution amendment without rewriting accepted history.

| Affected owner scope | Approver | Approval date | Evidence |
|---|---|---|---|
| Constitution and architecture policy | Repository owner / task requester | 2026-11-20 | Explicit acceptance of Constitution 5.0.0 and ADR-0029..0032 in this chat |
| Core and Engine-owned Math (`JetEngine::Math`) | Repository owner / task requester | 2026-11-20 | Explicit acceptance of Constitution 5.0.0 and ADR-0029..0032 in this chat |
| Platform L1 (Win32 / Android NDK & Packaged Bytes) | Repository owner / task requester | 2026-11-20 | Explicit acceptance of Constitution 5.0.0 and ADR-0029..0032 in this chat |
| `RenderBackend`, `RenderCore`, `Renderer`, and `FilamentBackend` | Repository owner / task requester | 2026-11-20 | Explicit acceptance of Constitution 5.0.0 and ADR-0029..0032 in this chat |
| `Asset`, `AssetCooker`, and Filament Material Pipeline (`.mat` / `.filamat`) | Repository owner / task requester | 2026-11-20 | Explicit acceptance of Constitution 5.0.0 and ADR-0029..0032 in this chat |
| `Launcher` Composition Root and Windows / Android Build Graphs | Repository owner / task requester | 2026-11-20 | Explicit acceptance of Constitution 5.0.0 and ADR-0029..0032 in this chat |
| `GameFramework`, `SceneFramework`, and Project Consumers (`Sandbox` / `ContentValidation`) | Repository owner / task requester | 2026-11-20 | Explicit acceptance of Constitution 5.0.0 and ADR-0029..0032 in this chat |
| Architecture and Test Governance | Repository owner / task requester | 2026-11-20 | Explicit acceptance of Constitution 5.0.0 and ADR-0029..0032 in this chat |

## Amendment history

### Constitution 4.0.0 cooked-content byte-source amendment of 2026-10-31

The following approval record remains historical; 5.0.0 supersedes the Forge `IFileSystem.h` `FoundationHost` byte-source and host role across M3/M6.1 in favor of L1 `Platform` + `Launcher` Composition Root while preserving every original 2026-10-31 approval verbatim.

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

### II. Google Filament and Native Platform Libraries Are Contained by Explicit Private Integration Boundaries

Direct Google Filament, Vulkan, and native operating-system or NDK headers are
permitted only inside two explicitly bounded private implementation trees:

1. **Graphics translation (`FilamentBackend`)**: `Engine/Source/Runtime/FilamentBackend/Private/**`
   is the ONLY location permitted to include Google Filament or Vulkan headers
   (`<filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, and `<vulkan/...>`).
   `FilamentBackend` depends only on `Core` and `RenderBackend`, exposes only pure
   JetEngine contracts and the single public factory
   `CreateFilamentRenderBackend(std::uint64_t deviceEpoch, bool headlessNoop = false)`
   in `Engine/Source/Runtime/FilamentBackend/Public/FilamentRenderBackend.h`, and
   supports Vulkan-only (`Backend::VULKAN`) on Windows and Android plus
   `Backend::NOOP` for headless tests.
2. **Platform abstraction (`Platform`)**: `Engine/Source/Runtime/Platform/Private/**`
   is the ONLY location permitted to include native Win32 (`<Windows.h>`,
   `<commctrl.h>`, etc.) or Android NDK (`<android_native_app_glue.h>`,
   `<android/input.h>`, `<android/asset_manager.h>`, `<android/log.h>`, etc.) headers
   (`Platform/Private/Windows/**` using pure Win32, RawInput,
   `CreateFileW`/`SetFilePointerEx`/`ReadFile`, and `OutputDebugStringA`/`stderr`;
   `Platform/Private/Android/**` using `android_main`, standalone NDK
   `android_native_app_glue`, `AInputEvent`, `AAssetManager`, and
   `__android_log_print`, packaged with `android.app.NativeActivity` and
   `libJetEngine.so`). `Platform` sits strictly at Layer 1 depending only on `Core`
   and `Application` (never L3 `Asset`, graphics, or gameplay).
   `Platform/Public/PlatformPackagedBytes.h` provides pure read-only packaged
   byte-range primitives using Core-only types; L4 `Launcher` (`LauncherApp.cpp`)
   wraps those primitives with a thin private adapter implementing
   `Asset::IAssetByteSource`. Native file handles, mounts, paths, errors, and
   callbacks MUST remain private, and the adapter MUST NOT own asset identity,
   decode/import/cook policy, residency, gameplay, or GPU resource creation.

Graphics, renderer, render target, resource, command, swapchain, descriptor,
application-host, operating-system/window, Android-native, Filament, Vulkan,
Win32, and The Forge types or headers MUST NOT appear in any `Public/` header or
general contract (`RenderBackend`, `RenderCore`, `Renderer`, `Asset`, `World`,
`EngineRuntime`, Framework, Projects, `Core`, `Application`, or `ObjectRuntime`).
Framework and Projects MUST NOT depend on `FilamentBackend`, access native
renderer or platform objects, or retain backend or OS handles/pointers.

**M2–M6 Staged Transitional Sunset Clause**: During the staged migration across
Milestones M2–M5, pre-existing The Forge inclusions are authorized solely to
persist temporarily inside their already-approved legacy boundaries while each
subsystem migrates in sequence: `Engine/Source/Runtime/Core/Public/Math.h`
(temporarily including `Common_3/Utilities/Math/MathTypes.h` for the eight
transitional aliases `Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`,
`MatrixTransform`, and `Transform`) until M2.1 completes;
`Engine/Source/Programs/Launcher/Private/FoundationHost/**` (including read-only
`Common_3/Utilities/Interfaces/IFileSystem.h` in `CookedContentByteSource`) until
M3/M6.1 completes; and `Engine/Source/Runtime/ForgeBackend/Private/**` plus
legacy `GraphicsRHI` until M5/M6.2 completes (while Filament `DerivedData` caches
and `.filamat` packaging land in M4 and `RenderBackend`/`FilamentBackend` land in
M5). No new The Forge inclusions, headers, or public capabilities MAY be
introduced during the transition, and complete retirement and removal of The Forge
(`Engine/Foundation/TheForge`), `GraphicsRHI`, `ForgeBackend`, `FoundationHost`,
`Common_3/**`, and `FoundationMath` is mandatory at M6.2/M6.3.

### III. Core Remains Foundational

`Core` (`Engine/Source/Runtime/Core/`) MUST remain independent of graphics,
windowing, platform OS APIs, and gameplay. Its dependencies are limited strictly to
the pure C++17/20 standard library (zero external dependencies). It MUST NOT depend
on any other JetEngine runtime module, `Platform`, `FilamentBackend`,
`RenderBackend`, `Launcher`, Framework, Projects, graphics initialization,
application startup, or own graphics, windowing, gameplay, or asset policy.

`Engine/Source/Runtime/Core/Public/Math.h` owns `JetEngine::Math` directly in pure
C++ (`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `Transform`, where
`Mat4` is column-major 64-byte `alignas(16)` matching `filament::math::mat4f`),
withdrawing the ADR-0006 `FoundationMath` / `Common_3/Utilities/Math/MathTypes.h`
eight-alias exception at M2.1 (subject only to the M2–M6 Staged Transitional Sunset
Clause in Principle II until M2.1 lands). Code that needs a higher-level concept
MUST live in the module that owns that concept instead of expanding `Core`. A
small, zero-external-dependency foundation prevents dependency cycles and keeps
low-level facilities usable by every runtime configuration, including headless tools.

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
2. confirm dependency direction (`Project -> Framework -> Engine`, downward layer
   flow, `Core` with zero external dependencies, and `Platform` strictly at L1
   depending only on `Core` and `Application` with no L3 `Asset`, graphics, or
   gameplay dependency); verify `Engine/Source/Runtime/Core/Public/Math.h` owns
   `JetEngine::Math` with zero external dependencies (zero `FoundationMath` or
   `Common_3/Utilities/Math/MathTypes.h` coupling after M2.1); verify strict
   private containment of Filament/Vulkan includes inside
   `Engine/Source/Runtime/FilamentBackend/Private/**` and Win32/Android NDK
   includes inside `Engine/Source/Runtime/Platform/Private/**`; confirm zero
   Filament, Vulkan, Win32, Android NDK, or The Forge types/headers leak into
   any `Public/` header or general contract; and during the M2–M5 staged
   transition verify that no new The Forge inclusions are introduced prior to
   complete retirement at M6.2/M6.3;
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

**Version**: 5.0.0 | **Ratified**: 2026-08-02 | **Last Amended**: 2026-11-20
