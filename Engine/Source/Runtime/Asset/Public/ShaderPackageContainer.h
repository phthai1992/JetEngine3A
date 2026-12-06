#pragma once
// @je-contract: Docs/Architecture/Contracts/cooked-content.md | @je-adr: 0037, 0039

#include "Core/Public/RuntimeResult.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace JetEngine::Asset {

inline constexpr std::uint32_t kShaderPackageMagic = 0x4448534A; // 'JSHD'
inline constexpr std::uint32_t kShaderPackageVersion = 1u;
inline constexpr std::uint32_t kMaxShaderPackageBackends = 8u;

struct ShaderBackendChunkInput final {
    std::uint32_t backendTag = 0;
    const std::uint8_t* bytes = nullptr;
    std::size_t byteSize = 0;
};

struct ShaderBackendSlice final {
    std::uint32_t backendTag = 0;
    const std::uint8_t* bytes = nullptr;
    std::size_t byteSize = 0;
};

[[nodiscard]] Core::RuntimeResult EncodeShaderPackageContainer(const ShaderBackendChunkInput* chunks,
                                                              std::size_t chunkCount,
                                                              std::vector<std::uint8_t>& outBytes);

[[nodiscard]] Core::RuntimeResult SelectShaderBackendSlice(const std::uint8_t* packageBytes,
                                                           std::size_t packageSize,
                                                           std::uint32_t preferredBackendTag,
                                                           ShaderBackendSlice& outSlice);

} // namespace JetEngine::Asset
