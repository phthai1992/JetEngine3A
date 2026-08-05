# Contract: ForgeBackend Native Surface Binding

## Purpose

This contract separates renderer/device lifetime from platform-window lifetime. It allows `JetEngineApp::Init()` to initialize the graphics device before Android has an `ANativeWindow`, then binds the current window only for a render-surface generation.

The contract is engine-owned and foundation-neutral at its public boundary. The Forge and platform-native conversions are private implementation details.

## Contract shape

The implementation MUST provide operations equivalent to:

```cpp
namespace JetEngine::Graphics::ForgeBackend
{
    std::unique_ptr<GraphicsRHI::IGraphicsDevice>
    CreateForgeGraphicsDevice();

    Core::RuntimeResult
    BindForgeApplicationWindow(
        GraphicsRHI::IGraphicsDevice& device,
        std::uintptr_t nativeWindow);

    Core::RuntimeResult
    ClearForgeApplicationWindow(
        GraphicsRHI::IGraphicsDevice& device);
}
```

Exact naming may be adjusted during implementation. The existing engine-owned `Core::RuntimeResult` and the following semantics MUST be retained.

## Type boundary

- The factory MUST NOT require a window.
- The binding input MUST be an engine-owned scalar such as `std::uintptr_t`; no `HWND`, `ANativeWindow*`, The Forge `WindowHandle`, or Vulkan type may appear in the public header.
- `GraphicsRHI::RenderSurfaceDesc` MUST remain unchanged and foundation-neutral.
- The operations MAY be public within the `ForgeBackend` module only because the private Launcher/FoundationHost consumes them. They are not general game/project APIs.
- Runtime type validation MUST confirm that the supplied `IGraphicsDevice` is the ForgeBackend implementation and return a named failure for any other backend.

## Device creation

`CreateForgeGraphicsDevice()` MUST:

1. construct a ForgeBackend graphics-device object without a presentation window;
2. leave native-window binding state `Unbound`;
3. return ownership through the existing engine interface.

The existing `IGraphicsDevice::Initialize()` call made by `EngineRuntime::Initialize()` MUST be valid while binding state is `Unbound`; it initializes foundation renderer/device services that do not require a swapchain and produces platform-appropriate diagnostics on failure. Neither construction nor initialization may create swapchain/render targets or read the global foundation window as a hidden substitute.

## Bind operation

### Preconditions

- The device exists and is initialized.
- The caller runs on the device/runtime owner thread.
- `nativeWindow != 0`.
- No render surface is loaded.
- Binding state is `Unbound`.
- The platform/foundation guarantees that the represented window is currently valid.

### Effects on success

- Copy `nativeWindow` into backend-private state.
- Set binding state to `Bound`.
- Do not acquire ownership of the native window.
- Do not create render-surface resources yet.

### Failure behavior

- A zero handle returns a named invalid-argument/window-unavailable result.
- A non-Forge device returns a named backend-mismatch result.
- A second bind while already bound returns an invalid-state result, even if the numeric value is equal.
- A bind while a surface is loaded returns an invalid-state result.
- Failure leaves prior binding/surface state unchanged.

## Render-surface load integration

`ForgeGraphicsDevice::LoadRenderSurface(...)` MUST require state `Bound` and MUST create the private foundation window descriptor as follows:

| Compile target | Foundation handle type | Private conversion |
|---|---|---|
| Windows | `WINDOW_HANDLE_TYPE_WIN32` | numeric value → `HWND` |
| Android | `WINDOW_HANDLE_TYPE_ANDROID` | numeric value → `ANativeWindow*` |

The Android conversion MAY also use activity/configuration values already owned by the allowed foundation Android layer if the pinned Renderer requires them, but those values MUST NOT be added to public JetEngine contracts.

On successful surface load, binding state becomes `SurfaceLoaded`. On failure, the backend MUST clean partial surface resources and remain in a state that can be safely unloaded/cleared according to the existing graphics result contract.

## Render-surface unload integration

`UnloadRenderSurface(...)` MUST destroy all swapchain, render-target, pipeline/cache, and other backend objects whose lifetime depends on the bound window before reporting success. On success, binding state changes from `SurfaceLoaded` to `Bound`.

The copied native-window value remains available only so `ClearForgeApplicationWindow()` can validate/order cleanup; it MUST NOT be used for rendering after unload begins.

## Clear operation

### Preconditions

- Caller is on the owner thread.
- No render surface is loaded and no partial surface object retains the native window.
- Binding state is `Bound`, or `Unbound` for an idempotent no-op policy.

### Effects on success

- Zero the copied native-window value.
- Set binding state to `Unbound`.
- Do not release/destroy the platform window itself.

### Failure behavior

- Clearing while a surface is loaded returns invalid state and does not zero the value.
- Backend mismatch or wrong-thread access returns a named failure.
- Repeated clear MAY be a success/no-op to support idempotent host cleanup.

## State model

```text
             Bind(valid)
    Unbound ─────────────→ Bound
       ▲                    │
       │                    │ LoadRenderSurface
       │ Clear              ▼
       └──────────────── SurfaceLoaded
                  UnloadRenderSurface │
                           Bound ◀─────┘
```

Forbidden shortcuts:

- `Unbound → SurfaceLoaded`
- `SurfaceLoaded → Unbound`
- replacing a bound window without `Unload` (if needed) followed by `Clear`

## Ownership

- Windows owns the `HWND`; Android/Foundation owns the `ANativeWindow`.
- ForgeBackend stores a borrowed value and MUST NOT close/destroy the underlying platform object.
- For this MVP ForgeBackend MUST NOT independently extend Android window lifetime with `ANativeWindow_acquire`; it relies on the foundation callback interval and strict unload-before-clear ordering.
- If a future foundation version requires retained acquisition, that is a contract/ADR revision with matched acquire/release tests, not an incidental implementation change.

## Threading

- Create, bind, surface load, surface unload, clear, and device destruction execute on the same runtime/graphics owner thread.
- Thread-validation failures are observable in Android Debug; thread validation and its diagnostics are compiled out of Android Release.
- No Java UI-thread entry calls these operations.

## Compatibility

- Windows must bind its current window immediately before its existing initial surface load, preserving visible behavior.
- Android binds only after `APP_CMD_INIT_WINDOW` causes `IApp::Load()`.
- Backend device initialization errors must name the selected renderer/platform; Android messages must not claim Win32/D3D12 requirements.
- No Android prerequisite or include may be required when compiling the Windows configuration.

## Required tests

1. Factory construction and the later device `Initialize()` succeed/fail without a window according to renderer initialization, not surface availability.
2. Load while unbound fails safely.
3. Bind with zero fails and preserves `Unbound`.
4. Valid bind → load → unload → clear succeeds in order.
5. Rebind/clear while loaded fails.
6. Repeated clear/final cleanup is harmless according to the chosen idempotent policy.
7. Public bind/clear with a non-Forge `IGraphicsDevice` returns backend mismatch and leaves the supplied device and binding state unchanged.
8. Bind/clear/load/unload from a non-owning thread fails validation and leaves binding/surface state unchanged.
9. Windows compile/test proves no Android type/header dependency.
10. Android compile proves `WINDOW_HANDLE_TYPE_ANDROID` and `ANativeWindow*` conversion is confined to private ForgeBackend code.
