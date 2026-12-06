#pragma once
// @je-contract: Docs/Architecture/Contracts/rendering.md | @je-adr: 0031, 0034, 0039

#include "Core/Public/RuntimeResult.h"
#include <cstdint>
#include <limits>

namespace JetEngine::RenderBackend {

template <typename Tag> class RenderHandle final {
public:
    constexpr RenderHandle() noexcept = default;
    constexpr RenderHandle(std::uint32_t index, std::uint32_t generation,
                           std::uint64_t deviceEpoch = 1) noexcept
        : index_(index), generation_(generation), deviceEpoch_(deviceEpoch) {
    }

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return index_ != InvalidIndex && generation_ != 0 && deviceEpoch_ != 0;
    }
    [[nodiscard]] constexpr std::uint32_t Index() const noexcept {
        return index_;
    }
    [[nodiscard]] constexpr std::uint32_t Generation() const noexcept {
        return generation_;
    }
    [[nodiscard]] constexpr std::uint64_t DeviceEpoch() const noexcept {
        return deviceEpoch_;
    }

    friend constexpr bool operator==(RenderHandle lhs, RenderHandle rhs) noexcept {
        return lhs.index_ == rhs.index_ && lhs.generation_ == rhs.generation_ &&
               lhs.deviceEpoch_ == rhs.deviceEpoch_;
    }
    friend constexpr bool operator!=(RenderHandle lhs, RenderHandle rhs) noexcept {
        return !(lhs == rhs);
    }

private:
    static constexpr std::uint32_t InvalidIndex = std::numeric_limits<std::uint32_t>::max();

    std::uint32_t index_ = InvalidIndex;
    std::uint32_t generation_ = 0;
    std::uint64_t deviceEpoch_ = 0;
};

struct MeshTag;
struct TextureTag;
struct MaterialTemplateTag;
struct MaterialInstanceTag;
struct EnvironmentTag;

using MeshHandle = RenderHandle<MeshTag>;
using TextureHandle = RenderHandle<TextureTag>;
using MaterialTemplateHandle = RenderHandle<MaterialTemplateTag>;
using MaterialInstanceHandle = RenderHandle<MaterialInstanceTag>;
using EnvironmentHandle = RenderHandle<EnvironmentTag>;

struct UploadTicket final {
    std::uint64_t deviceEpoch = 0;
    std::uint64_t serial = 0;

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return deviceEpoch != 0 && serial != 0;
    }
    friend constexpr bool operator==(UploadTicket lhs, UploadTicket rhs) noexcept {
        return lhs.deviceEpoch == rhs.deviceEpoch && lhs.serial == rhs.serial;
    }
    friend constexpr bool operator!=(UploadTicket lhs, UploadTicket rhs) noexcept {
        return !(lhs == rhs);
    }
};

enum class UploadState : std::uint8_t {
    Pending,
    Completed,
    Failed,
    Cancelled,
};

struct UploadStatus final {
    UploadState state = UploadState::Pending;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
};

} // namespace JetEngine::RenderBackend
