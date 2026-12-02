#pragma once

#include "IComponentDomain.h"
#include "LightComponent.h"

namespace JetEngine::World {
class LightStorage;
struct WorldLightDesc;
} // namespace JetEngine::World

namespace JetEngine::GameFramework::Detail {

// Fixed-slot component domain owning LightComponent hierarchy validation and
// World::LightStorage synchronization (ADR-0035, slot kLightDomainSlot = 2).
class LightDomain final : public IComponentDomain {
public:
    LightDomain() = default;
    ~LightDomain() override = default;

    LightDomain(const LightDomain&) = delete;
    LightDomain& operator=(const LightDomain&) = delete;

    [[nodiscard]] const ObjectRuntime::ClassInfo* HandledClass() const noexcept override;
    void BindWorld(const DomainBindContext& context) noexcept override;
    void UnbindWorld() noexcept override;

    Core::RuntimeResult OnComponentPrepare(ComponentRecord& record) override;
    void OnComponentEnd(ComponentRecord& record) noexcept override;
    Core::RuntimeResult OnOwnerVisibilityChanged(std::uint32_t ownerIndex, bool visible) override;

    Core::RuntimeResult SyncComponent(const LightComponent& component, ComponentRecord& record);

private:
    World::LightStorage* Lights() const noexcept;
    Core::RuntimeResult BuildAndValidate(const LightComponent& component, bool ownerVisible,
                                         World::WorldLightDesc& outDesc) const;

    PlayWorldState* worldState_ = nullptr;
    World::World* nativeWorld_ = nullptr;
};

} // namespace JetEngine::GameFramework::Detail
