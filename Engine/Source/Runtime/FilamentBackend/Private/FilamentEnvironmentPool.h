#pragma once

#include "FilamentBudgetGuard.h"
#include "FilamentDevice.h"
#include "FilamentFenceRetirer.h"
#include "FilamentUploadScheduler.h"

#include <filament/IndirectLight.h>
#include <filament/Skybox.h>
#include <filament/Texture.h>

#include <array>
#include <cstdint>
#include <functional>

namespace JetEngine::FilamentBackend::Private {

struct ResolvedEnvironmentRecord final {
    filament::IndirectLight* indirectLight = nullptr;
    filament::Skybox* skybox = nullptr;
    float defaultIntensityLux = 30000.0F;
    bool resident = false;
};

class FilamentEnvironmentPool final {
public:
    static constexpr std::uint32_t kMaxEnvironments = 16;

    FilamentEnvironmentPool(FilamentDevice& device, FilamentBudgetGuard& budget,
                            FilamentUploadScheduler& scheduler,
                            FilamentFenceRetirer& retirer) noexcept
        : device_(device), budget_(budget), scheduler_(scheduler), retirer_(retirer) {
    }

    void SetOnDestroyCallback(std::function<void(RenderBackend::EnvironmentHandle)> cb) noexcept {
        onDestroyEnvironment_ = std::move(cb);
    }

    [[nodiscard]] Core::RuntimeResult
    CreateEnvironmentAsync(const RenderBackend::EnvironmentUploadDesc& desc,
                           RenderBackend::EnvironmentHandle& outEnvironment,
                           RenderBackend::UploadTicket& outTicket);
    void DestroyEnvironment(RenderBackend::EnvironmentHandle environment) noexcept;
    [[nodiscard]] bool ResolveEnvironment(RenderBackend::EnvironmentHandle handle,
                                          ResolvedEnvironmentRecord& outRecord) const noexcept;
    [[nodiscard]] bool MarkResident(std::uint32_t index, std::uint32_t generation) noexcept;
    void DestroyAllForShutdown(filament::Engine* engine) noexcept;

private:
    struct EnvironmentSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        filament::Texture* iblTexture = nullptr;
        filament::Texture* skyboxTexture = nullptr;
        filament::IndirectLight* indirectLight = nullptr;
        filament::Skybox* skybox = nullptr;
        float defaultIntensityLux = 30000.0F;
        std::uint64_t gpuBytes = 0;
        bool resident = false;
    };

    FilamentDevice& device_;
    FilamentBudgetGuard& budget_;
    FilamentUploadScheduler& scheduler_;
    FilamentFenceRetirer& retirer_;
    std::array<EnvironmentSlot, kMaxEnvironments> environments_{};
    std::function<void(RenderBackend::EnvironmentHandle)> onDestroyEnvironment_;
};

} // namespace JetEngine::FilamentBackend::Private
