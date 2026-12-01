#pragma once

#include "AssetId.h"
#include "CookedPayload.h"
#include "HostAssetPaths.h"
#include "MeshSections.h"
#include "RuntimeResult.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace JetEngine::HostAssetFormat {

inline constexpr char kJetMeshMagic[8] = {'J', 'E', 'T', 'M', 'E', 'S', 'H', '1'};
inline constexpr std::uint32_t kJetMeshVersion = 1;
inline constexpr std::uint32_t kJetMeshFlagLegacyCook1 =
    1u << 0; // Cook 1-slot/1-section mesh as legacy JETCOOK1 for PlayVisual consumers
inline constexpr std::uint32_t kSingleMeshBakedSourceIndex = 0xFFFFFFFFu;
inline constexpr std::uint32_t kJetMeshVertexStride = 48;
inline constexpr std::uint32_t kMaxJetMeshSlots = Asset::kMaxMeshSlots;
inline constexpr std::uint32_t kMaxJetMeshSections = Asset::kMaxMeshSections;
inline constexpr std::uint32_t kMaxJetMeshSlotKeyBytes = Asset::kMaxMeshSlotKeyBytes;
inline constexpr std::uint32_t kMaxJetMeshVertices = 1024u * 1024u;
inline constexpr std::uint32_t kMaxJetMeshIndices = 3u * 1024u * 1024u;

struct JetMeshVertex final {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::array<float, 4> tangent{};
    std::array<float, 2> uv{};
};
static_assert(sizeof(JetMeshVertex) == kJetMeshVertexStride, "JetMeshVertex must be 48 bytes.");

struct JetMeshSlot final {
    std::string slotKey;
    std::string defaultMaterialPath;
};

struct JetMeshSection final {
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t slotIndex = 0;
    std::uint32_t reserved = 0;
};

struct JetMeshData final {
    Asset::AssetId assetId{};
    std::uint32_t flags = 0;
    std::uint32_t sourceMeshIndex = kSingleMeshBakedSourceIndex;
    std::array<float, 3> boundsMin{};
    std::array<float, 3> boundsMax{};
    std::uint32_t indexStride = 2; // 2 (u16) or 4 (u32)
    std::string importSource;
    std::vector<JetMeshSlot> slots;
    std::vector<JetMeshSection> sections;
    std::vector<JetMeshVertex> vertices;
    std::vector<std::uint32_t> indices;
};

// Slot keys must be 1..64 bytes of printable non-space ASCII (0x21..0x7E).
[[nodiscard]] bool IsValidJetMeshSlotKey(std::string_view slotKey) noexcept;

[[nodiscard]] Core::RuntimeResult ValidateJetMesh(const JetMeshData& mesh);
[[nodiscard]] Core::RuntimeResult EncodeJetMesh(const JetMeshData& mesh,
                                                std::vector<std::uint8_t>& outBytes);
[[nodiscard]] Core::RuntimeResult DecodeJetMesh(Asset::ByteView bytes, JetMeshData& outMesh);

// Rewrites all slot defaultMaterialPath entries equal to oldMaterialPath to newMaterialPath.
// Leaves outBytes and outRewrittenCount unchanged on failure.
[[nodiscard]] Core::RuntimeResult RewriteMeshMaterialSlotPath(Asset::ByteView inputBytes,
                                                              std::string_view oldMaterialPath,
                                                              std::string_view newMaterialPath,
                                                              std::vector<std::uint8_t>& outBytes,
                                                              std::uint32_t& outRewrittenCount);

} // namespace JetEngine::HostAssetFormat
