# ForgeBackend

- Status: implemented D3D12 path; Android Vulkan surface binding approved
- Layer: Engine
- Owns: private translation between GraphicsRHI contracts and The Forge
- Allowed dependencies: `Core`, `GraphicsRHI`, `Engine/Foundation/TheForge`
- Forbidden dependencies: Framework and Projects

This is the graphics module permitted to include The Forge headers directly. No
The Forge type may appear in its public contract. `ForgeGraphicsDevice` owns the
renderer, queue, swapchain and frame submission; `ForgeCommandList` translates
engine commands; `ForgeResourceRegistry` keeps opaque, generation-checked handles.
Screenshot capture is an Automation-only compile path and is absent from Release.

The device is created and initialized without a presentation window. The private
Launcher host later calls the ForgeBackend module-level bind/clear adapter using a
copied `std::uintptr_t`; the public module header never exposes `HWND`,
`ANativeWindow`, foundation `WindowHandle`, or Vulkan types. ForgeBackend validates
that the supplied `IGraphicsDevice` is its own implementation.

Binding follows `Unbound -> Bound -> SurfaceLoaded -> Bound -> Unbound`. The
platform owns the window; ForgeBackend borrows it without acquiring or destroying
it. Swapchain and every window-dependent resource must be removed before clear.
Zero/double bind, load while unbound, bind/clear while loaded, backend mismatch,
and wrong-thread calls fail without changing committed state. Repeated clear while
already unbound is an idempotent cleanup no-op.

Create, initialize, bind, load, frame work, unload, clear, and destruction are
affine to the same runtime/graphics owner thread in validation builds. Windows
converts the scalar to `HWND`; Android converts it to `ANativeWindow*`, only in
`Private/ForgeGraphicsDevice.cpp` under platform compile guards.
