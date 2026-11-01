# 0005: Reuse the foundation Android host with late-bound presentation surfaces

- Status: Accepted
- Date: 2026-08-03
- Decision owners: JetEngine project
- Scope: Android application entry, private FoundationHost, EngineRuntime surface lifecycle, and ForgeBackend window binding
- Supersedes: none; extends ADR-0004 for Android while preserving its Windows lifecycle decision
- Superseded by: 0006 only for the exact Core public math gateway and eight alias-only types; 0019 only for the thin Android entry and private native input acquisition

> Lineage note (2026-08-06): ADR-0006 partially supersedes only this ADR's
> absolute public-Forge-type wording for the exact
> `Engine/Source/Runtime/Core/Public/Math.h` exception. Android host ownership,
> native-window containment, lifecycle, surface binding, failure cleanup,
> threading, package, and generated-output decisions below remain authoritative.

> Governance gate satisfied: the affected owner reviewed and approved this ADR
> on 2026-08-03. That approval authorized dependent implementation; completion
> remains governed by the dependency and verification gates in `tasks.md`.

## Context

ADR-0004 makes `Engine/Source/Programs/Launcher/Private/FoundationHost/**` the
private owner of The Forge application lifecycle for Windows. Android uses the
same upstream `IApp` contract, but its presentation-window lifetime differs from
Windows: The Forge calls `IApp::Init()` before Android supplies an
`ANativeWindow`, and Android may destroy and recreate that window while keeping
the process and engine session alive.

The current `JetEngineApp` creates `ForgeBackend` with a window during `Init()`
and maps a full unload to shutdown. Applying those rules unchanged on Android
would either use a null window during initialization or destroy the Sandbox world
when the app is backgrounded. The Android MVP also must retain one engine-owned
entry, reuse the upstream Java launcher, keep The Forge and Android native types
out of public contracts, and leave the Windows lifecycle unchanged.

This decision is constrained to a Debug, API-31-or-newer, ARM64, Vulkan 1.1
Sandbox package. Generated Android projects, Gradle files, shaders, native
libraries, staged data, and APKs are outputs rather than architectural inputs.

## Decision drivers

- Keep `JetEngineApp` as the only engine-owned application composition and
  production native-entry owner.
- Reuse the pinned foundation's supported Android host without modifying the
  foundation submodule or adding JetEngine Java/Kotlin lifecycle logic.
- Separate process/session lifetime from replaceable Android presentation-window
  lifetime.
- Preserve Sandbox game and world identity across temporary native-window loss.
- Keep The Forge, `ANativeWindow`, `ANativeActivity`, `android_app`, and Vulkan
  native types inside approved private integration boundaries.
- Make ownership, cleanup ordering, failure state, and thread affinity explicit
  and testable.
- Preserve ADR-0004's Windows device-reset and shutdown behavior and avoid any
  Android-tool prerequisite in Windows-only workflows.

## Considered options

1. Reuse `ForgeBaseActivity`, the existing `JetEngineApp`, and a late-bound
   ForgeBackend window binding while adding an engine-owned
   `SurfaceRecreated` lifecycle reason.
2. Create a JetEngine Java/Kotlin Activity derived from `ForgeBaseActivity` and
   move engine lifecycle coordination into Java/JNI.
3. Add a second Android-specific native application class or `AndroidMain.cpp`.
4. Defer all EngineRuntime initialization from `Init()` to the first `Load()`.
5. Continue passing a window to the graphics-device factory or read The Forge's
   global window implicitly inside ForgeBackend.
6. Put a platform window in `GraphicsRHI::RenderSurfaceDesc` or otherwise expose
   Android/The Forge types through a public engine contract.
7. Map Android `RELOAD_TYPE_ALL` to `Shutdown` and recreate the complete runtime
   and Sandbox world on resume.
8. Replace the pinned foundation host with a JetEngine-owned NativeActivity loop.

## Decision

### Entry and launcher ownership

The installed Android application launches the unmodified, foundation-provided
`com.forge.unittest.ForgeBaseActivity`. It loads `ForgeGame` and enters the
foundation `NativeActivity`/native-app-glue path. JetEngine will not add a custom
Java/Kotlin Activity, Java-side engine/game logic, or a second native application
class for this MVP.

`JetEngineApp` remains the sole engine-owned `IApp`, composition root, and owner
of `DEFINE_APPLICATION_MAIN`. It creates exactly one EngineRuntime session and
selects the existing Sandbox game through the current launcher bootstrap. Android
does not introduce a second production entry.

ADR-0004 remains authoritative for Windows. This ADR extends the permitted
private host to Android; it does not change the Windows full-unload/device-reset
sequence or its session-restart semantics.

### Dependency and type boundaries

Only these existing approved private boundaries may interpret foundation or
Android-native values:

- `Engine/Source/Programs/Launcher/Private/FoundationHost/**` adapts The Forge
  callbacks and reads the current borrowed window value.
- `Engine/Source/Runtime/ForgeBackend/Private/**` converts that value to the
  platform-specific The Forge window representation and owns renderer/surface
  resources.

The binding API exposed by the ForgeBackend module uses only
`GraphicsRHI::IGraphicsDevice&`, `Core::RuntimeResult`, and
`std::uintptr_t`. `GraphicsRHI::RenderSurfaceDesc` remains unchanged. Public
Runtime, Framework, and Project contracts must not expose The Forge, Vulkan, or
Android native types. Core gains no platform or graphics dependency.

### Ownership and lifetime

| Resource/state | Owner | Lifetime and borrowing rule |
|---|---|---|
| Activity, process, and `ANativeWindow` | Android framework, mediated by the foundation host | The native window is valid only for the callback interval guaranteed by The Forge. |
| Java bootstrap | Upstream `ForgeBaseActivity` copied into generated packaging | Bootstrap only; it never owns EngineRuntime, Sandbox, or world state. |
| Application composition | `JetEngineApp` | One instance/session per foundation application lifetime. |
| Graphics device | `JetEngineApp`, through `IGraphicsDevice` | Created without a window and outlives zero or more render-surface generations. |
| Native-window binding | ForgeBackend private state | Non-owning copied scalar; valid from successful bind until clear. No `ANativeWindow_acquire` in the MVP. |
| Swapchain and window-dependent resources | ForgeBackend | Created only while bound; fully destroyed before the binding is cleared. |
| EngineRuntime, Sandbox game, and world | `JetEngineApp` through EngineRuntime | Initialized once and preserved across `SurfaceRecreated`; released during final shutdown. |

Dependency-safe destruction is the reverse of use: EngineRuntime first releases
surface/game/world work that depends on the graphics device, ForgeBackend clears
any remaining non-owning binding after surface resources are gone, and the host
then releases the graphics device and other owned objects.

### Surface binding state

ForgeBackend creates and initializes its renderer/device services in `Unbound`
state without creating a swapchain. The only successful surface sequence is:

```text
Unbound --Bind(non-zero current window)--> Bound
Bound --LoadRenderSurface--> SurfaceLoaded
SurfaceLoaded --UnloadRenderSurface--> Bound
Bound --Clear--> Unbound
```

The host owns the operation ordering; the platform owns the window. Bind does not
acquire the window, and clear does not destroy or release it. Load while unbound,
zero bind, double bind, bind/clear while loaded, backend mismatch, and wrong-thread
access return named failures and leave the last committed state unchanged.
Repeated clear of an already-unbound device is an idempotent cleanup no-op.

### Runtime and callback lifecycle

`Application::ReloadReason` gains the platform-neutral value
`SurfaceRecreated`. It means all presentation/window-dependent resources are
replaced while the initialized runtime session, Sandbox game, and world remain
alive. It is distinct from resize, render-target changes, and final shutdown.

The Android callback mapping is:

| Foundation callback/context | Host action | Resulting runtime state |
|---|---|---|
| `Init()` | Create graphics without a window; create and initialize EngineRuntime/Sandbox once | `Initialized`, unbound, no surface |
| First `Load(RELOAD_TYPE_ALL)` after `INIT_WINDOW` | Bind current window; load with `InitialLoad` | `Running`, first surface generation |
| `Update()` / `Draw()` | Delegate only when a surface is committed and drawable | Remains `Running` |
| `Unload(RELOAD_TYPE_ALL)` paired with Android `TERM_WINDOW` | Stop drawing; unload with `SurfaceRecreated`; clear binding | `Initialized`, same session/game/world |
| Later `Load(RELOAD_TYPE_ALL)` | Bind the new current window; load with `SurfaceRecreated` | `Running`, next surface generation |
| Resize/render-target reload | Use the matching engine-owned reason and the same unload/clear, bind/load ordering when rebinding is needed | Session/game/world preserved |
| Final `Exit()` | Perform idempotent final shutdown and release ownership | `Terminated` |

Pause, focus loss, resume, and focus gain do not independently create or destroy
the runtime. A pause accompanied by `TERM_WINDOW` follows the surface-recreation
sequence. Defensive `Update()` or `Draw()` calls while no committed surface is
loaded are skipped and never reach released presentation resources.

The host tracks initialization, whether a surface has ever loaded, current
drawable/loaded state, stable session and world identities, and a monotonically
increasing surface generation. The surface generation advances exactly once only
after a successful load; session and world identities do not change during
`SurfaceRecreated`.

### Failure cleanup

Every failure names the failing stage and preserves a state from which final
cleanup is safe:

| Failure point | Required cleanup and committed state |
|---|---|
| Graphics-device or runtime initialization | Record the failing stage; finalize any partially initialized runtime; release owned objects; never attempt surface work. |
| Missing/zero current window or bind failure | Do not call surface load; retain an initialized, non-drawable session; leave prior binding state unchanged. |
| Partial surface-load failure | Destroy partial window-dependent graphics resources, clear the binding when safe, keep `SurfaceLoaded=false`, and do not update/draw. Because the host `Load()` callback returns failure, finalize the runtime/session once and leave the later `Exit()` callback idempotent. |
| Surface-unload failure | Stop drawing, retain enough binding/state to retry or perform final cleanup, report failure, and never clear a binding while resources may still reference it. |
| Clear failure | Retain the copied binding and report failure; do not pretend the window was detached. |
| Final shutdown after any prior failure | `FinalizeShutdown()` begins shutdown if required, tolerates an absent surface, performs at most one effective session shutdown, and makes repeated cleanup harmless. |

Android lifecycle evidence is emitted to logcat independently of desktop file
diagnostics. Records use the versioned `JetEngineLifecycle ` plus schema-1 JSON
contract defined by `android-foundation-host-lifecycle.md`, including named stage,
reason, outcome, session generation, surface generation, and world identity. A
failed transition does not advance committed generations or enable drawing.

### Thread affinity

Creation, initialization, bind, surface load, update, draw, surface unload, clear,
final shutdown, and destruction remain serialized on The Forge application/runtime
thread. The Java UI thread never calls EngineRuntime or ForgeBackend directly.
Android Debug retains JetEngine thread validation. No JetEngine worker thread and
no cross-thread native-window transfer are introduced by this decision.

### Build and generated-output boundary

JetEngine-authored Android configuration, generators, and minimal packaging
overlays live under `Scripts/Build/Android`. The generator reads the pinned
foundation inputs without editing them. The generated CMake graph, Gradle
workspace, compiled shaders, native libraries, staged runtime content, logs, and
APKs remain disposable beneath `Build/Android`, `Intermediate/Android`, and
`Binaries/Android`; device-validation logs remain disposable beneath
`Saved/AndroidValidation`. Android generation does not emit `.sln` or `.vcxproj`
files.

Android scripts are opt-in. Windows generation and build paths do not import the
Android manifest, inspect Android environment variables, or probe JDK, SDK, NDK,
CMake, Ninja, Gradle, AGDE, or `adb`.

### Implementation note: Gradle/CMake build migration (2026-08-04)

Android build orchestration now uses the pinned foundation Gradle wrapper and
Android Gradle Plugin with `externalNativeBuild`. The generated Gradle workspace
invokes SDK CMake `3.22.1`, bundled Ninja, and NDK `21.4.7075529` for the sole
shared target `ForgeGame` and ABI `arm64-v8a`. The generator derives the
foundation OS, Renderer, and Ozz source selection from pinned upstream project
definitions but never edits the submodule. This replaces the earlier Visual
Studio/AGDE build attempt only; it does not change the accepted entry, ownership,
surface lifecycle, cleanup, threading, public-boundary, or migration decisions
above.

## Rationale

Option 1 is the smallest design that uses the pinned foundation's production host
while preserving JetEngine's existing composition root and public vocabulary.
Separating device lifetime from presentation-window lifetime matches Android's
actual callback order. A named `SurfaceRecreated` reason makes the session-
preserving behavior explicit without teaching EngineRuntime about Android.

The rejected Java/JNI and second-entry options duplicate ownership and diverge
from the current native application architecture. Deferring the complete runtime
to `Load()` makes process/session ownership depend on a transient surface. Global
window lookup or a public native handle hides lifetime coupling or leaks platform
types. Rebuilding the whole runtime on backgrounding violates the required stable
session/world behavior. Replacing the foundation loop expands the MVP into a new
platform host implementation.

## Consequences

### Positive

- Android exercises the existing `JetEngineApp`, EngineRuntime, Sandbox, and
  triangle rather than a sample or parallel application architecture.
- Native-window ownership and invalid-order failures become explicit and testable.
- Temporary surface loss preserves game/world state and cannot be mistaken for
  final shutdown.
- Public contracts remain foundation-neutral and Windows retains its established
  lifecycle.
- Generated Android work stays reproducible, disposable, and outside the
  foundation submodule.

### Negative

- The private host must distinguish Android surface recreation from Windows full
  reload even though The Forge uses `RELOAD_TYPE_ALL` for both contexts.
- ForgeBackend gains a small module-level bind/clear API and additional binding
  state that must be validated on every transition.
- The MVP relies on the foundation callback interval rather than retaining
  `ANativeWindow`; an upstream lifecycle change requires review.
- Device acceptance still needs a physical device and manual visual confirmation;
  a bounded run that never observes native-window replacement is inconclusive.

### Implementation and acceptance state

- [x] Add the platform-neutral `SurfaceRecreated` runtime behavior and tests.
- [x] Implement and test the ForgeBackend bind/load/unload/clear state machine.
- [x] Adapt `JetEngineApp` and structured lifecycle logging to this callback map.
- [x] Implement deterministic generation, package/staging assertions, and
  architecture/source-control gates.
- [x] Build and inspect the real Debug API-31 ARM64 Vulkan Sandbox APK through
  Gradle/CMake/Ninja with the pinned JDK/SDK/NDK toolchain.
- [x] Build Windows Debug, Release, and Automation and pass the C++
  runtime/backend/host suites in an Android/JDK/NDK/CMake/Ninja/Gradle-isolated
  child environment.
- [ ] Complete the Windows executable-launch/lifecycle portion of that isolated
  matrix on a host whose Code Integrity policy permits the freshly built unsigned
  Sandbox executable. The current Smart App Control policy blocks launch after
  compilation and C++ tests pass.
- [ ] Prove three launches and same-process surface recreation on a qualifying
  physical device with the required manual triangle observations.

The remaining unchecked items are acceptance evidence, not permission to widen
the MVP or substitute a custom Activity, sample application, or public native
type.

## Validation

- Unit tests prove `SurfaceRecreated` returns Runtime from `Running` to
  `Initialized`, preserves game/world identity, reloads to `Running`, and still
  permits idempotent final shutdown.
- ForgeBackend tests cover zero/double bind, unbound load, ordered success,
  clear/rebind while loaded, repeated clear, backend mismatch, wrong thread, and
  unchanged state after each failure.
- Host-policy tests cover first load, Android full unload, drawable guards,
  stable session/world identity, monotonic surface generation, and final exit.
- Architecture checks reject The Forge/Android native types outside approved
  private boundaries, any second `DEFINE_APPLICATION_MAIN`, and any custom
  JetEngine Java/Kotlin Activity or Java-side game logic.
- Generated-output/package checks prove the foundation submodule stays clean and
  no generated CMake/Gradle project, shader, library, staged data, or APK is
  treated as source; no Android Visual Studio project is emitted.
- Package inspection proves API 31, ARM64-only `libForgeGame.so`, the fully
  qualified upstream Activity, required triangle shaders/content, and absence of
  example Art, ReloadServer, automation inputs, unsupported ABIs, and credentials.
- Physical-device validation observes the foundation `the-forge-app` / `term
  window` marker followed by the canonical `SurfaceRecreated` sequence in the
  same PID/session/world and a later surface generation. Failure to observe that
  callback-to-recreation evidence is `Inconclusive`, not a pass.
- Windows generation, Debug/Release/Automation compilation, and the C++
  runtime/backend/host suites pass with Android/JDK/NDK/CMake/Ninja/Gradle
  variables removed and fail-fast discovery protection for those tools. The
  remaining executable-launch/lifecycle portion is currently blocked by host
  Smart App Control and is not recorded as passing.

## Migration or removal strategy

If JetEngine later adopts a custom Activity or JNI namespace, replace the
foundation Activity binding through a superseding ADR; keep Java as bootstrap
unless engine ownership is deliberately re-architected. If a newer foundation
requires retaining `ANativeWindow`, revise this decision and the binding contract
together, adding balanced acquire/release and failure-path tests before changing
ownership semantics.

If JetEngine replaces The Forge's Android host, add a superseding ADR, introduce
and verify the replacement event-loop owner, migrate `JetEngineApp` composition to
that owner, and then remove the FoundationHost Android exception. If replaceable
surfaces later become a general platform service, migrate the scalar bind/clear
seam to an engine-owned private platform abstraction without exposing native
types. In every migration, preserve `SurfaceRecreated` semantics until all callers
and tests move atomically; do not leave two production entry owners active.

Before this ADR was accepted, rollback could have removed the proposal and its
index entry. It is now accepted and has dependent implementation, so rollback
requires reverting that implementation or recording a superseding decision;
accepted ADR history is not rewritten semantically.

## Constitution v2.0.0 compliance review

- **I — dependency direction**: Android remains an opt-in Program/private-backend
  integration. Engine does not depend on Framework or Projects, and Android adds
  no upward dependency.
- **II — approved foundation boundaries**: only private FoundationHost and
  ForgeBackend interpret The Forge/Android native values. Public contracts use
  engine-owned types and the architecture fixture rejects native-type leakage.
- **III — foundational Core**: Core receives no graphics, windowing, Android, or
  gameplay dependency.
- **IV — ADR governance**: owner approval changed this decision to `Accepted`
  before T004 and later implementation began.
- **V — ownership/lifetime**: the decision records Android ownership, a borrowed
  non-retained window value, bind/load/unload/clear destruction order, failure
  state, idempotent final shutdown, and one-thread affinity.
- **VI — proportional verification**: C++ state/adapter/host tests, negative
  prerequisite/package/device/lifecycle fixtures, architecture gates, build
  documentation, real APK compilation/inspection, and the Android-free Windows
  build/C++ matrix cover the implemented work. Physical-device evidence and the
  policy-blocked Windows executable-launch portion remain explicitly open rather
  than being inferred from fixtures or compilation.
- **VII — generated output**: authored inputs remain under source directories;
  CMake/Gradle projects, shaders, staging, native binaries, APKs, captures,
  sentinels, and logs are reproducible/ignored outputs. The deterministic gate
  cleans stale files, compares two material fingerprints, checks submodule
  cleanliness, and rejects generated/credential/native leakage outside approved
  roots.

No constitution exception or amendment is required by this decision.

## Revisit conditions

- The pinned foundation changes Android callback ordering, window-retention rules,
  Activity/JNI packaging, or native application entry.
- Android support expands beyond Debug/API 31/ARM64/Vulkan or gains Release/AAB,
  custom Activity behavior, Java-side services, VR, or another presentation API.
- EngineRuntime adopts a platform-owned window service or a multi-threaded render
  lifecycle.
- Windows moves away from ADR-0004's foundation host or full-reload semantics.
- Device evidence shows that unload-before-clear cannot release every native-
  window-dependent resource within the foundation callback interval.

## References

- [JetEngine Constitution](../../../.specify/memory/constitution.md)
- [ADR-0002: Isolate The Forge behind a backend](0002-isolate-the-forge-behind-a-backend.md)
- [ADR-0004: Use The Forge application host at a private Launcher boundary](0004-use-foundation-application-host.md)
- [Minimal Android Sandbox specification](../../../specs/002-android-build-support/spec.md)
- [Minimal Android Sandbox implementation plan](../../../specs/002-android-build-support/plan.md)
- [Android foundation host lifecycle contract](../../../specs/002-android-build-support/contracts/android-foundation-host-lifecycle.md)
- [ForgeBackend native surface-binding contract](../../../specs/002-android-build-support/contracts/forge-surface-binding.md)
- [Android build and package contract](../../../specs/002-android-build-support/contracts/android-build-package.md)
