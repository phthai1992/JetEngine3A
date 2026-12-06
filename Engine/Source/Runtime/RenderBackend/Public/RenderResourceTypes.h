#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0031, 0034, 0039

#include "RenderHandle.h"
#include "RenderSurfaceTypes.h"
#include "Core/Public/Math.h"
#include <array>
#include <cstddef>
#include <cmath>

namespace JetEngine::RenderBackend {

inline constexpr std::uint32_t kMaxMeshSections = 32;
inline constexpr std::uint32_t kMaxTextureMips = 16;

struct MeshSectionRange final {
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t slotIndex = 0;
};

struct MeshUploadDesc final {
    const void* vertexData = nullptr;
    std::size_t vertexBytes = 0;
    std::uint32_t vertexStride = 32;
    std::uint32_t vertexCount = 0;

    const void* indexData = nullptr;
    std::size_t indexBytes = 0;
    std::uint32_t indexStride = 2;
    std::uint32_t indexCount = 0;

    const MeshSectionRange* sections = nullptr;
    std::uint32_t sectionCount = 0;

    std::array<float, 3> boundsMin{0.0F, 0.0F, 0.0F};
    std::array<float, 3> boundsMax{0.0F, 0.0F, 0.0F};

    [[nodiscard]] bool IsValid() const noexcept {
        if (!vertexData || !indexData || (vertexStride != 32 && vertexStride != 48) ||
            vertexCount == 0 || indexCount == 0 || (indexStride != 2 && indexStride != 4) ||
            !sections || sectionCount == 0 || sectionCount > kMaxMeshSections) {
            return false;
        }
        if (vertexBytes != static_cast<std::size_t>(vertexCount) * vertexStride ||
            indexBytes != static_cast<std::size_t>(indexCount) * indexStride) {
            return false;
        }
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(boundsMin[axis]) || !std::isfinite(boundsMax[axis]) ||
                boundsMin[axis] > boundsMax[axis]) {
                return false;
            }
        }
        for (std::uint32_t s = 0; s < sectionCount; ++s) {
            const auto& sec = sections[s];
            if (sec.indexCount == 0 || sec.firstIndex > indexCount ||
                sec.indexCount > indexCount - sec.firstIndex) {
                return false;
            }
        }
        return true;
    }
};

struct TextureMipData final {
    const void* data = nullptr;
    std::size_t byteSize = 0;
    std::uint32_t rowBytes = 0;
};

struct Texture2DDesc final {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t mipCount = 1;
    bool srgb = false;
    const TextureMipData* mips = nullptr;

    [[nodiscard]] bool IsValid() const noexcept {
        if (width == 0 || height == 0 || mipCount == 0 || mipCount > kMaxTextureMips || !mips) {
            return false;
        }
        for (std::uint32_t m = 0; m < mipCount; ++m) {
            if (!mips[m].data || mips[m].byteSize == 0 || mips[m].rowBytes == 0) {
                return false;
            }
        }
        return true;
    }
};

enum class CubemapPixelFormat : std::uint8_t {
    R11G11B10F,
};

struct CubemapFaceMipData final {
    const void* data = nullptr;
    std::size_t byteSize = 0;
    std::uint32_t rowBytes = 0;
};

struct EnvironmentUploadDesc final {
    CubemapPixelFormat format = CubemapPixelFormat::R11G11B10F;
    std::uint32_t iblSize = 0;
    std::uint32_t iblMipCount = 0;
    const CubemapFaceMipData* iblFaceMips = nullptr; 
    std::uint32_t skyboxSize = 0;
    const CubemapFaceMipData* skyboxFaces = nullptr;
    std::array<Math::Vec3, 9> sh3Irradiance{};
    float defaultIntensityLux = 30000.0F;

    [[nodiscard]] bool IsValid() const noexcept {
        if (iblSize == 0 || iblMipCount == 0 || iblMipCount > kMaxTextureMips || !iblFaceMips ||
            skyboxSize == 0 || !skyboxFaces || !std::isfinite(defaultIntensityLux) ||
            defaultIntensityLux < 0.0F) {
            return false;
        }
        for (const auto& c : sh3Irradiance) {
            if (!std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.z)) {
                return false;
            }
        }
        for (std::uint32_t i = 0; i < iblMipCount * 6u; ++i) {
            if (!iblFaceMips[i].data || iblFaceMips[i].byteSize == 0 ||
                iblFaceMips[i].rowBytes == 0) {
                return false;
            }
        }
        for (std::uint32_t f = 0; f < 6u; ++f) {
            if (!skyboxFaces[f].data || skyboxFaces[f].byteSize == 0 ||
                skyboxFaces[f].rowBytes == 0) {
                return false;
            }
        }
        return true;
    }
};

} // namespace JetEngine::RenderBackend
