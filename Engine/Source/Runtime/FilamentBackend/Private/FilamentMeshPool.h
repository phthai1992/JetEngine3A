#pragma once

#include "FilamentBudgetGuard.h"
#include "FilamentDevice.h"
#include "FilamentFenceRetirer.h"
#include "FilamentUploadScheduler.h"

#include <filament/Box.h>
#include <filament/IndexBuffer.h>
#include <filament/VertexBuffer.h>

#include <array>
#include <cstdint>
#include <functional>

namespace JetEngine::FilamentBackend::Private {

struct ResolvedMeshRecord final {
    filament::VertexBuffer* vertexBuffer = nullptr;
    filament::IndexBuffer* indexBuffer = nullptr;
    filament::Box bounds{};
    std::array<RenderBackend::MeshSectionRange, RenderBackend::kMaxMeshSections> sections{};
    std::uint32_t sectionCount = 0;
};

class FilamentMeshPool final {
public:
    static constexpr std::uint32_t kMaxMeshes = 256;

    FilamentMeshPool(FilamentDevice& device, FilamentBudgetGuard& budget,
                     FilamentUploadScheduler& scheduler, FilamentFenceRetirer& retirer) noexcept
        : device_(device), budget_(budget), scheduler_(scheduler), retirer_(retirer) {
    }

    void SetOnDestroyCallback(std::function<void(RenderBackend::MeshHandle)> cb) noexcept {
        onDestroyMesh_ = std::move(cb);
    }

    [[nodiscard]] Core::RuntimeResult CreateMeshAsync(const RenderBackend::MeshUploadDesc& desc,
                                                      RenderBackend::MeshHandle& outMesh,
                                                      RenderBackend::UploadTicket& outTicket);
    void DestroyMesh(RenderBackend::MeshHandle mesh) noexcept;
    [[nodiscard]] bool ResolveMesh(RenderBackend::MeshHandle handle,
                                   ResolvedMeshRecord& outRecord) const noexcept;
    [[nodiscard]] bool MarkResident(std::uint32_t index, std::uint32_t generation) noexcept;
    void DestroyAllForShutdown(filament::Engine* engine) noexcept;

private:
    struct MeshSlot final {
        bool active = false;
        std::uint32_t generation = 0;
        filament::VertexBuffer* vb = nullptr;
        filament::IndexBuffer* ib = nullptr;
        filament::Box bounds{};
        std::array<RenderBackend::MeshSectionRange, RenderBackend::kMaxMeshSections> sections{};
        std::uint32_t sectionCount = 0;
        std::uint64_t gpuBytes = 0;
        bool resident = false;
    };

    FilamentDevice& device_;
    FilamentBudgetGuard& budget_;
    FilamentUploadScheduler& scheduler_;
    FilamentFenceRetirer& retirer_;
    std::array<MeshSlot, kMaxMeshes> meshes_{};
    std::function<void(RenderBackend::MeshHandle)> onDestroyMesh_;
};

} // namespace JetEngine::FilamentBackend::Private
