#pragma once
// @je-contract: Docs/Architecture/Contracts/gameplay-lifecycle.md | @je-adr: 0024, 0036, 0040

#include "AssetSessionService.h"
#include "EntityId.h"
#include "ILevelHostContracts.h"
#include "ObjectAccess.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"
#include "SubsystemRegistry.h"
#include "WorldDesc.h"

#include <cstdint>

namespace JetEngine::Application {
struct FrameTime;
struct InputSnapshot;
} // namespace JetEngine::Application

namespace JetEngine::World {
class World;
} // namespace JetEngine::World

namespace JetEngine::Asset {
class ProjectContentLoader;
struct ProjectContentDesc;
} // namespace JetEngine::Asset

namespace JetEngine::ObjectRuntime {
class ClassRegistry;
class ObjectTable;
} // namespace JetEngine::ObjectRuntime

namespace JetEngine::EngineRuntime {

class EngineRuntime;
class IGameDiagnosticSink;
class IGameVisualStatus;
class IGameMeshSelectionAccess;

enum class WorldCloseReason { Replaced, SessionEnded, StartupFailed };

// Restricted session object access and the explicit class registry. Values are
// session-bound borrows; clients cannot recover store control or apply releases.
[[nodiscard]] ObjectRuntime::ObjectAccess SessionObjects(EngineRuntime& engine) noexcept;
[[nodiscard]] ObjectRuntime::ClassRegistry& SessionClasses(EngineRuntime& engine) noexcept;

// The input sample committed for the frame currently executing, reached from a
// game module. Borrowed for the frame, frame thread only.
[[nodiscard]] const Application::InputSnapshot& SessionInput(EngineRuntime& engine) noexcept;

// Borrowed for the play session's whole life (OnInit..OnShutdown); must not be
// destroyed or retained beyond it. `engine` exists so a game can request a
// World transition (EngineRuntime::RequestOpenWorld) from inside its own
// callbacks.
struct GameInstanceContext final {
    RuntimeSessionGeneration sessionGeneration = 0;
    EngineRuntime& engine;
    Asset::ProjectContentLoader* content = nullptr;
    const Asset::ProjectContentDesc* startupContent = nullptr;
    Asset::AssetAccess assets{};
    // Read-only context values; sinks are session borrows and never owned.
    std::uint64_t objectDomain = 0;
    IGameDiagnosticSink* diagnostics = nullptr;
    IGameVisualStatus* visualStatus = nullptr;
    IGameMeshSelectionAccess* meshSelections = nullptr;
    const SubsystemRegistry* subsystems = nullptr;

    template <typename T>
    [[nodiscard]] T* Subsystem(SubsystemSlotId slot) const noexcept {
        return subsystems != nullptr ? subsystems->Get<T>(slot) : nullptr;
    }

    template <typename T>
    [[nodiscard]] T* FindSubsystem(std::string_view name) const noexcept {
        return subsystems != nullptr ? subsystems->Find<T>(name) : nullptr;
    }
};

// Narrow, graphics-free seat for game-authored diagnostic events.
class IGameDiagnosticSink {
public:
    virtual ~IGameDiagnosticSink() = default;

    IGameDiagnosticSink(const IGameDiagnosticSink&) = delete;
    IGameDiagnosticSink& operator=(const IGameDiagnosticSink&) = delete;

    virtual void Record(const char* stage, const char* message) noexcept = 0;
    // Required bounded witness groups bypass automatic Release sampling.
    virtual void RecordCritical(const char* stage, const char* message) noexcept {
        Record(stage, message);
    }

protected:
    IGameDiagnosticSink() = default;
};

// Which entity the world is seen through is a game rule, reported once per
// frame during the Extract phase.
struct ViewpointDesc final {
    World::EntityId entity{};
    float verticalFovRadians = 1.0F;
    float nearPlane = 0.1F;
    float farPlane = 1000.0F;
    float exposureEv100 = 13.5F;
};

// Borrowed for one OnTick callback only.
struct GameUpdateContext final {
    const Application::FrameTime& time;
    const Application::InputSnapshot& input;
    // The World being played this frame, or null when none is -- a game must
    // not assume one exists. Borrowed for this callback only; never stored.
    World::World* world = nullptr;
    // Borrowed for this callback only; never null while the engine drives it.
    IGameDiagnosticSink* diagnostics = nullptr;
    Asset::AssetAccess assets{};
};

// Narrow core play-session contract (ADR-0036). Brackets every World the game
// opens and is the only place where state surviving a World change may live.
// Optional deferred-preparation and additive-level capabilities are queried via
// QueryLevelPreparationHost() / QueryAdditiveLevelHost().
class IGameInstance {
public:
    virtual ~IGameInstance() = default;

    IGameInstance(const IGameInstance&) = delete;
    IGameInstance& operator=(const IGameInstance&) = delete;
    IGameInstance(IGameInstance&&) = delete;
    IGameInstance& operator=(IGameInstance&&) = delete;

    // Once, after required engine services are available and before any World
    // exists. A failure prevents World opening and triggers reverse rollback.
    [[nodiscard]] virtual Core::RuntimeResult OnInit(const GameInstanceContext& context) = 0;

    // Once, immediately after OnInit (or deferred opening). Returns the
    // descriptor of the first World to open.
    [[nodiscard]] virtual World::WorldDesc StartupWorld() const = 0;

    // Once per World, while it is in phase Created. `world` and `worldAssets`
    // are borrowed for this World's lifetime (`worldAssets` expires on close).
    [[nodiscard]] virtual Core::RuntimeResult OnWorldOpening(World::World& world,
                                                             const World::WorldDesc& desc,
                                                             Asset::AssetAccess worldAssets) = 0;

    // After native BeginPlay/settlement, before publication. Failure triggers
    // checked startup rollback.
    [[nodiscard]] virtual Core::RuntimeResult OnWorldReady(World::World&) {
        return Core::RuntimeResult::Success();
    }

    // Optional game-global update, after the World tick. Runs even when no
    // World is playing.
    [[nodiscard]] virtual Core::RuntimeResult OnTick(const GameUpdateContext&) {
        return Core::RuntimeResult::Success();
    }

    // Once per World, after end-play and before destruction. Must be
    // idempotent and safe after a partial open. Returning releaseReady = false
    // retains backing ownership for explicit retry.
    [[nodiscard]] virtual GameCleanupResult OnWorldClosing(World::World&,
                                                           ObjectRuntime::ObjectCloseAccess,
                                                           WorldCloseReason) {
        return {};
    }

    // Asked once per frame during Extract while a World is playing.
    [[nodiscard]] virtual ViewpointDesc CurrentViewpoint() const {
        return {};
    }

    // Once, during final teardown, after the last World is destroyed. Must be
    // idempotent. Returning releaseReady = false retains ownership for retry.
    [[nodiscard]] virtual GameCleanupResult OnShutdown() {
        return {};
    }

    // Optional ISP capability queries (ADR-0036). Return nullptr when unused.
    [[nodiscard]] virtual ILevelPreparationHost* QueryLevelPreparationHost() noexcept {
        return nullptr;
    }

    [[nodiscard]] virtual IAdditiveLevelHost* QueryAdditiveLevelHost() noexcept {
        return nullptr;
    }

protected:
    IGameInstance() = default;
};

using GameInstancePtr = Core::Owned<IGameInstance>;
using GameInstanceFactory = GameInstancePtr (*)();

} // namespace JetEngine::EngineRuntime
