#pragma once
#include "PlayTypes.h"
#include "Core/Public/Math.h"
#include "RuntimeResult.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace JetEngine::GameFramework {

inline constexpr std::uint32_t kMaxModelNodeKeyBytes = 64;
inline constexpr std::uint32_t kMaxPreparedModelNodes = 64;
inline constexpr std::uint32_t kMaxPreparedModelOverrides = 64;

struct ModelNodeKey final {
    std::array<char, kMaxModelNodeKeyBytes> bytes{};
    std::uint8_t length = 0;

    [[nodiscard]] bool IsValid() const noexcept {
        if (length == 0 || length > kMaxModelNodeKeyBytes)
            return false;
        for (std::uint8_t i = 0; i < length; ++i) {
            const auto ch = static_cast<unsigned char>(bytes[i]);
            if (ch < 0x20u || ch > 0x7Eu)
                return false;
        }
        return true;
    }
    [[nodiscard]] std::string_view View() const noexcept {
        const auto clamped = (length <= kMaxModelNodeKeyBytes)
                                 ? length
                                 : static_cast<std::uint8_t>(kMaxModelNodeKeyBytes);
        return {bytes.data(), clamped};
    }
    [[nodiscard]] bool operator==(const ModelNodeKey& o) const noexcept {
        return length == o.length && std::memcmp(bytes.data(), o.bytes.data(), length) == 0;
    }
    [[nodiscard]] bool operator!=(const ModelNodeKey& o) const noexcept {
        return !(*this == o);
    }
    [[nodiscard]] bool operator<(const ModelNodeKey& o) const noexcept {
        const auto a = View(), b = o.View();
        return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end());
    }
};

inline bool TryMakeModelNodeKey(std::string_view text, ModelNodeKey& out) noexcept {
    if (text.empty() || text.size() > kMaxModelNodeKeyBytes)
        return false;
    for (char c : text) {
        const auto ch = static_cast<unsigned char>(c);
        if (ch < 0x20u || ch > 0x7Eu)
            return false;
    }
    ModelNodeKey candidate{};
    candidate.length = static_cast<std::uint8_t>(text.size());
    std::copy_n(text.data(), text.size(), candidate.bytes.begin());
    out = candidate;
    return true;
}

struct PreparedModelRef final {
    std::uint64_t sessionDomain = 0;
    std::uint64_t levelDomain = 0;
    std::uint32_t levelSlot = UINT32_MAX;
    std::uint32_t levelGeneration = 0;
    std::uint32_t modelIndex = UINT32_MAX;
    std::uint32_t modelGeneration = 0;
    Asset::AssetId modelId{};
    Asset::ContentKey contentKey{};

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return sessionDomain != 0 && levelDomain != 0 && levelSlot != UINT32_MAX &&
               levelGeneration != 0 && modelIndex != UINT32_MAX && modelGeneration != 0 &&
               modelId.IsValid();
    }
    [[nodiscard]] constexpr bool operator==(const PreparedModelRef& o) const noexcept {
        return sessionDomain == o.sessionDomain && levelDomain == o.levelDomain &&
               levelSlot == o.levelSlot && levelGeneration == o.levelGeneration &&
               modelIndex == o.modelIndex && modelGeneration == o.modelGeneration &&
               modelId == o.modelId && contentKey == o.contentKey;
    }
    [[nodiscard]] constexpr bool operator!=(const PreparedModelRef& o) const noexcept {
        return !(*this == o);
    }
};

struct PreparedModelInfo final {
    PreparedModelRef ref{};
    ModelNodeKey name{};
    std::uint32_t nodeCount = 0;
    std::uint32_t overrideCount = 0;
};

struct PlayModelNodeOverride final {
    ModelNodeKey node{};
    Asset::MeshSlotKey slot{};
    Asset::AssetId material{};
};

struct PlayModelDesc final {
    Math::Transform transform = Math::Transform::Identity();
    const PlayModelNodeOverride* overrides = nullptr;
    std::uint32_t overrideCount = 0;
    bool visible = true;
};

struct PlayModelCreateResult final {
    Core::RuntimeResult result =
        Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Play.Model",
                                     "Model creation is unsupported until US4 implementation.",
                                     Core::RuntimeResultSeverity::Recoverable);
    PlayObjectRef root{};
    std::uint32_t createdObjects = 0;
    std::uint32_t createdComponents = 0;
};

} // namespace JetEngine::GameFramework
