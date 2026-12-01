#pragma once
#include "AssetId.h"
#include <cstdint>
namespace JetEngine::RenderCore {
// Immutable content identities in extraction records, never World/backend
// pointers. The current demand scope owns residency, not the value itself.
struct RenderSelectionId final {
    std::uint64_t domain = 0;
    std::uint32_t index = 0;
    std::uint32_t generation = 0;
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return domain != 0 && generation != 0;
    }
    [[nodiscard]] constexpr bool IsZero() const noexcept {
        return domain == 0 && index == 0 && generation == 0;
    }
    [[nodiscard]] constexpr bool operator==(const RenderSelectionId& o) const noexcept {
        return domain == o.domain && index == o.index && generation == o.generation;
    }
    [[nodiscard]] constexpr bool operator!=(const RenderSelectionId& o) const noexcept {
        return !(*this == o);
    }
};
struct RenderContent final {
    Asset::AssetId mesh{}, material{};
    RenderSelectionId selection{};
    [[nodiscard]] bool IsLegacyPair() const noexcept {
        return mesh.IsValid() && material.IsValid() && selection.IsZero();
    }
    [[nodiscard]] bool IsSelection() const noexcept {
        return !mesh.IsValid() && !material.IsValid() && selection.IsValid();
    }
    [[nodiscard]] bool IsNone() const noexcept {
        return !mesh.IsValid() && !material.IsValid() && selection.IsZero();
    }
    [[nodiscard]] bool IsMixedOrPartial() const noexcept {
        return !IsLegacyPair() && !IsSelection() && !IsNone();
    }
    [[nodiscard]] bool IsValid() const noexcept {
        return IsLegacyPair() || IsSelection();
    }
    [[nodiscard]] bool operator==(const RenderContent& o) const noexcept {
        return mesh == o.mesh && material == o.material && selection == o.selection;
    }
    [[nodiscard]] bool operator!=(const RenderContent& o) const noexcept {
        return !(*this == o);
    }
};
}
