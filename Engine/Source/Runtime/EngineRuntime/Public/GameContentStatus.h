#pragma once
#include "AssetSessionService.h"
#include "MeshSections.h"
#include "RenderContent.h"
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
    RenderCore::RenderSelectionId selection{};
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

struct GameMeshSelectionTicket final {
    std::uint64_t domain = 0;
    std::uint32_t slot = UINT32_MAX;
    std::uint32_t generation = 0;
    [[nodiscard]] constexpr bool IsValid() const noexcept { return domain != 0 && slot != UINT32_MAX && generation != 0; }
};

struct GameMeshSelectionRequest final {
    Asset::AssetScope scope{};
    Asset::AssetId mesh{};
    Asset::ContentKey meshKey{};
    std::uint32_t layoutRevision = 0;
    std::uint32_t slotCount = 0;
    std::uint32_t usedSlotMask = 0;
    std::array<Asset::AssetId, Asset::kMaxMeshSlots> materials{};
    const Asset::MeshSectionsView* layout = nullptr;
};

// EngineRuntime-private adapter seat injected on owner thread before gameplay.
// Renderer calls stay behind the EngineRuntime implementation; no Renderer->EngineRuntime edge.
class IGameMeshSelectionAccess {
public:
    virtual ~IGameMeshSelectionAccess() = default;
    virtual Core::RuntimeResult ReserveSelection(const GameMeshSelectionRequest&, RenderCore::RenderSelectionId&, GameMeshSelectionTicket&) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Engine.Selection.Reserve", "Selection reservation is unsupported until US1.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult CommitSelection(GameMeshSelectionTicket) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Engine.Selection.Commit", "Selection commit is unsupported until US1.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult CancelSelection(GameMeshSelectionTicket) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Engine.Selection.Cancel", "Selection cancel is unsupported until US1.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult ReleaseSelection(Asset::AssetScope, RenderCore::RenderSelectionId) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Engine.Selection.Release", "Selection release is unsupported until US1.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult ReacquireSelection(Asset::AssetScope, RenderCore::RenderSelectionId, GameMeshSelectionTicket&) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Engine.Selection.Reacquire", "Selection reacquire is unsupported until US1.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult QuerySelection(const GameVisualQuery&, GameVisualObservation& out) const {
        out = {};
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Engine.Selection.Query", "Selection query is unsupported until US1.", Core::RuntimeResultSeverity::Recoverable);
    }
};
} // namespace JetEngine::EngineRuntime
