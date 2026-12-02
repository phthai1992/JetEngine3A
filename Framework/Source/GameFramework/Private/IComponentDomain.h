#pragma once

#include "LevelDesc.h"
#include "PlayTypes.h"
#include "RuntimeResult.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::ObjectRuntime {
struct ClassInfo;
} // namespace JetEngine::ObjectRuntime

namespace JetEngine::World {
class World;
} // namespace JetEngine::World

namespace JetEngine::EngineRuntime {
class IGameVisualStatus;
class IGameMeshSelectionAccess;
} // namespace JetEngine::EngineRuntime

namespace JetEngine::GameFramework::Detail {

class PlayWorldState;
struct ComponentRecord;

inline constexpr std::size_t kMaxComponentDomains = 16;
using ComponentDomainSlot = std::uint8_t;
inline constexpr ComponentDomainSlot kInvalidComponentDomainSlot = 0xFFu;
inline constexpr ComponentDomainSlot kStaticMeshDomainSlot = 0;
inline constexpr ComponentDomainSlot kCameraDomainSlot = 1;
inline constexpr ComponentDomainSlot kLightDomainSlot = 2;
inline constexpr ComponentDomainSlot kSkyLightDomainSlot = 3;

struct DomainBindContext final {
    PlayWorldState* worldState = nullptr;
    World::World* nativeWorld = nullptr;
    EngineRuntime::IGameVisualStatus* visualStatus = nullptr;
    EngineRuntime::IGameMeshSelectionAccess* meshSelections = nullptr;
};

// Narrow coarse lifecycle contract for GameFramework component domains (ADR-0035).
// PlayWorldState owns fixed-slot domains and dispatches lifecycle transitions
// without referencing any concrete leaf component class.
class IComponentDomain {
public:
    virtual ~IComponentDomain() = default;

    [[nodiscard]] virtual const ObjectRuntime::ClassInfo* HandledClass() const noexcept = 0;
    virtual void BindWorld(const DomainBindContext& context) noexcept = 0;
    virtual void UnbindWorld() noexcept = 0;

    virtual Core::RuntimeResult OnComponentPrepare(ComponentRecord& record) {
        (void)record;
        return Core::RuntimeResult::Success();
    }
    virtual void OnComponentEnd(ComponentRecord& record) noexcept {
        (void)record;
    }
    virtual Core::RuntimeResult OnOwnerPrepare(std::uint32_t ownerIndex) {
        (void)ownerIndex;
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnOwnerVisibilityChanged(std::uint32_t ownerIndex, bool visible) {
        (void)ownerIndex;
        (void)visible;
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnOwnerTransformChanging(std::uint32_t ownerIndex,
                                                         const Math::Transform& local) const {
        (void)ownerIndex;
        (void)local;
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnOwnerValidateVisual(PlayVisual visual) const {
        (void)visual;
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnOwnerReserveVisual(PlayVisual visual, bool apply) {
        (void)visual;
        (void)apply;
        return Core::RuntimeResult::Success();
    }
    virtual void OnOwnerDetaching(std::uint32_t ownerIndex) noexcept {
        (void)ownerIndex;
    }
    virtual void OnLevelClosing(World::LevelId level) noexcept {
        (void)level;
    }
};

} // namespace JetEngine::GameFramework::Detail
