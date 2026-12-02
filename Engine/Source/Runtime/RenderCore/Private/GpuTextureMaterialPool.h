#pragma once

#include "GpuResidencyLedger.h"
#include "IGpuResourcePool.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace JetEngine::RenderCore::Private {

class GpuTextureMaterialPool final : public IGpuResourcePool {
public:
    GpuTextureMaterialPool(GpuStoreContext& ctx, GpuResidencyLedger& ledger) noexcept
        : ctx_(ctx), ledger_(ledger) {
    }

    // IGpuResourcePool
    void PollUploads() noexcept override {
    }
    void RetireCompleted(std::uint64_t) noexcept override {
    }
    void DropScope(Asset::AssetScope) noexcept override {
    }
    void Trim() noexcept override {
    }
    void Close() noexcept override {
    }
    [[nodiscard]] std::size_t MetadataBytes() const noexcept override {
        return sizeof(*this);
    }

    [[nodiscard]] Core::RuntimeResult AcquireMaterial(Asset::AssetId id, Asset::AssetAccess caller,
                                                      unsigned& out,
                                                      bool requestImmediately = true);
    [[nodiscard]] bool FitsMaterials(const std::array<Asset::AssetId, Asset::kMaxMeshSlots>& ids,
                                     const std::array<Asset::ContentKey, Asset::kMaxMeshSlots>& keys,
                                     unsigned count) const noexcept;

    [[nodiscard]] Core::RuntimeResult ProgressMaterial(unsigned matIdx);
    [[nodiscard]] Core::RuntimeResult ProgressMaterialTextures(unsigned matIdx);
    [[nodiscard]] Core::RuntimeResult PollMaterialTextureUploads(unsigned matIdx, bool& pending);
    [[nodiscard]] Core::RuntimeResult EnsureMaterialInstance(unsigned matIdx);

    [[nodiscard]] bool CanDropMaterial(unsigned matIdx);
    void ReleaseMaterial(unsigned matIdx) noexcept;

    [[nodiscard]] const GpuResourceSlot& MaterialAt(unsigned idx) const noexcept {
        return materials_[idx];
    }
    [[nodiscard]] const GpuResourceSlot& TextureAt(unsigned idx) const noexcept {
        return textures_[idx];
    }

    [[nodiscard]] std::uint32_t ActiveMaterialCount() const noexcept;
    [[nodiscard]] std::uint32_t ActiveTextureCount() const noexcept;
    void AccumulateMaterialRetention(unsigned matIdx, std::uint64_t& gpuBytes,
                                     std::uint32_t& reasons) const noexcept;

private:
    struct TemplateEntry final {
        bool active = false;
        unsigned users = 0;
        Asset::ContentKey key{};
        Asset::AssetDemand demand{};
        RenderBackend::MaterialTemplateHandle handle{};
    };

    [[nodiscard]] Core::RuntimeResult AcquireTemplate(const Asset::ContentKey& key, unsigned& out);
    void ReleaseTemplate(unsigned idx) noexcept;
    [[nodiscard]] Core::RuntimeResult ProgressTexture(GpuResourceSlot& texture);
    void DropResource(GpuResourceSlot& r) noexcept;

    GpuStoreContext& ctx_;
    GpuResidencyLedger& ledger_;
    std::array<GpuResourceSlot, 64> materials_{};
    std::array<GpuResourceSlot, 64> textures_{};
    std::array<TemplateEntry, Asset::kMaxMaterialPackages> templates_{};
};

} // namespace JetEngine::RenderCore::Private
