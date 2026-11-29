# JetEngine Engineering & Governance Rules

Authoritative living governance distilled from **Constitution 5.0.0** (ratified 2026-08-02, last amended 2026-11-20). Complete 3.0.0/4.0.0/5.0.0 amendment audit tables are archived verbatim under git tag `archive/pre-streamline-filament-m6` (`.specify/memory/constitution.md`).

## Active Core Principles (Constitution 5.0.0)

### I. Dependencies Flow Toward the Engine
Compile-time dependencies MUST flow `Project -> Framework -> Engine` (downward L7 -> L0, with the sanctioned L4 `EngineRuntime -> L5 World` owner edge). Engine MUST NOT depend on Framework or Projects; Framework MUST NOT depend on Projects. Projects remain removable without modifying Engine or Framework.

### II. Strict Private Containment of Filament, Vulkan & Native OS/NDK
1. **Graphics (`FilamentBackend`)**: `Engine/Source/Runtime/FilamentBackend/Private/**` is the ONLY location allowed to include Google Filament or Vulkan headers (`<filament/*>`, `<backend/*>`, `<utils/*>`, `<math/*>`, `<vulkan/*>`). `FilamentBackend` depends only on `Core` and `RenderBackend`, exposing `CreateFilamentRenderBackend` in `Engine/Source/Runtime/FilamentBackend/Public/FilamentRenderBackend.h` (Vulkan on Windows/Android + headless `NOOP` for tests).
2. **Platform (`Platform`)**: `Engine/Source/Runtime/Platform/Private/**` is the ONLY location allowed to include native Win32 (`<Windows.h>`, RawInput, Win32 file I/O) or Android NDK (`<android_native_app_glue.h>`, `AInputEvent`, `AAssetManager`, `__android_log_print`) headers. `Platform` sits strictly at L1 depending only on `Core` and `Application`. L4 `Launcher` privately bridges `PlatformPackagedBytes` to `Asset::IAssetByteSource`.
3. **Zero public leaks & zero Forge**: Filament, Vulkan, Win32, Android NDK, and retired The Forge types/headers MUST NOT appear in any `Public/` header or general contract. `Engine/Foundation/TheForge`, `GraphicsRHI`, `ForgeBackend`, and `FoundationHost` are permanently retired.

### III. Core Remains Pure C++ STL-Only
`Core` (`Engine/Source/Runtime/Core/`) depends strictly on the C++17/20 standard library (zero external or JetEngine dependencies). `Engine/Source/Runtime/Core/Public/Math.h` owns `JetEngine::Math` directly (Right-Handed, column-major, `alignas(16)` 64-byte `Mat4`, OpenGL NDC `z in [-1, 1]`). Higher-level policy belongs in its owning module, never in `Core`.

### IV. Cross-Module Architecture Requires an ADR
Adding/removing/reversing a module dependency, moving ownership across modules, changing a public lifecycle/threading/persistent format, or introducing a new module requires a concise 1-page ADR in `Docs/Architecture/Decisions/` accepted before merge. Normal single-module or contract-preserving features use a 1–2 page Design Note in `Docs/Designs/` — no ADR required.

### V. Public Contracts State Ownership and Lifetime
Public contracts MUST define ownership, borrow invalidation, creation/destruction order, failure/shutdown recovery, and thread affinity. Cross-layer data uses handles, immutable descriptors, snapshots, or narrow interfaces. One module MUST NOT include another module's `Private/` files.

### VI. Proportional Verification & Honest Evidence
Every change MUST include automated tests and doc updates proportional to risk. Update `Docs/Architecture/CAPABILITY-MAP.md` when adding or changing capabilities. Never fabricate or relabel `Failed`, `Deferred`, or `Inconclusive` results.

### VII. Generated Output Is Never Source
`Build/`, `Binaries/`, `Intermediate/`, `DerivedData/`, `Saved/`, and `Captures/` are reproducible, disposable, and gitignored. Never commit or hand-edit generated output as source.

## Authority Order & Review Gate

1. **Authority order**: `RULES.md` (Constitution 5.0.0) -> accepted [ADRs](Decisions/README.md) -> [ARCHITECTURE.md](ARCHITECTURE.md) & [Contracts](Contracts/README.md) -> owning module `README.md`.
2. **ADR immutability**: Accepted ADRs are immutable historical records; changing an accepted decision requires a new superseding ADR.
3. **Mandatory review checks**: confirm DAG direction (`Scripts/Build/JetEngineModules.psd1`), Filament/Platform private containment, pure C++ `Core/Public/Math.h`, explicit lifetime/shutdown semantics, passing automated verification, and clean gitignored generated directories.
