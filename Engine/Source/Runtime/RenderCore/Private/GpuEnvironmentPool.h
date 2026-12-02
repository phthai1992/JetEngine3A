#pragma once

#include "GpuResidencyLedger.h"
#include "IGpuResourcePool.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace JetEngine::RenderCore::Private {

class GpuEnvironmentPool final : public IGpuResourcePool {
public:
    GpuEnvironmentPool(GpuStoreContext& ctx, GpuResidencyLedger& ledger) noexcept
        : ctx_(ctx), ledger_(ledger) {
    }

    // IGpuResourcePool
    void PollUploads() noexcept override {
    }
    void RetireCompleted(std::uint64_t completedSerial) noexcept override;
    void DropScope(Asset::AssetScope scope) noexcept override;
    void Trim() noexcept override;
    void Close() noexcept override;
    [[nodiscard]] std::size_t MetadataBytes() const noexcept override {
        return sizeof(*this);
    }

    [[nodiscard]] Core::RuntimeResult EnsureEnvironment(Asset::AssetId environmentId,
                                                        Asset::AssetAccess access,
                                                        GpuEnvironmentView& out);
    [[nodiscard]] Core::RuntimeResult ResolveEnvironment(Asset::AssetId environmentId,
                                                         GpuEnvironmentView& out) const;
    [[nodiscard]] Core::RuntimeResult PinEnvironment(Asset::AssetId environmentId,
                                                     Asset::AssetScope scope, ContentPin& outPin);

    void FillStats(GpuContentStats& stats, std::uint64_t completedSerial) const noexcept;
    [[nodiscard]] std::uint32_t ActiveEnvironmentCount() const noexcept;

private:
    struct EnvEntry final {
        bool active = false;
        bool retiring = false;
        bool decoded = false;
        bool resident = false;
        Asset::CookedPayloadDesc descriptor{};
        Asset::AssetDemand demand{};
        RenderBackend::EnvironmentHandle handle{};
        RenderBackend::UploadTicket upload{};
        float defaultIntensityLux = 30000.0F;
        std::uint64_t gpuBytes = 0;
        Core::RuntimeResultCode error = Core::RuntimeResultCode::Success;
    };

    struct EnvClaim final {
        bool active = false;
        unsigned entry = 16;
        Asset::AssetAccess access{};
        ContentClaim token{};
    };

    [[nodiscard]] unsigned FindEnv(Asset::AssetId id) const noexcept;
    [[nodiscard]] EnvClaim* ScopedEnv(unsigned index, Asset::AssetScope scope) noexcept;
    void ReleaseEnvCpu(EnvEntry& e) noexcept;
    [[nodiscard]] bool EnvCancelled(EnvEntry& e);
    void DropEnv(unsigned index) noexcept;
    [[nodiscard]] Core::RuntimeResult ProgressEnv(unsigned index, GpuEnvironmentView& out);

    GpuStoreContext& ctx_;
    GpuResidencyLedger& ledger_;
    std::array<EnvEntry, 16> environments_{};
    std::array<EnvClaim, 16> envClaims_{};
};

} // namespace JetEngine::RenderCore::Private
