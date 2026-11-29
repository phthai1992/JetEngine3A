# Launcher

Scope: implemented module contract. Owner: Launcher. Reviewed: 2026-11-29.

`Launcher` is the single production L4 Composition Root (`Private/LauncherApp.cpp`). It wires:
- L1 `Platform` (`IPlatformApplication`, `IPlatformWindow`, `PlatformPackagedBytes`, `PlatformLifecyclePolicy`, `PlatformInput`, `PlatformLog`)
- L3 `FilamentBackend` (`CreateFilamentRenderBackend(deviceEpoch, false)`)
- L4 `EngineRuntime` (`EngineRuntime` + `LauncherProjectBootstrap`)
- A thin private `CookedByteSourceAdapter` (`Private/CookedByteSourceAdapter.h`) adapting `Platform::PlatformByteReadWorker` to `Asset::IAssetByteSource` with zero asset identity, decode/import/cook, residency, gameplay, or GPU logic.

`Launcher` contains zero Win32, Android NDK, Filament, Vulkan, or The Forge headers. Bootstrap owns the application source across resets; `EngineRuntime` borrows it.

Debug opt-in controls exercise actual reload/reset/shutdown/capture; they are private diagnostics, not Runtime source IO. Export uses two 256-KiB blocks; loss counts make affected evidence Inconclusive.

Windows generation does not probe Android prerequisites.

Detailed behavior: [ADR-0029](../../../../Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md) and [maintained input contract](../../../../Docs/Architecture/Contracts/input.md).

## Module ownership

`Launcher` owns composition wiring, `CookedByteSourceAdapter`, `LauncherProjectBootstrap`, and bounded lifecycle/diagnostic export (`Lifecycle/entry-lifecycle.json`). OS windowing, native event loops, raw input, and packaged byte IO live in L1 `Platform`.

## Module contract

The single production entry is [LauncherApp.cpp](Private/LauncherApp.cpp) (`main` on Windows, `CreateLauncherPlatformHooks` invoked by `Platform/Private/Android/AndroidApplication.cpp`'s `android_main` on Android). The private byte-source bridge is [CookedByteSourceAdapter.h](Private/CookedByteSourceAdapter.h).

## Module errors

Input acquisition failure, IO admission pressure, and sink failure remain explicit. Lost required diagnostics make lifecycle evidence Inconclusive.

## Module compatibility

Preserves all diagnostic and automation channels across `Sandbox` and `ContentValidation` (`Legacy`, `PlayObjects`, `LevelStreaming`): `JetEngineResources`, `JetEngineLevelMemory`, `JetEngineLifecycle`, `JetEngineLifecycleAction`, `JetEngineP2Frame`, `JetEngineInput*`, `JETENGINE_COMPONENT_PROBE` / `debug.jetengine.component_probe`, `JETENGINE_MESH_MODEL_PROBE` / `debug.jetengine.mesh_model_probe`, and `IRenderDiagnostics::RequestScreenshot`.

Authority: [RULES.md](../../../../Docs/Architecture/RULES.md) (Constitution 5.0.0), [ADR-0029](../../../../Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md), [ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md), and [ADR-0028](../../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).
