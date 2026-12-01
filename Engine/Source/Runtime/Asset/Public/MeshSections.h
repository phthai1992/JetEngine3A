#pragma once
#include "CookedPayload.h"
#include "RuntimeResult.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace JetEngine::Asset {

inline constexpr std::uint32_t kMaxMeshSlots = 32;
inline constexpr std::uint32_t kMaxMeshSections = 32;
inline constexpr std::uint32_t kMaxMeshSlotKeyBytes = 64;
inline constexpr std::uint32_t kJetCook3MeshLayoutVersion = 1;

struct MeshSlotKey final {
    std::array<char, kMaxMeshSlotKeyBytes> bytes{};
    std::uint8_t length = 0;

    [[nodiscard]] bool IsValid() const noexcept {
        if (length == 0 || length > kMaxMeshSlotKeyBytes)
            return false;
        for (std::uint8_t i = 0; i < length; ++i) {
            const auto ch = static_cast<unsigned char>(bytes[i]);
            if (ch < 0x20u || ch > 0x7Eu)
                return false;
        }
        return true;
    }
    [[nodiscard]] std::string_view View() const noexcept {
        const auto clamped = (length <= kMaxMeshSlotKeyBytes)
                                 ? length
                                 : static_cast<std::uint8_t>(kMaxMeshSlotKeyBytes);
        return {bytes.data(), clamped};
    }
    [[nodiscard]] bool operator==(const MeshSlotKey& other) const noexcept {
        return length == other.length && std::memcmp(bytes.data(), other.bytes.data(), length) == 0;
    }
    [[nodiscard]] bool operator!=(const MeshSlotKey& other) const noexcept {
        return !(*this == other);
    }
    [[nodiscard]] bool operator<(const MeshSlotKey& other) const noexcept {
        const auto a = View(), b = other.View();
        return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end());
    }
};

inline bool TryMakeMeshSlotKey(std::string_view text, MeshSlotKey& out) noexcept {
    if (text.empty() || text.size() > kMaxMeshSlotKeyBytes)
        return false;
    for (char c : text) {
        const auto ch = static_cast<unsigned char>(c);
        if (ch < 0x20u || ch > 0x7Eu)
            return false;
    }
    MeshSlotKey candidate{};
    candidate.length = static_cast<std::uint8_t>(text.size());
    std::copy_n(text.data(), text.size(), candidate.bytes.begin());
    out = candidate;
    return true;
}

struct MeshSlotDesc final {
    MeshSlotKey key{};
    AssetId defaultMaterial{};
};

struct MeshSectionDesc final {
    std::uint32_t firstIndex = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t slotIndex = 0;
    std::uint32_t reserved0 = 0;
};

struct MeshSectionsView final {
    AssetId assetId{};
    ContentKey contentKey{};
    ContentKey digest{};
    std::uint32_t layoutRevision = kJetCook3MeshLayoutVersion;
    ByteView vertexData{};
    ByteView indexData{};
    std::uint32_t vertexCount = 0;
    std::uint32_t vertexStride = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t indexStride = 0;
    std::array<MeshSlotDesc, kMaxMeshSlots> slots{};
    std::uint32_t slotCount = 0;
    std::array<MeshSectionDesc, kMaxMeshSections> sections{};
    std::uint32_t sectionCount = 0;
    std::uint32_t usedSlotMask = 0;
    std::array<AssetId, kMaxMeshSlots> dependencyMaterials{};
    std::uint32_t dependencyMaterialCount = 0;
};

[[nodiscard]] Core::RuntimeResult DecodeMeshSections(const CookedPayloadView& payload,
                                                     MeshSectionsView& output) noexcept;

} // namespace JetEngine::Asset
