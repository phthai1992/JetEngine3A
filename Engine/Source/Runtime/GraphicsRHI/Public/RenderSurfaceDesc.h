#pragma once

#include "GraphicsTypes.h"

#include <cstdint>

namespace JetEngine::GraphicsRHI {

// An engine-owned value describing one surface generation. It contains no native
// window, swapchain, image, or foundation pointer. Before LoadRenderSurface, the
// caller supplies width, height, and generation. On success, IGraphicsDevice also
// supplies colorFormat and imageCount.
struct RenderSurfaceDesc final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    GraphicsFormat colorFormat = GraphicsFormat::Unknown;
    std::uint32_t imageCount = 0;
    std::uint64_t generation = 0;

    [[nodiscard]] bool HasDrawableExtent() const noexcept { return width > 0 && height > 0; }
    [[nodiscard]] bool IsUsable() const noexcept {
        return HasDrawableExtent() && colorFormat != GraphicsFormat::Unknown && imageCount > 0 &&
               generation > 0;
    }
};

} // namespace JetEngine::GraphicsRHI
