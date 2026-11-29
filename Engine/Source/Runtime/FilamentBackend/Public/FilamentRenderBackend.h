#pragma once

#include "IRenderBackend.h"

#include <cstdint>
#include <memory>

namespace JetEngine::FilamentBackend {

// Sole public entry point of FilamentBackend (Constitution II, ADR-0031).
// Production Windows and Android callers pass headlessNoop = false to create a
// Vulkan-only backend (filament::Engine::Backend::VULKAN). Headless module
// tests pass headlessNoop = true to create filament::Engine::Backend::NOOP.
// The returned IRenderBackend is owned by the caller and must outlive
// EngineRuntime and SceneRenderer.
[[nodiscard]] std::unique_ptr<RenderBackend::IRenderBackend> CreateFilamentRenderBackend(
    std::uint64_t deviceEpoch, bool headlessNoop = false);

} // namespace JetEngine::FilamentBackend
