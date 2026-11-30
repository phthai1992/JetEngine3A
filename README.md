# JetEngine

A native C++17/20 game engine targeting **Windows (x64)** and **Android (arm64-v8a)** with strict L0–L7 module layering, explicit ownership and lifetime contracts, pure C++ Right-Handed math (`OpenGL NDC z in [-1, 1]`), native Win32/Android NDK platform hosting, and a **Google Filament (Vulkan-only / headless NOOP)** render backend.

## Architecture Highlights

- **L0 Foundation**: Google Filament (`Vulkan` + headless `NOOP`, cached in `DerivedData`) and native Win32 / Android NDK (`android_native_app_glue`, `NativeActivity`, `libJetEngine.so`).
- **L1 Core & Platform**: pure C++ STL-only `Core` (`JetEngine::Math`, `RuntimeResult`), normalized input/time (`Application`), and strictly private OS/NDK/packaged-bytes bridge (`Platform`).
- **L2–L3 Runtime Services**: handle-based `ObjectRuntime`, versioned cooked `Asset` + `.mat`/`.filamat` material pipeline, ISP `RenderBackend`, private `FilamentBackend`, `RenderCore`, and `Renderer`.
- **L4–L7 Simulation & Gameplay**: `EngineRuntime` + `Launcher` Composition Root, slot-based `World` + extraction, checked `GameFramework`/`SceneFramework` (`PlayObject`, `PlayComponent`, `StaticMeshComponent`, `CameraComponent`, sectioned `JETMESH2` meshes, `.jetmodel` composition, Level streaming), and the canonical `Sandbox` game project (`Projects/Sandbox`, 4-cell build matrix: `Binaries/Win64/{Debug,Release}` and `Binaries/Android/arm64-v8a/{Debug,Release}/JetEngineSandbox.apk`).

## Quick Verification

```powershell
# Fast module inner loop (10–30s)
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Fast -Module FilamentBackend

# Full PR gate (Windows Debug + all C++ suites + architecture gates + live Vulkan smoke)
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier PR

# Release gate (PR + Windows Release + Android Debug APK + APK validation)
powershell -NoProfile -ExecutionPolicy Bypass -File Scripts/Verify.ps1 -Tier Release
```

## Getting Started

- **Agent rules & query CLI**: [AGENTS.md](AGENTS.md) (`Tools/Agent/je-query.py`)
- **Documentation index**: [Docs/README.md](Docs/README.md)
- **Architecture overview & rules**: [ARCHITECTURE.md](Docs/Architecture/ARCHITECTURE.md), [RULES.md](Docs/Architecture/RULES.md), [CAPABILITY-MAP.md](Docs/Architecture/CAPABILITY-MAP.md)
- **Build & test (Windows & Android)**: [Docs/Build/BUILD.md](Docs/Build/BUILD.md)
- **Content & gameplay authoring**: [Docs/Guides/authoring.md](Docs/Guides/authoring.md)

Generated outputs (`Build/`, `Binaries/`, `Intermediate/`, `DerivedData/`, `Saved/`, `Captures/`) are ignored and disposable. Historical pre-streamline specs and superseded Forge-era records remain permanently retrievable via git tag `archive/pre-streamline-filament-m6`.
