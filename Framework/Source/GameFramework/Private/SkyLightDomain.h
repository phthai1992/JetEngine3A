#pragma once

#include "IComponentDomain.h"
#include "SkyLightComponent.h"

namespace JetEngine::World {
class SkyLightStorage;
} // namespace JetEngine::World

namespace JetEngine::GameFramework::Detail {

// Fixed-slot component domain owning SkyLightComponent validation and
// World::SkyLightStorage synchronization (ADR-0035, slot kSkyLightDomainSlot = 3).
class SkyLightDomain final : public IComponentDomain {
public:
    SkyLightDomain() = default;
    ~SkyLightDomain() override = default;

    SkyLightDomain(const SkyLightDomain&) = delete;
    SkyLightDomain& operator=(const SkyLightDomain&) = delete;

    [[nodiscard]] const ObjectRuntime::ClassInfo* HandledClass() const noexcept override;
    void BindWorld(const DomainBindContext& context) noexcept override;
    void UnbindWorld() noexcept override;

    Core::RuntimeResult OnComponentPrepare(ComponentRecord& record) override;
    void OnComponentEnd(ComponentRecord& record) noexcept override;
    Core::RuntimeResult OnOwnerVisibilityChanged(std::uint32_t ownerIndex, bool visible) override;

    Core::RuntimeResult CheckSettings(const SkyLightSettings& value) const;
    Core::RuntimeResult SyncComponent(const SkyLightComponent& component, ComponentRecord& record);

private:
    World::SkyLightStorage* SkyLights() const noexcept;

    PlayWorldState* worldState_ = nullptr;
    World::World* nativeWorld_ = nullptr;
};

} // namespace JetEngine::GameFramework::Detail
