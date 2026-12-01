#pragma once

#include "CameraComponent.h"
#include "IComponentDomain.h"
#include "IGameInstance.h"

namespace JetEngine::GameFramework::Detail {

// Fixed-slot component domain owning CameraComponent validation and
// Camera/Viewpoint selection state (ADR-0035, slot kCameraDomainSlot = 1).
class CameraDomain final : public IComponentDomain {
public:
    CameraDomain() = default;
    ~CameraDomain() override = default;

    CameraDomain(const CameraDomain&) = delete;
    CameraDomain& operator=(const CameraDomain&) = delete;

    [[nodiscard]] const ObjectRuntime::ClassInfo* HandledClass() const noexcept override;
    void BindWorld(const DomainBindContext& context) noexcept override;
    void UnbindWorld() noexcept override;

    Core::RuntimeResult OnComponentPrepare(ComponentRecord& record) override;
    void OnComponentEnd(ComponentRecord& record) noexcept override;
    Core::RuntimeResult OnOwnerTransformChanging(std::uint32_t ownerIndex,
                                                 const Math::Transform& local) const override;
    void OnOwnerDetaching(std::uint32_t ownerIndex) noexcept override;
    void OnLevelClosing(World::LevelId level) noexcept override;

    Core::RuntimeResult CheckPerspective(const CameraSettings& value) const;
    Core::RuntimeResult SelectViewpoint(PlayViewpoint value);
    Core::RuntimeResult SelectCamera(PlayComponentRef ref);
    Core::RuntimeResult StageStartupCamera(PlayComponentRef ref);
    Core::RuntimeResult ClearViewpoint();
    [[nodiscard]] EngineRuntime::ViewpointDesc NativeViewpoint() const noexcept;

private:
    PlayWorldState* worldState_ = nullptr;
    World::World* nativeWorld_ = nullptr;
    mutable PlayViewpoint viewpoint_{};
    mutable PlayComponentRef camera_{};
};

} // namespace JetEngine::GameFramework::Detail
