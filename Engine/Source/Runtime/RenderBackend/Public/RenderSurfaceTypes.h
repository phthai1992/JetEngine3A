#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0031, 0034, 0039

#include <cstdint>

namespace JetEngine::RenderBackend {

inline constexpr std::uint32_t MakeShaderBackendTag(char a, char b, char c, char d) {
    return (static_cast<std::uint32_t>(a) << 0) |
           (static_cast<std::uint32_t>(b) << 8) |
           (static_cast<std::uint32_t>(c) << 16) |
           (static_cast<std::uint32_t>(d) << 24);
}

inline constexpr std::uint32_t kShaderBackendFilament = MakeShaderBackendTag('F', 'I', 'L', 'A');
inline constexpr std::uint32_t kShaderBackendSpirv    = MakeShaderBackendTag('S', 'P', 'V', '1');
inline constexpr std::uint32_t kShaderBackendDxil     = MakeShaderBackendTag('D', 'X', 'I', 'L');
inline constexpr std::uint32_t kShaderBackendNoop     = MakeShaderBackendTag('N', 'O', 'O', 'P');

enum class SurfaceFormat : std::uint8_t {
    Unknown,
    R8G8B8A8Unorm,
    B8G8R8A8Unorm,
    R8G8B8A8Srgb,
};

struct Color final {
    float red = 0.0F;
    float green = 0.0F;
    float blue = 0.0F;
    float alpha = 1.0F;
};

struct RenderSurfaceDesc final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    SurfaceFormat colorFormat = SurfaceFormat::Unknown;
    std::uint32_t imageCount = 0;
    std::uint64_t generation = 0;

    [[nodiscard]] bool HasDrawableExtent() const noexcept {
        return width > 0 && height > 0;
    }
    [[nodiscard]] bool IsUsable() const noexcept {
        return HasDrawableExtent() && colorFormat != SurfaceFormat::Unknown && imageCount > 0 &&
               generation > 0;
    }
};

struct RenderResourceStats final {
    std::uint64_t allocatedBytes = 0;
    std::uint64_t residentBytes = 0;
    std::uint64_t uploadingBytes = 0;
    std::uint64_t retiringBytes = 0;
    std::uint64_t reservedBytes = 0;
    std::uint64_t peakAllocatedBytes = 0;
    std::uint64_t peakRetiringBytes = 0;
    std::uint64_t uploadBytesThisFrame = 0;
    std::uint64_t cpuUploadCopyBytes = 0;
    std::uint64_t peakCpuUploadCopyBytes = 0;
    std::uint64_t cpuMappedStagingBytes = 0;
    std::uint64_t metadataBytes = 0;
    std::uint64_t submittedSerial = 0;
    std::uint64_t completedSerial = 0;
    std::uint32_t resources = 0;
    std::uint32_t pendingUploads = 0;
};

struct RenderCapabilities final {
    bool indexedDraws = false;
    bool texturesRGBA8 = false;
    bool samplers = false;
    bool materialTemplates = false;
    bool trackedUploads = false;
    std::uint32_t maxTextureDimension = 0;
    std::uint64_t maxUploadBytes = 0;
    std::uint32_t preferredShaderBackend = kShaderBackendFilament;
};

} // namespace JetEngine::RenderBackend
