# Platform

Scope: module contract (M3 implemented; Launcher Composition Root migration pending M6.1). Owner: Platform. Reviewed: 2026-11-20.

- Status: implemented (M3; Windows + Android NDK)
- Layer: L1 (Engine)
- Owns: OS window/surface lifecycle, native application loop, native input collection/normalization, read-only packaged byte-range IO, and platform logging
- Allowed dependencies: `Core`, `Application`
- Forbidden dependencies: L3 `Asset`, `RenderBackend`, `FilamentBackend`, `RenderCore`, `Renderer`, `ObjectRuntime`, `World`, `EngineRuntime`, Framework, and Projects

## Current implemented behavior

`Engine/Source/Runtime/Platform/` is an active compiled L1 static library registered in `Scripts/Build/JetEngineModules.psd1` alongside its headless `PlatformTests` suite. It implements the OS-neutral `Public/` contracts, pure Win32 implementation under `Private/Windows/`, standalone Android NDK implementation under `Private/Android/`, and shared bounded worker `Private/PlatformByteReadWorker.cpp` with zero `Asset`, graphics, or The Forge dependencies. During the M3–M5 staged transition authorized by [Constitution 5.0.0](../../../../.specify/memory/constitution.md), production `Launcher` retains transitional `FoundationHost` wiring until `LauncherApp.cpp` switches to `Platform` + `FilamentBackend` in M6.1.

## Accepted target contract (M3 / M6)

Under [Constitution 5.0.0](../../../../.specify/memory/constitution.md) and accepted [ADR-0029](../../../../Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md) (accepted `2026-11-20`), `Platform` activates at L1 (per [runtime layers](../../../../Docs/Architecture/09-runtime-layers.md)) using a Bridge/DIP split between pure engine `Public/` contracts and OS-private `Private/` backends:

### Module ownership and Bridge split

- **`Public/` (pure C++ / `Core` / `Application` only; zero OS or graphics headers)**:
  - `Public/PlatformWindowDesc.h`: OS-neutral window configuration (`PlatformWindowDesc`).
  - `Public/IPlatformWindow.h`: presentation window view exposing opaque borrowed `std::uintptr_t NativeWindowHandle()`, client extent, focus, and minimized state.
  - `Public/PlatformLifecyclePolicy.h`: `PlatformLifecyclePolicy` classifying `Application::ReloadReason` (preserving Android `SurfaceRecreated` survival across `TERM_WINDOW`/`INIT_WINDOW` and monotonic surface generation).
  - `Public/IPlatformApplication.h`: `IPlatformAppHooks` and `IPlatformApplication` host loop contracts.
  - `Public/PlatformPackagedBytes.h`: pure read-only packaged byte-range worker/reader primitives (`PlatformByteReadWorker`, `CreatePlatformPackagedByteSource`) using Core-only types; zero L3 `Asset` dependency.
  - `Public/PlatformLog.h`: bounded engine logging surface replacing `RAW_LOGF`.
  - `Public/PlatformInput.h`: bounded 256-event / 10-contact `NativeInputBuffer`, `OrderedInputAssembler`, `InputSampleAssembler`, and `InputFocusTracker`.
- **`Private/Windows/`**: pure Win32 window/pump (`WNDCLASSEXW`, `QueryPerformanceCounter`), RawInput physical keyboard (`RIDEV_` usage page `1` / usage `6`, `GetRegisteredRawInputDevices`, `WM_INPUT`, `SetWindowSubclass`/`DefSubclassProc`), read-only `CreateFileW`/`SetFilePointerEx`/`ReadFile` under `Cooked/` (path-traversal guarded), and `OutputDebugStringA`/`stderr` logging.
- **`Private/Android/`**: `android_main` + standalone NDK `android_native_app_glue` (`APP_CMD_*`), `AInputEvent` collection, `AAssetManager` read-only APK asset reading, and `__android_log_print` logging, packaged via `android.app.NativeActivity` and `libJetEngine.so` (retiring `ForgeBaseActivity.java` and `libForgeGame.so`).

All Win32 and Android NDK includes are strictly locked inside `Engine/Source/Runtime/Platform/Private/**`. L4 `Launcher` (`LauncherApp.cpp`) wires `Platform` with `FilamentBackend` and `EngineRuntime` and wraps `PlatformPackagedBytes` inside a thin private adapter implementing `Asset::IAssetByteSource` ([IAssetByteSource.h](../Asset/Public/IAssetByteSource.h)). Windows generation and `PlatformTests` remain completely isolated from Android SDK/NDK/JDK/Gradle/`adb` probes.

## Module errors

Window creation, surface binding, input acquisition (overflow, 11th contact, timestamp regression, or epoch exhaustion), and packaged byte-range reads return explicit `Core::RuntimeResult` / bounded loss states. Uncertified shutdown retains owners for retry; callbacks never tick gameplay directly.

## Module compatibility

Preserves single production entry semantics, Android `SurfaceRecreated` session/World preservation, bounded 256-event / 10-contact input epoch cancellation, and read-only packaged byte-range bounds established in [Input contract](../../../../Docs/Architecture/Contracts/input.md) and [ADR-0029](../../../../Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md). References to [Core](../Core/README.md) and [Application](../Application/README.md) remain downward L1 edges only.
