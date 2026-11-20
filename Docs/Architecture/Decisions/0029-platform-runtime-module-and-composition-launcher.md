# 0029: Activate the Platform runtime module (Win32 and Android NDK) and narrow Launcher to Composition Root

- Status: Accepted
- Accepted: 2026-11-20 by the repository owner / task requester for all listed affected scopes
- Date: 2026-11-20
- Decision owners: Repository owner; Core, Application, Platform, EngineRuntime, Launcher, Asset, RenderBackend, FilamentBackend, Sandbox, ContentValidation, Windows/Android build, validation and architecture owners
- Scope: L1 `Platform` runtime module (Win32 and Android NDK window, app loop, native input, packaged read-only byte access, logging), `android.app.NativeActivity` / `libJetEngine.so` packaging entry, and narrowing `Launcher` to an L4 Composition Root
- Partially supersedes: ADR-0004, ADR-0005, ADR-0019, ADR-0020 — see exact scopes below
- Superseded by: none
- Acceptance prerequisite: Satisfied on 2026-11-20 by the accepted [Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md), authoritative in [Constitution 5.0.0](../../../.specify/memory/constitution.md). Implementation and Windows/Android Vulkan device evidence remain separate gates.

## Approval gate

The repository owner / task requester recorded explicit full-scope acceptance of this ADR alongside Constitution 5.0.0 and ADRs 0030–0032 on `2026-11-20`:

> Tôi chấp nhận đề xuất Constitution 5.0.0 và ADR-0029 đến ADR-0032 cho toàn bộ các phạm vi owner đã nêu; hãy chạy Pha 1B để đồng bộ toàn bộ tài liệu kiến trúc.

This acceptance authorizes the target contracts below; M3 `Platform` implementation, M6 `Launcher` / Android packaging migration, and Windows/Android Vulkan device evidence remain separate gates. Current source still implements predecessor `FoundationHost` behavior until M3/M6 land.

| Affected owner scope | Approver | Approval state | Evidence |
| --- | --- | --- | --- |
| `Platform` L1 module (`Public/`, `Private/Windows/`, `Private/Android/`) | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `Core` & `Application` L1 alignment | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `Launcher` Composition Root & `FoundationHost` retirement | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `EngineRuntime`, `Asset`, `RenderBackend`, `FilamentBackend` wiring | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| `Sandbox` & `ContentValidation` host integration | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |
| Windows & Android build, packaging (`NativeActivity` / `libJetEngine.so`), validation and architecture | Repository owner / task requester | Accepted 2026-11-20 | Explicit full-scope acceptance quoted above |

### Exact accepted partial supersessions

This accepted decision supersedes only the exact clauses listed below; unnamed clauses and accepted historical bodies remain unchanged:

- [ADR-0004](0004-use-foundation-application-host.md): supersedes The Forge `IApp` and `Engine/Source/Programs/Launcher/Private/FoundationHost/**` ownership, the `DEFINE_APPLICATION_MAIN` Windows entry macro, and The Forge's upstream Windows device-reset `Unload(RELOAD_TYPE_ALL) -> Exit -> Init -> Load` loop. Replaces them with Platform-owned Win32 window/event-loop implementation under `Engine/Source/Runtime/Platform/Private/Windows/` and the `Launcher` Composition Root entry in `Engine/Source/Programs/Launcher/Private/LauncherApp.cpp`. Preserves the single production entry point, the distinction between resize/render-target reload and session-ending shutdown/reset, game/World teardown before surface release, and explicit failure cleanup semantics.
- [ADR-0005](0005-foundation-android-host.md): supersedes `com.forge.unittest.ForgeBaseActivity` (`ForgeBaseActivity.java`), `libForgeGame.so` (`ForgeGame`), and FoundationHost's mediation of The Forge's Android `IApp`/`android_app` host loop. Replaces them with standard `android.app.NativeActivity` loading `libJetEngine.so` in `Scripts/Build/Android/Packaging/` and Platform-owned `android_main` + standalone NDK `android_native_app_glue` in `Engine/Source/Runtime/Platform/Private/Android/`. Preserves separating process/session lifetime from replaceable `ANativeWindow` lifetime, `Application::ReloadReason::SurfaceRecreated` survival across `APP_CMD_TERM_WINDOW` / `APP_CMD_INIT_WINDOW`, monotonic surface generation, non-retaining `std::uintptr_t` surface scalar handoff, and Android-free Windows build isolation.
- [ADR-0019](0019-use-private-native-input-adapters.md): supersedes FoundationHost containment (`Launcher/Private/FoundationHost/**`) and the `IApp`/`RUN_APPLICATION_MAIN`/`android_app` callback-chaining restrictions (`previousInput_`/`previousCommand_` forwarding). Moves Win32 `SetWindowSubclass` and Android `AInputEvent`/`APP_CMD_*` input collection directly into `Platform/Private/Windows/` and `Platform/Private/Android/` (with pure source-independent buffering/normalization in `Platform/Public/PlatformInput.h`), because `Platform` now owns the window and native-app glue loop directly. Preserves fixed 256-event / 10-contact bounds (`Application::kInputEventCapacity`, `Application::kInputContactCapacity`), monotonic input-epoch cancellation, focus/background/surface rebaseline, non-coalescing motion history, engine-issued contact activation keys, and the prohibition against ticking gameplay from native callbacks.
- [ADR-0020](0020-acquire-native-physical-keyboard-input.md): supersedes FoundationHost placement and The Forge's parallel mouse raw-input thread coexistence note. Moves exclusive Win32 physical keyboard RawInput registration (`RAWINPUTDEVICE` usage page `1` / usage `6`, `GetRegisteredRawInputDevices` conflict check with sentinel handling for null-target foreground owners, synchronous `GetRawInputData` on `WM_INPUT`, `KEYBOARD_OVERRUN_MAKE_CODE` overflow loss, `MakeCode`/`RI_KEY_E0`/`RI_KEY_BREAK` decoding, `RIDEV_REMOVE` teardown, and `DefSubclassProc` forwarding) directly into `Platform/Private/Windows/`. Preserves non-`RIDEV_NOLEGACY` exclusive registration, focus key-state reconciliation, and physical-scancode decoding.
- [09-runtime-layers.md](../09-runtime-layers.md) *(Platform deferral note)*: supersedes the historical deferral clause (`"Platform becomes a module only when a second consumer justifies it"`). Activating `Platform` at L1 is justified by replacing The Forge host across two independent OS backends (Win32 and Android NDK) and two production games (`Sandbox` and `ContentValidation`) plus `Launcher` and `PlatformTests`. The general two-implemented-consumer gate in [07-implementation-sequencing.md](../07-implementation-sequencing.md) remains binding for all other shared extractions.

*(Cross-ADR coordination: migration of read-only packaged byte IO from `FoundationHost`'s `Common_3/Utilities/Interfaces/IFileSystem.h` adapter to `Platform` + `Launcher` is shared with `ADR-0032` and the [Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md).)*

## Context

Under Constitution 4.0.0 and accepted ADRs 0004, 0005, 0016, 0019, and 0020, `Engine/Source/Programs/Launcher/Private/FoundationHost/**` holds all OS host adaptation on top of The Forge's `IApp`, `IOperatingSystem.h`, `IFileSystem.h`, `ILog.h`, `ForgeBaseActivity.java`, and upstream `android_native_app_glue`. Meanwhile [Engine/Source/Runtime/Platform/README.md](../../../Engine/Source/Runtime/Platform/README.md) remains a planned placeholder (`Status: planned`).

The migration from The Forge to Google Filament ([filament-migration-plan.md](../../Plans/filament-migration-plan.md), companion `ADR-0031`) removes The Forge completely. Google Filament is strictly a rendering library (`Backend::VULKAN` / `Backend::NOOP`), not an OS window manager, application event loop, input collector, packaged file-IO provider, or logging host.

Leaving OS window/loop/input/IO implementations inside `Launcher` would violate SRP (coupling composition wiring to Win32 and Android NDK implementation details), block module-level headless testing (`PlatformTests`), and prevent clean enforcement of Constitution II OS/NDK header containment. Conversely, placing OS primitives inside L3 `Asset` or L1 `Core` would violate dependency direction and Core's pure-C++ STL-only guarantee.

## Decision drivers

- Eliminate all dependency on The Forge (`IApp`, `IOperatingSystem.h`, `IFileSystem.h`, `ILog.h`, `ForgeBaseActivity.java`, `libForgeGame.so`, upstream `android_native_app_glue`) cleanly without patch shims.
- Enforce **Bridge + DIP** and **SRP**: isolate OS-neutral public contracts in `Engine/Source/Runtime/Platform/Public/` from OS-specific implementations in `Engine/Source/Runtime/Platform/Private/Windows/` and `Engine/Source/Runtime/Platform/Private/Android/`, and narrow `Launcher` strictly to an L4 Composition Root (`LauncherApp.cpp`).
- Keep `Platform` strictly at **L1**: `Platform` depends ONLY on `Core` and `Application` — **NO** dependency on L3 `Asset`, **NO** graphics/rendering (`RenderBackend`, `FilamentBackend`, Vulkan), and **NO** gameplay (`World`, `EngineRuntime`, Framework, Projects).
- Preserve all established lifecycle, input, packaged byte-read, and diagnostic/automation invariants (`SurfaceRecreated`, 256-event / 10-contact bounded input epochs, `CookedByteReadWorker` cancellation/budget bounds, and `JetEngineResources`, `JetEngineLevelMemory`, `JetEngineLifecycleAction`, `JetEngineP2Frame`, `JetEngineInput*` observability).
- Keep Windows generation, builds, and native tests completely independent of Android SDK/NDK/JDK/Gradle/`adb` tool probes.

## Considered options

1. **Rewrite OS window/loop/input/IO directly inside `Launcher/Private/FoundationHost/**` without The Forge.**
   Rejected: perpetuates SRP violation in `Launcher`, leaves `Engine/Source/Runtime/Platform/` unimplemented, and prevents independent `PlatformTests` and clean OS header containment at the Runtime L1 boundary.
2. **Allow L1 `Platform` to depend on L3 `Asset` (implementing `Asset::IAssetByteSource` directly inside `Platform`) or `RenderBackend`.**
   Rejected: reverses layer direction (`L1 -> L3`), violates Constitution I and [Platform/README.md](../../../Engine/Source/Runtime/Platform/README.md) (`Allowed dependencies: Core` extended only to `Application` at L1).
3. **Expose `HWND`, `ANativeWindow*`, or `android_app*` in `Platform/Public/` or `RenderSurfaceDesc`.**
   Rejected: leaks native OS types into general engine contracts, violating Constitution II and V.
4. **Activate L1 `Platform` (`Core` + `Application` dependencies only) with Bridge/DIP `Public/` vs `Private/{Windows,Android}/`, narrow `Launcher` to Composition Root (`LauncherApp.cpp`), and adapt `PlatformPackagedBytes` to `Asset::IAssetByteSource` in `Launcher`.**
   Selected.

## Decision

Choose **Option 4**. All specifications below describe **accepted target contracts** for Milestones M3 and M6; source implementation, build-manifest transitions, and Windows/Android Vulkan device evidence remain separate M3/M6 gates.

### D1 — Module placement, layers, and dependency direction

| Module | Layer | Path | Allowed dependencies | Forbidden dependencies |
| --- | --- | --- | --- | --- |
| `Core` | L1 | `Engine/Source/Runtime/Core/` | C++17/20 STL only (0 external deps) | Any runtime/OS/graphics/gameplay module |
| `Application` | L1 (header-only) | `Engine/Source/Runtime/Application/` | `Core` | OS/NDK, `Platform`, L2–L7 |
| `Platform` | L1 | `Engine/Source/Runtime/Platform/` | `Core`, `Application` | `Asset` (L3), `ObjectRuntime`, `RenderBackend`, `FilamentBackend`, `RenderCore`, `Renderer`, `World`, `EngineRuntime`, Framework, Projects, `Launcher` |
| `Launcher` | L4 Program (Composition Root) | `Engine/Source/Programs/Launcher/` | `Core`, `Application`, `Platform`, `ObjectRuntime`, `World`, `RenderBackend`, `EngineRuntime`, `FilamentBackend`, `Asset`, `Sandbox`, `ContentValidation` | `FoundationHost/**` (removed at M6.1), `GraphicsRHI` (removed), `ForgeBackend` (removed) |

*Note on `Platform` -> `Asset` separation*: `Platform/Public/PlatformPackagedBytes.h` exposes pure read-only packaged byte-range worker/reader primitives using **Core-only** value and result types (`Core::RuntimeResult`, `Core::RuntimeResultCode`, `Core::Owned`, `std::uint8_t`, `std::uint64_t`, `std::atomic_bool`). It has zero dependency on L3 `Asset`. L4 `Launcher` wraps `Platform::PlatformByteReadWorker` inside a thin private adapter implementing `Asset::IAssetByteSource` ([IAssetByteSource.h](../../../Engine/Source/Runtime/Asset/Public/IAssetByteSource.h)), preserving strict downward dependency direction (`Launcher -> Asset` and `Launcher -> Platform`, with zero `Platform -> Asset` edge).

### D2 — `Platform/Public/` Bridge contracts (M3.1)

`Engine/Source/Runtime/Platform/Public/` contains pure C++ / `Core` / `Application` headers only. Zero Win32, Android NDK, Vulkan, or Filament headers/types may appear anywhere in `Platform/Public/`:

1. `PlatformWindowDesc.h`: OS-neutral window configuration (`PlatformWindowDesc`: title, clientWidth, clientHeight, resizable, startFullscreen, mirroring [ApplicationLaunchDesc.h](../../../Engine/Source/Runtime/Application/Public/ApplicationLaunchDesc.h)).
2. `IPlatformWindow.h`: abstract presentation-window view exposing:
   - `[[nodiscard]] virtual std::uintptr_t NativeWindowHandle() const noexcept = 0;` (opaque borrowed scalar handle; `0` when unbound/unavailable, matching the non-owning scalar pattern established in ADR-0005),
   - `[[nodiscard]] virtual std::uint32_t ClientWidth() const noexcept = 0;`, `ClientHeight() const noexcept = 0;`,
   - `[[nodiscard]] virtual bool IsFocused() const noexcept = 0;`, `IsMinimized() const noexcept = 0;`, `HasDrawableExtent() const noexcept = 0;`.
3. `PlatformLifecyclePolicy.h`: moved from `FoundationHostLifecyclePolicy.h` into `namespace JetEngine::Platform` (`PlatformKind::Windows | Android`, `PlatformReloadKind::All | Resize | RenderTarget`, `PlatformLifecyclePolicy`). Preserves `CommitSessionInitialized(worldId, deferred)`, `ClassifyLoad`, `ClassifyUnload`, `CommitSurfaceLoaded`, `BeginSurfaceUnload`, `CommitFinalExit`, `ObserveWorldIdentity`, `CanDraw`, `HasEverLoadedSurface`, `FinalExitCommitted`, `SessionGeneration`, `SurfaceGeneration`, and `WorldId`. Keeps `Application::ReloadReason` ([ReloadReason.h](../../../Engine/Source/Runtime/Application/Public/ReloadReason.h)) semantics exact: Android `All` maps to `SurfaceRecreated` after first load; Windows `All` unload maps to `Shutdown`.
4. `IPlatformApplication.h`: defines `IPlatformAppHooks` (implemented by `Launcher`) and `IPlatformApplication` (implemented privately per OS):
   - `IPlatformAppHooks`: main-thread lifecycle callbacks `OnInitialize(IPlatformApplication&)`, `OnLoadSurface(Application::ReloadReason, const IPlatformWindow&)`, `OnUnloadSurface(Application::ReloadReason)`, `OnUpdate(float deltaSeconds)`, `OnDraw()`, `OnExit()`, plus focus/interruption notifications.
   - `IPlatformApplication`: host control surface `Run(IPlatformAppHooks&)`, `RequestSurfaceReload(PlatformReloadKind)` (for resize/rendertarget reload diagnostics), `RequestReset()` (Windows session reset path), `RequestQuit()`, `Window()`, `PollInput()`, `QueueInputRebaseline()`, `SetInputTrace(...)`, `IsInputClosed()`, `LastNativeInputSequence()`, `InputLossCount()`.
5. `PlatformPackagedBytes.h`: pure read-only packaged byte-range primitives using Core-only types, migrated from `CookedByteReadWorker.h`:
   - `PlatformByteSourceLimits` (`maxRequests = 128`, `maxChunkBytes = 1 MiB`, `maxReservedChunkBytes = 8 MiB`, `maxCpuAllocationBytes = 256 MiB` defaults; `Launcher` tightens Android limits to `64`, `4 MiB`, `96 MiB` exactly as before),
   - `PlatformByteSourceStats`, `PlatformByteReadDesc` (portable relative path, 64-bit offset, 32-bit byte count, session generation), `PlatformByteReadState` (`Pending`, `Ready`, `Failed`, `Cancelled`), `PlatformByteReadTicket` (generation-checked), `PlatformByteReadCompletion` (borrows 64-byte-aligned block bytes until `Release`),
   - `PlatformByteReadWorker` (single bounded worker thread, owner-thread `BeginRead`/`Poll`/`Cancel`/`Release`/`Stats`/`StopAndJoin`/`Restart`, rejecting non-portable/traversal paths and overflow before allocation),
   - `CreatePlatformPackagedByteSource(PlatformByteSourceLimits limits, void* platformContext = nullptr)` factory implemented privately by Win32 and Android NDK backends.
6. `PlatformLog.h`: engine-owned bounded logging interface (`PlatformLogLevel::Info | Warning | Error`, `PlatformLogWrite` / `JET_PLATFORM_LOGF`), replacing The Forge's `RAW_LOGF` (`ILog.h`) across `Platform` and `Launcher`.
7. `PlatformInput.h`: consolidates the pure source-independent input transport and normalizer classes migrated from `FoundationHost` (`DeviceInputEvent`, `DeviceContactBaseline`, `DeviceEventBatch`, `InputAssemblyLimits`, `NativeInputBuffer`, `OrderedInputAssembler`, `InputSampleAssembler`, `InputFocusTracker`) using [InputEvents.h](../../../Engine/Source/Runtime/Application/Public/InputEvents.h) and [InputSnapshot.h](../../../Engine/Source/Runtime/Application/Public/InputSnapshot.h).

### D3 — Win32 native implementation (`Platform/Private/Windows/`, M3.2)

All Win32 SDK includes (`<Windows.h>`, `<commctrl.h>`, `<windowsx.h>`) are strictly confined to `Engine/Source/Runtime/Platform/Private/Windows/**`:

- `Win32Window.h/.cpp`: `WNDCLASSEXW` registration, `CreateWindowExW` / `DestroyWindow`, `GetClientRect` extent tracking, `SIZE_MINIMIZED` vs drawable extent checks, `NativeWindowHandle()` returning `reinterpret_cast<std::uintptr_t>(hwnd)`.
- `Win32Application.h/.cpp`: owns the Win32 `PeekMessageW` / `TranslateMessage` / `DispatchMessageW` message pump, `QueryPerformanceCounter` / `QueryPerformanceFrequency` monotonic delta timing, `WM_SIZE` (distinguishing minimize vs restore vs live resize), `WM_ACTIVATEAPP` / `WM_SETFOCUS` / `WM_KILLFOCUS`, `WM_CLOSE` / `WM_DESTROY`, and executes `IPlatformAppHooks` on the window owner thread.
- `Win32NativeInput.h/.cpp`: direct migration of the Win32 branch of `NativeInputAdapter.cpp` — attaches `SetWindowSubclass` on the window's owner thread, registers exclusive foreground keyboard RawInput (`RAWINPUTDEVICE{1, 6, 0, hwnd}`) after checking `GetRegisteredRawInputDevices` (refusing conflict if another owner, including null-target sentinel, holds usage page `1` / usage `6`), processes `WM_INPUT` synchronously via `GetRawInputData` (`KEYBOARD_OVERRUN_MAKE_CODE` -> `Lose()`, MakeCode + `RI_KEY_E0` + `RI_KEY_BREAK` -> `Button`), handles `WM_MOUSEMOVE` / `WM_L/R/MBUTTON*` / `WM_MOUSEWHEEL` + `SetCapture`/`ReleaseCapture`/`WM_CAPTURECHANGED`, reconciles held keys and client pointer on focus via `MapVirtualKeyExW` + `GetAsyncKeyState`, forwards every message through `DefSubclassProc`, and removes keyboard RawInput (`RIDEV_REMOVE`) + subclass on `WM_NCDESTROY` and `Shutdown()`.
- `Win32PackagedByteSource.cpp`: pure Win32 read-only range reader opening packaged files under the executable's `Cooked/` root using `CreateFileW` (`GENERIC_READ`, `FILE_SHARE_READ`, `OPEN_EXISTING`), `GetFileSizeEx`, `SetFilePointerEx`, and bounded-chunk `ReadFile` (`64 KiB` slices with atomic `cancelled` checks). Enforces portable relative path validation and rejects `..`, drive/UNC prefixes, or symlinks/escapes outside `Cooked/`. Zero write operations, zero `IFileSystem.h`.
- `Win32Log.cpp`: implements `PlatformLog.h` via `OutputDebugStringA` and `stderr`.

### D4 — Android NDK native implementation (`Platform/Private/Android/`, M3.3) & packaging

All Android NDK includes (`<android_native_app_glue.h>`, `<android/input.h>`, `<android/keycodes.h>`, `<android/asset_manager.h>`, `<android/log.h>`, `<android/native_window.h>`, `<sys/system_properties.h>`) are strictly confined to `Engine/Source/Runtime/Platform/Private/Android/**`:

- `AndroidApplication.h/.cpp`: owns `android_main(struct android_app* app)` and compiles standalone NDK `android_native_app_glue` directly from the configured Android NDK (`ExpectedNdkRevision` per `ADR-0032`), replacing The Forge's bundled `android_native_app_glue.c` and `ForgeBaseActivity.java`. Runs the single native `ALooper_pollOnce` / `android_poll_source::process` event loop on the native app thread and maps `onAppCmd`:
  - `APP_CMD_INIT_WINDOW`: wraps `app->window` in `IPlatformWindow` (`reinterpret_cast<std::uintptr_t>(app->window)` without retaining extra `ANativeWindow_acquire` ownership beyond the glue callback interval) and invokes `OnLoadSurface(InitialLoad | SurfaceRecreated)` when `ANativeWindow_getWidth`/`Height` are non-zero.
  - `APP_CMD_TERM_WINDOW`: interrupts input (`QueueInterruption` + rebaseline) and synchronously runs `OnUnloadSurface(SurfaceRecreated)` before returning from `APP_CMD_TERM_WINDOW`, keeping session, `EngineRuntime`, `World`, and game state alive.
  - `APP_CMD_WINDOW_RESIZED` / `APP_CMD_CONTENT_RECT_CHANGED`: discards stale input timestamps (`DiscardSourceBefore`), refreshes window extent, and dispatches `Resize` reload when dimensions change.
  - `APP_CMD_PAUSE` / `APP_CMD_RESUME` / `APP_CMD_GAINED_FOCUS` / `APP_CMD_LOST_FOCUS`: updates focus/active gating and input rebaseline without destroying runtime state or ticking gameplay from callbacks.
  - `APP_CMD_DESTROY`: drives idempotent `OnExit()`, detaches input, and drains `PlatformByteReadWorker` before returning from `android_main`.
- `AndroidNativeInput.h/.cpp`: direct migration of the Android `AInputEvent` collection from `NativeInputAdapter.cpp` attached directly to `app->onInputEvent` and `app->onAppCmd` (no upstream `IApp` callback-chaining required because `Platform` owns `android_app`). Preserves `AINPUT_EVENT_TYPE_KEY` (`AKEYCODE_*`), `AINPUT_EVENT_TYPE_MOTION` (oldest-first `AMotionEvent_getHistorySize` samples, native pointer ID -> engine activation key mapping, 10-contact ceiling -> `buffer_.Lose()`, `AMOTION_EVENT_ACTION_CANCEL`, and mouse button/scroll handling).
- `AndroidPackagedByteSource.cpp`: reads uncompressed/stored entries under `Cooked/` inside APK `assets/` using `AAssetManager_open(mgr, path, AASSET_MODE_RANDOM)`, `AAsset_getLength64`, `AAsset_seek64`, `AAsset_read` (bounded `64 KiB` chunks with cancellation checks), and `AAsset_close`. Passes `app->activity->assetManager` via opaque context when `Launcher` initializes the Android packaged byte worker. Zero writable extraction, zero Java/JNI game calls.
- `AndroidLog.cpp`: implements `PlatformLog.h` via `__android_log_print` (`ANDROID_LOG_INFO` / `ANDROID_LOG_ERROR`), preserving greppable `JetEngineLifecycle`, `JetEngineMarker`, `JetEngineGameDiagnostic`, `JetEngineResources`, `JetEngineLevelMemory`, `JetEngineP2Frame`, and `JetEngineInput*` logcat tags.
- *Android packaging (`Scripts/Build/Android/Packaging/`)*: `AndroidManifest.xml` and `build.gradle` drop `com.forge.unittest.ForgeBaseActivity` and `libForgeGame.so`, switching to standard `android.app.NativeActivity` (`android:hasCode="false"`, metadata `android.app.lib_name` = `"JetEngine"`) loading `libJetEngine.so` (built for `arm64-v8a`, Vulkan `minSdkVersion 31` / `targetSdkVersion 31`, `aaptOptions { noCompress ... }` including `.filamat` and cooked binary extensions). Windows generation and builds remain 100% isolated from Android tool probes.

### D5 — Narrowing `Launcher` to Composition Root (`LauncherApp.cpp`, M6.1)

At Milestone M6.1, `Engine/Source/Programs/Launcher/Private/FoundationHost/**` is deleted and replaced by a single composition-root implementation in `Engine/Source/Programs/Launcher/Private/LauncherApp.cpp` (preserving `LauncherProjectBootstrap.h/.cpp`, `FrameTimingProbe.h`, and `AutomationOptions.h` relocated cleanly into `Launcher/Private/`):

1. **Single production entry**:
   - On Windows, `LauncherApp.cpp` provides the sole production Windows entry (`WinMain` / `wWinMain` or `main`), constructs `Platform::CreateWin32Application(...)`, and runs `LauncherHooks`.
   - On Android, `Platform/Private/Android/AndroidApplication.cpp` provides `android_main` (inside `libJetEngine.so`) and invokes the single registered `Launcher` composition hook factory (`CreateLauncherPlatformHooks(...)`) without introducing a second production application or game selection path.
   - `DEFINE_APPLICATION_MAIN` is retired cleanly.
2. **Composition wiring**:
   - Initializes `LauncherProjectBootstrap` (`applicationSource` outlives sessions and resets).
   - Creates `Platform::CreatePlatformPackagedByteSource(...)` wrapped by a thin private `Launcher::Private::CookedByteSourceAdapter final : public Asset::IAssetByteSource`, verifies 64-byte readiness on `Cooked/manifest.json`.
   - Creates `FilamentBackend::CreateFilamentRenderBackend(nextSessionGeneration)` (`Engine/Source/Runtime/FilamentBackend/Public/FilamentRenderBackend.h`, Vulkan-only in production).
   - Creates `EngineRuntime::EngineRuntime` injected with `*renderBackend`, `*bootstrap_.applicationSource` (or `gameFactory`), `&byteSourceAdapter`, `bootstrap_.content`, `contentLimits`, and `DiagnosticObserver`.
   - Implements `IPlatformAppHooks` for `OnLoadSurface` (`RenderSurfaceDesc{width, height, nativeWindowHandle, generation}`), `OnUnloadSurface`, `OnUpdate` (`InputSampleAssembler` + `EngineRuntime::Tick`), `OnDraw` (`EngineRuntime::RenderFrame`), and `OnExit`.
3. **Preserved automation and diagnostic hooks**:
   - Retains all existing automation and diagnostic channels and exact emitted marker schemas: `JetEngineResources` (every 120 frames, querying `IRenderDiagnostics::QueryResourceStats`), `JetEngineLevelMemory`, `JetEngineLifecycle` (schema-1 JSON + `Lifecycle/entry-lifecycle.json` atomic export via `DiagnosticReportBuffer`), `JetEngineLifecycleAction` (`world:`, `surface:`, `reset:`, `quit:`, `capture:` via `IRenderDiagnostics::RequestScreenshot`), `JetEngineP2Frame`, `JetEngineInput*` (`JetEngineInputSource`, `JetEngineInputReady`, `JetEngineInputFrame`, `JetEngineInputConsumer`), `JetEngineGameDiagnostic`, and `JetEngineMarker`.
   - *Device/session reset hook (`reset:` / `InjectDeviceReset`)*: instead of calling The Forge's `requestReset`, `Launcher` executes an explicit deterministic session tear-down and fresh creation cycle (`UnloadRenderSurface(Shutdown)` -> `FinalizeShutdown` -> destroy `EngineRuntime` and `IRenderBackend` -> recreate `CreateFilamentRenderBackend` and `EngineRuntime::Initialize` + `LoadRenderSurface` with incremented `sessionGeneration_`), retaining `bootstrap_` and `AutomationRunState` across the cycle.

### D6 — Ownership, lifetime, failure cleanup, and thread affinity

| Resource / state | Single owner | Lifetime & borrowing rule |
| --- | --- | --- |
| `LauncherProjectBootstrap` / `IGameInstanceSource` | `LauncherApp` | Process/application lifetime; outlives all `EngineRuntime` sessions and resets. |
| `IPlatformApplication` & `IPlatformWindow` | `Platform` (`LauncherApp` root) | Process/entry lifetime; `NativeWindowHandle()` is a non-owning `std::uintptr_t` scalar valid only while surface-bound (`APP_CMD_INIT_WINDOW` until `APP_CMD_TERM_WINDOW` completion on Android; window open until `WM_NCDESTROY` on Windows). |
| `PlatformByteReadWorker` & `CookedByteSourceAdapter` | `LauncherApp` | Outlives `EngineRuntime` sessions; `StopAndJoin()` cancels and joins worker before adapter/platform destruction. `ByteView` spans borrow worker block storage until `Release(ticket)`. |
| `IRenderBackend` (`FilamentBackend`) | `LauncherApp` | Session lifetime; created without swapchain, outlives zero or more surface generations, destroyed only after `EngineRuntime` teardown completes. |
| `EngineRuntime`, `World`, active `PlayGame` | `LauncherApp` | Session lifetime; survives `Resize`, `RenderTargetChange`, and `SurfaceRecreated`; destroyed before `IRenderBackend` and `PlatformByteReadWorker::StopAndJoin()`. |
| Native input buffers & `InputSampleAssembler` | `Platform` (`Win32`/`Android` private) + `LauncherApp` | Outlives surface recreation and session resets (preserving monotonic sequence/activation counters across resets while detaching/reattaching OS hooks cleanly). |

**Dependency-safe shutdown order**:
1. Detach OS input (`Win32NativeInput` / `AndroidNativeInput` shutdown) and close input assembler epoch.
2. If surface is drawable, `EngineRuntime::BeginShutdown()` and `UnloadRenderSurface(Shutdown)` (destroying swapchain/surface state while `NativeWindowHandle()` is still valid).
3. `EngineRuntime::FinalizeShutdown()`. If `Session() != SessionState::Terminated` (unsafe cleanup), retain `runtime_`, `renderBackend_`, and `byteWorker_` for retry without dangling destruction.
4. Destroy `EngineRuntime`, stop and join `PlatformByteReadWorker` (`StopAndJoin()`), destroy `IRenderBackend`, write final lifecycle report, and exit `IPlatformApplication`.

**Thread affinity**:
- `IPlatformApplication` loop, `Win32Window`/`Win32NativeInput`, `AndroidApplication`/`AndroidNativeInput`, `IPlatformAppHooks`, `BeginRead`/`Poll`/`Cancel`/`Release`, and `EngineRuntime` execute strictly on the native application main/owner thread.
- `PlatformByteReadWorker` spawns one private worker thread confined strictly to request-local read-only Win32 `HANDLE` or Android `AAsset*` operations and `std::atomic_bool` cancellation flags; it never touches OS UI, `IPlatformWindow`, Filament, `EngineRuntime`, or gameplay.

**Failure cleanup**:
- Mirrors ADR-0005 / ADR-0019 guarantees: failed `Initialize` or `LoadRenderSurface` unwinds only completed stages, clears surface binding, finalizes runtime once idempotently, and never draws against an unbound/partial surface. Input overflow, 11th contact, timestamp regression, or counter exhaustion sets `lost = true` / closes the input epoch and emits synthetic `ButtonUp`/`ContactCancel` transitions on the next `Input` phase without ticking gameplay from native callbacks.

## Consequences

### Positive

- Removes The Forge `IApp`, `IOperatingSystem.h`, `IFileSystem.h`, `ILog.h`, `ForgeBaseActivity.java`, and `android_native_app_glue` completely at M6.
- Establishes clean SRP and DIP: OS/NDK details live strictly inside `Platform/Private/{Windows,Android}/`, `Launcher` becomes a small auditable Composition Root, and `Platform` stays strictly L1 (`Core` + `Application` only).
- Enables standalone unit testing of lifecycle classification, input assembly/buffering, and packaged byte-range reads in `PlatformTests` without any graphics device or Filament dependency.
- Standardizes Android packaging onto upstream `android.app.NativeActivity` + `libJetEngine.so` with zero custom Java/Kotlin engine code.

### Negative

- Introduces a new L1 compiled module (`Platform`) in `JetEngineModules.psd1` and requires updating Windows/Android build generators and boundary checks (`verify-foundation-boundary.ps1` in M6.3).
- `LauncherApp.cpp` must implement an explicit session tear-down/recreate loop for the Windows `reset:` / `InjectDeviceReset` diagnostic action that The Forge's `requestReset` previously drove.
- Updating Android NDK (`r26d` / `r27+` per `ADR-0032`) and removing `ForgeBaseActivity.java` requires fresh Android APK and physical-device `APP_CMD_TERM_WINDOW` / `INIT_WINDOW` lifecycle verification at M6.

## Validation

- **`PlatformTests` (M3.4 — Windows & Android native executables)**:
  - Migrate and expand `PlatformLifecyclePolicyTests.cpp`, `CookedByteReadWorkerTests.cpp`, `InputSampleAssemblerTests.cpp`, `NativeInputBufferTests.cpp`, `NativeInputAdapterTests.cpp`, and add `PackagedByteSourceTests.cpp` (testing Win32 `CreateFileW`/`ReadFile` range reads, path-traversal rejection, short/EOF checks, atomic cancellation, and Android `AAssetManager` parity).
- **Architecture & boundary gates (M6.3)**:
  - Negative compile/source fixtures in `verify-foundation-boundary.ps1` prove Win32/Android NDK includes are rejected outside `Platform/Private/**`, `Platform` declares zero dependency on `Asset` / `RenderBackend` / `FilamentBackend` / `World` / `EngineRuntime`, `Launcher` contains zero direct OS/NDK/The Forge calls, and exactly one Windows entry (`LauncherApp.cpp`) + one Android `android_main` (`Platform/Private/Android/AndroidApplication.cpp`) exist.
  - Windows generation and `PlatformTests` / `Run-Validation` pass in an Android-isolated child environment without JDK/SDK/NDK/Gradle/`adb` probes.
- **Production integration & device matrix (M6)**:
  - `entry-lifecycle-smoke.ps1`, `render-surface-reload.ps1`, `gpu-production-windows.ps1`, `mesh-model-production-windows.ps1`, and `p1-resource-profile.ps1` pass on Win64 Vulkan across `Sandbox` and `ContentValidation`.
  - Android APK inspection verifies `android.app.NativeActivity`, `arm64-v8a` `libJetEngine.so`, absence of `ForgeBaseActivity` / `libForgeGame.so`, and packaged `.filamat`/cooked assets; device validation confirms `SurfaceRecreated` survival across real `APP_CMD_TERM_WINDOW` -> `APP_CMD_INIT_WINDOW` and multi-touch/key input parity.

## Migration or removal strategy

1. **M1 (Phase 1A/1B — Accepted `2026-11-20`)**: Record acceptance of [Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md) and ADRs `0029`–`0032`; synchronize maintained architecture docs and [Platform/README.md](../../../Engine/Source/Runtime/Platform/README.md) (distinguishing accepted target contracts from current pre-M3/M6 implemented code).
2. **M3**: Implement `Platform/Public/`, `Platform/Private/Windows/`, `Platform/Private/Android/`, and `PlatformTests` alongside updated `Scripts/Build/Android/Packaging/` preparation, while `FoundationHost/**` stays temporarily active for Windows/Android builds until M5/M6.
3. **M6.1–M6.3**: Introduce `Launcher/Private/LauncherApp.cpp` wiring `Platform` + `FilamentBackend` + `EngineRuntime` + `CookedByteSourceAdapter`; delete `Engine/Source/Programs/Launcher/Private/FoundationHost/**`; remove `ForgeBaseActivity.java`/`libForgeGame.so`; update `JetEngineModules.psd1`, platform build generators, and `verify-foundation-boundary.ps1`.
4. **Rollback**: Before M6.1 lands, rollback simply removes `Platform` source/target entries while leaving `FoundationHost` untouched. Once M6.1–M6.2 removes `FoundationHost` and The Forge, rollback requires reverting the M3–M6 migration commits and recording a successor ADR rather than rewriting accepted ADR history.

## Revisit conditions

- Adding new desktop or console OS targets (Linux/X11/Wayland, macOS/Cocoa) requiring new `Platform/Private/<OS>/` backends.
- Requiring multiple simultaneous windows/swapchains, worker-thread rendering, or multi-threaded input polling.
- Introducing writable user save-data/preferences IO (which would need its own checked contract distinct from read-only `PlatformPackagedBytes`).
- Requiring custom Java/Kotlin Android platform features (e.g., Play Asset Delivery, Google Play Billing, or custom soft-keyboard/IME composition) that exceed pure `android.app.NativeActivity`.

## References

- [Constitution](../../../.specify/memory/constitution.md) and [Constitution 5.0.0 amendment](../../../.specify/memory/proposals/0002-filament-platform-core-math.md)
- [Filament Migration Plan](../../Plans/filament-migration-plan.md)
- [ADR index](README.md), [ADR-0004](0004-use-foundation-application-host.md), [ADR-0005](0005-foundation-android-host.md), [ADR-0014](0014-normalize-input-events-for-pc-and-android.md), [ADR-0016](0016-versioned-cooked-assets-and-async-residency.md), [ADR-0019](0019-use-private-native-input-adapters.md), [ADR-0020](0020-acquire-native-physical-keyboard-input.md), [ADR-0023](0023-bound-diagnostic-retention-and-export.md)
- [Runtime layers](../09-runtime-layers.md), [Module map](../02-module-map.md), [Dependency rules](../03-dependency-rules.md), [Runtime lifecycle](../04-runtime-lifecycle.md), [Implementation sequencing](../07-implementation-sequencing.md)
- [Input contract](../Contracts/input.md), [Validation guide](../../Validation/README.md)
- [Platform README](../../../Engine/Source/Runtime/Platform/README.md), [Application launch](../../../Engine/Source/Runtime/Application/Public/ApplicationLaunchDesc.h), [ReloadReason](../../../Engine/Source/Runtime/Application/Public/ReloadReason.h), [InputEvents](../../../Engine/Source/Runtime/Application/Public/InputEvents.h), [InputSnapshot](../../../Engine/Source/Runtime/Application/Public/InputSnapshot.h), [IAssetByteSource](../../../Engine/Source/Runtime/Asset/Public/IAssetByteSource.h)
