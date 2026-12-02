#pragma once

#include "AssetSessionService.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::RenderCore::Private {

class IGpuResourcePool {
public:
    virtual ~IGpuResourcePool() = default;

    virtual void PollUploads() noexcept = 0;
    virtual void RetireCompleted(std::uint64_t completedSerial) noexcept = 0;
    virtual void DropScope(Asset::AssetScope scope) noexcept = 0;
    virtual void Trim() noexcept = 0;
    virtual void Close() noexcept = 0;
    [[nodiscard]] virtual std::size_t MetadataBytes() const noexcept = 0;
};

} // namespace JetEngine::RenderCore::Private
