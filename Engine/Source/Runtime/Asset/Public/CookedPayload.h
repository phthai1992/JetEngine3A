#pragma once
#include "AssetId.h"
#include "RuntimeResult.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace JetEngine::Asset {
struct ByteView final {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
};
enum class AssetKind : std::uint32_t {
    Mesh = 1,
    Texture = 2,
    Material = 3,
    WorldDocument = 4,
    LevelDocument = 5,
    ModelDocument = 6
};
inline constexpr std::uint32_t kCookedEnvelopeVersion3 = 3;
inline constexpr std::uint32_t kChunkTagMeshSlots = 6;
inline constexpr std::uint32_t kChunkTagMeshSections = 7;
inline constexpr std::uint32_t kChunkTagDeps = 0x53504544u;
struct CookedPayloadDesc final {
    AssetId id;
    ContentKey key;
    ContentKey digest; // SHA256 of the complete encoded file, from the manifest
    AssetKind kind = AssetKind::Mesh;
    std::uint64_t byteSize = 0;
};
struct CookedValidationLimits final {
    std::uint64_t maxPayloadBytes = 64ULL * 1024 * 1024;
    std::uint32_t maxVertices = 1024 * 1024;
    std::uint32_t maxIndices = 3 * 1024 * 1024;
    std::uint32_t maxTextureDimension = 16384;
};
struct CookedChunk final {
    std::uint32_t tag = 0, count = 0;
    std::uint64_t offset = 0, length = 0;
    std::uint32_t stride = 0, auxiliary = 0;
};
struct CookedPayloadView final {
    ByteView bytes;
    CookedPayloadDesc descriptor;
    std::array<CookedChunk, 64> chunks{};
    std::uint32_t chunkCount = 0;
};
// No payload-sized allocation or native types; unchanged output on rejection.
[[nodiscard]] Core::RuntimeResult ValidateCookedPayload(ByteView bytes,
                                                        const CookedPayloadDesc& expected,
                                                        const CookedValidationLimits& limits,
                                                        CookedPayloadView& output);
[[nodiscard]] ContentKey ComputeSha256(ByteView bytes) noexcept;
[[nodiscard]] bool IsPortableCookedPath(const char* path) noexcept;
} // namespace JetEngine::Asset
