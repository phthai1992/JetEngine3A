# Foundation

Scope: area navigation. Owner: repository maintainer. Reviewed: 2026-11-29.

Google Filament is the pinned L0 graphics foundation, specified in [Revisions/filament.psd1](Revisions/filament.psd1) and built once per `<CacheKey>` into disposable, git-ignored `DerivedData/Foundation/Filament/<CacheKey>/` via `Scripts/Build/BuildFilamentFoundation.ps1`.

Direct Filament and Vulkan headers (`<filament/...>`, `<backend/...>`, `<utils/...>`, `<math/...>`, `<vulkan/...>`) are strictly confined to `Engine/Source/Runtime/FilamentBackend/Private/**`. Native Win32 and Android NDK headers are strictly confined to `Engine/Source/Runtime/Platform/Private/**`. `Engine/Source/Runtime/Core/Public/Math.h` owns pure C++ `JetEngine::Math` with zero external dependencies.

Legacy The Forge (`Engine/Foundation/TheForge`), `GraphicsRHI`, `ForgeBackend`, and `FoundationHost` have been completely removed per [RULES.md](../../Docs/Architecture/RULES.md) (Constitution 5.0.0) and [ADR-0029](../../Docs/Architecture/Decisions/0029-platform-runtime-module-and-composition-launcher.md)–[ADR-0032](../../Docs/Architecture/Decisions/0032-filament-material-pipeline-and-derived-build-cache.md).

Read the [documentation index](../../Docs/README.md) for contracts, build, and validation commands.
