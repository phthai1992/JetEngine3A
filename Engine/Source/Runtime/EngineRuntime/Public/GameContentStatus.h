#pragma once
#include "AssetSessionService.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"
#include "WorldId.h"

namespace JetEngine::EngineRuntime {
enum class GameVisualState : std::uint8_t { NotRequested, Loading, Ready, Failed, Unavailable };
struct GameVisualQuery final {
    RuntimeSessionGeneration sessionGeneration = 0;
    World::WorldId world{};
    World::WorldGeneration worldGeneration = 0;
    Asset::AssetScope sceneScope{};
    Asset::AssetId mesh{}, material{};
};
// Fixed read-only feedback. Ready means qualified display eligibility, not
// scanout. No pointers, dynamic error text, IO or demand ownership is returned.
struct GameVisualObservation final {
    GameVisualState state = GameVisualState::Unavailable;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    std::uint32_t stage = 0;
    std::uint64_t frame = 0, deviceEpoch = 0, surfaceGeneration = 0;
    RuntimeSessionGeneration sessionGeneration = 0;
    World::WorldId world{};
    World::WorldGeneration worldGeneration = 0;
    Asset::AssetScope sceneScope{};
};
class IGameVisualStatus {
public:
    virtual ~IGameVisualStatus() = default;
    // Session-borrowed, owner-thread-only observation; queries admit no work.
    // Invalid queries leave out unchanged. Unbound service is unavailable.
    virtual Core::RuntimeResult Query(const GameVisualQuery&, GameVisualObservation& out) {
        out = {};
        return Core::RuntimeResult::Success();
    }
};
} // namespace JetEngine::EngineRuntime
