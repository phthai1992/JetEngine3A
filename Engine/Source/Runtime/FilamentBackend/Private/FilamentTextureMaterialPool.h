#pragma once

#include "FilamentBudgetGuard.h"
#include "FilamentDevice.h"
#include "FilamentFenceRetirer.h"
#include "FilamentUploadScheduler.h"

#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/Texture.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace JetEngine::FilamentBackend::Private {

class FilamentTextureMaterialPool final {
public:
    static constexpr std::uint32_t kMaxTextures = 256;
    static constexpr std::uint32_t kMaxTemplates = 64;
    static constexpr std::uint32_t kMaxInstances = 256;

    FilamentTextureMaterialPool(FilamentDevice& device, FilamentBudgetGuard& budget,
                                FilamentUploadScheduler& scheduler,
                                FilamentFenceRetirer& retirer) noexcept
        : device_(device), budget_(budget), scheduler_(scheduler), retirer_(retirer) {
    }

    void SetOnDestroyMaterialInstanceCallback(
        std::function<void(RenderBackend::MaterialInstanceHandle)> cb) noexcept {
        onDestroyMaterialInstance_ = std::move(cb);
    }

    [[nodiscard]] Core::RuntimeResult CreateTexture2DAsync(const RenderBackend::Texture2DDesc& desc,
                                                           RenderBackend::TextureHandle& outTexture,
                                                           RenderBackend::UploadTicket& outTicket);
    void DestroyTexture2D(RenderBackend::TextureHandle texture) noexcept;

    [[nodiscard]] Core::RuntimeResult
    CreateMaterialTemplate(const std::uint8_t* filamatBytes, std::size_t byteSize,
                           RenderBackend::MaterialTemplateHandle& outTemplate);
    void DestroyMaterialTemplate(RenderBackend::MaterialTemplateHandle matTemplate) noexcept;

    [[nodiscard]] Core::RuntimeResult
    CreateMaterialInstance(RenderBackend::MaterialTemplateHandle matTemplate,
                           const RenderBackend::MaterialParamValue* params, std::size_t paramCount,
                           const RenderBackend::MaterialInstanceOptions& options,
                           RenderBackend::MaterialInstanceHandle& outInstance);
    void DestroyMaterialInstance(RenderBackend::MaterialInstanceHandle instance) noexcept;

    [[nodiscard]] filament::MaterialInstance*
    ResolveMaterialInstance(RenderBackend::MaterialInstanceHandle handle) const noexcept;
    [[nodiscard]] bool MarkTextureResident(std::uint32_t index, std::uint32_t generation) noexcept;
    [[nodiscard]] bool HasLiveInstancesForMaterial(const void* materialPtr) const noexcept;
    static void ApplyMaterialParams(filament::MaterialInstance* instance,
                                    const RenderBackend::MaterialParamValue* params,
                                    std::uint32_t count) noexcept;

    // Split shutdown teardown to enforce exact reverse dependency order:
    // instances -> environments -> meshes -> textures -> templates -> fallbacks.
    void DestroyInstancesForShutdown(filament::Engine* engine) noexcept;
    void DestroyTexturesTemplatesFallbacksForShutdown(filament::Engine* engine) noexcept;

private:
    struct TextureSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        filament::Texture* texture = nullptr;
        std::uint64_t gpuBytes = 0;
        bool resident = false;
    };

    struct MaterialTemplateSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        filament::Material* material = nullptr;
        std::uint64_t gpuBytes = 0;
    };

    struct MaterialInstanceSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        filament::MaterialInstance* instance = nullptr;
        filament::Material* parentMaterial = nullptr;
    };

    bool EnsureFallbackTextures(filament::Engine* engine) noexcept;
    void DestroyFallbackTextures(filament::Engine* engine) noexcept;

    FilamentDevice& device_;
    FilamentBudgetGuard& budget_;
    FilamentUploadScheduler& scheduler_;
    FilamentFenceRetirer& retirer_;

    filament::Texture* fallbackWhiteSrgb_ = nullptr;
    filament::Texture* fallbackWhiteLinear_ = nullptr;
    filament::Texture* fallbackFlatNormal_ = nullptr;
    filament::Texture* fallbackBlackSrgb_ = nullptr;

    std::array<TextureSlot, kMaxTextures> textures_{};
    std::array<MaterialTemplateSlot, kMaxTemplates> templates_{};
    std::array<MaterialInstanceSlot, kMaxInstances> instances_{};
    std::function<void(RenderBackend::MaterialInstanceHandle)> onDestroyMaterialInstance_;
};

} // namespace JetEngine::FilamentBackend::Private
