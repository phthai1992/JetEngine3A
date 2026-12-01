#pragma once

#include "EntityId.h"
#include "LevelTransitionTypes.h"
#include "ObjectAccess.h"
#include "RuntimeLifecycleTypes.h"
#include "RuntimeResult.h"
#include "WorldDesc.h"
#include "AssetSessionService.h"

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
}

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
struct GameCleanupResult final {
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    // False retains backing ownership. A failure with true still releases
    // safely and must remain observable to the caller.
    bool releaseReady = true;
};

// Restricted session object access and the explicit class registry. Values are
// session-bound borrows; clients cannot recover store control or apply releases.
[[nodiscard]] ObjectRuntime::ObjectAccess SessionObjects(EngineRuntime& engine) noexcept;
[[nodiscard]] ObjectRuntime::ClassRegistry& SessionClasses(EngineRuntime& engine) noexcept;

// The input sample committed for the frame currently executing, reached from a
// game module. EngineRuntime::CurrentInput() is the same thing; this seat
// exists for the reason the two above it do -- EngineRuntime.h declares a
// graphics surface descriptor by value, so a game project that owns no GPU
// work cannot include it without acquiring a graphics include path ADR-0009
// and the boundary scanner deliberately deny it.
//
// It is not a duplicate of GameUpdateContext::input. That reference is handed
// to the update callback only; this one answers the same question from any
// callback the session drives -- CurrentViewpoint(), which runs in a different
// phase of the same frame, most of all. Two readers in two phases observing
// identical values is what makes the frame's input immutable in fact rather
// than by comment (FR-009, contract C10).
//
// **Borrowed for the frame**: owned by the session, valid for the frame that
// committed it, never to be retained past it, frame thread only (contract
// C11).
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
};

// Narrow, graphics-free seat for game-authored diagnostic events. A game owns
// state the engine host cannot see -- an entity identity belongs to the game
// that created it -- so anything only the game can observe has to be emitted
// from the game side rather than sampled from outside. Implemented by the
// engine; borrowed for the callback that hands it over and never retained
// beyond it. `stage` and `message` are copied by the recorder; neither pointer
// is retained. Without a recorder or an explicitly supplied session observer,
// recording is a no-op. An optional observer is borrowed until final shutdown,
// called synchronously on the owner thread, and must not reenter the session.
// It adds no event queue or retention policy; game code needs no config branch.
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

// Which entity the world is seen through is a game rule, so it is reported
// from above the simulation, once per frame during the Extract phase. An
// invalid entity means nothing is drawn this frame -- a defined outcome, not
// a failure. No matrix, no render extent, no builder, and no graphics type:
// the engine resolves this report against the current render extent itself.
struct ViewpointDesc final {
    World::EntityId entity{};
    float verticalFovRadians = 1.0F;
    float nearPlane = 0.1F;
    float farPlane = 1000.0F;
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

// The single seat a game project implements: the play session. It brackets
// every World the game opens and is the only place where state that must
// survive a World change may be stored. A game must not create, destroy, or
// sequence a World itself, and must not assume a World exists at any given
// moment -- CurrentWorld() may be null. This contract exposes no graphics
// device, frame, command-recording, or presentation-surface type; rendering
// is an engine concern (see EngineRuntime/README.md for the sample's
// temporary built-in path).
class IGameInstance {
public:
    virtual ~IGameInstance() = default;

    IGameInstance(const IGameInstance&) = delete;
    IGameInstance& operator=(const IGameInstance&) = delete;
    IGameInstance(IGameInstance&&) = delete;
    IGameInstance& operator=(IGameInstance&&) = delete;

    // Optional owner-thread technical sequencing seats. Eager compatibility is
    // the default. Deferred Initialize admits preparation, without a World;
    // the owner calls these at WorldTransition and publishes after readiness.
    virtual WorldStartupPolicy StartupPolicy() const noexcept {
        return WorldStartupPolicy::Eager;
    }
    virtual SourceBootOptions StartupContent() const noexcept {
        return {};
    }
    virtual InitialLevelSet InitialLevels() const noexcept {
        return {};
    }
    virtual Core::RuntimeResult AdvanceLevelPreparation(const LevelPreparationRequest&,
                                                        Asset::AssetAccess, LevelOperationStatus&) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Game.LevelPrepare", "No Level preparation adapter.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    // Opening borrows are owner-thread calls at WorldTransition, before old close.
    // World-root defaults delegate legacy seats; Level roots explicitly opt in.
    virtual Core::RuntimeResult AdvanceOpeningPreparation(const ContentOpeningRequest& request,
                                                          Asset::AssetAccess access,
                                                          LevelOperationStatus& status) {
        if (request.rootKind != ContentRootKind::WorldDocument)
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::Unsupported, "Game.RootPrepare",
                "No Level-root opening adapter.", Core::RuntimeResultSeverity::Recoverable);
        return AdvanceLevelPreparation({request.operation, request.world, {}, LevelTarget::Active},
                                       access, status);
    }
    virtual Core::RuntimeResult QueryLevelOperation(ContentOperationId,
                                                    LevelOperationStatus&) const {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "Game.LevelStatus",
                                            "No matching operation.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult OnLevelOpening(World::World&, World::LevelId) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Game.LevelOpening", "No Level adapter.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    // Additive seats are call borrows at WorldTransition. No BeginPlay/World
    // ready notification is repeated. Release is polled after native apply.
    virtual Core::RuntimeResult OnAdditiveLevelOpening(World::World& w, World::LevelId id,
                                                       std::uint32_t) {
        return OnLevelOpening(w, id);
    }
    virtual Core::RuntimeResult OnAdditiveLevelReady(World::World&, World::LevelId) {
        return Core::RuntimeResult::Success();
    }
    virtual GameCleanupResult CancelLevelPreparation(ContentOperationId) {
        return {};
    }
    virtual ContentMemoryStatistics ContentMemory() const noexcept {
        return {};
    }
    // World preflight owns no simulation. Cancellation/commit drains its plan
    // storage separately from the active World's population and declarations.
    virtual GameCleanupResult FinishWorldPreparation(ContentOperationId id, bool committed) {
        return committed ? GameCleanupResult{} : CancelLevelPreparation(id);
    }
    // Preserve the exact root/attempt through commit, cancellation and cleanup retry.
    // False releaseReady retains provider storage and blocks reuse/native progress.
    virtual GameCleanupResult FinishOpeningPreparation(const ContentOpeningRequest& request,
                                                       bool committed) {
        return request.rootKind == ContentRootKind::WorldDocument
                   ? FinishWorldPreparation(request.operation, committed)
                   : CancelLevelPreparation(request.operation);
    }
    virtual GameCleanupResult OnLevelReleaseChecked(World::World&, World::LevelId) {
        return {};
    }
    virtual GameCleanupResult OnLevelClosingChecked(World::World& w, World::LevelId id, bool) {
        return OnLevelClosingChecked(w, id);
    }
    virtual Core::RuntimeResult OnInitialLevelOpening(World::World& w, World::LevelId id,
                                                      std::uint32_t) {
        return OnLevelOpening(w, id);
    }
    // Reserve every managed binding/scope before any initial constructor.
    virtual Core::RuntimeResult OnInitialLevelGroups(World::World&,
                                                     const std::array<World::LevelId, 16>&) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnInitialPopulationPrepared(World::World&) {
        return Core::RuntimeResult::Success();
    }
    // After all Start callbacks and the owner's placement settlement, still
    // before atomic publication. Eager consumers keep their existing seat.
    virtual Core::RuntimeResult OnInitialPopulationReady(World::World&) {
        return Core::RuntimeResult::Success();
    }
    virtual GameCleanupResult OnLevelClosingChecked(World::World&, World::LevelId) {
        return {Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                             "Game.LevelClosing", "No Level cleanup adapter.",
                                             Core::RuntimeResultSeverity::Recoverable),
                false};
    }

    // Once, after required engine services are available and before any World
    // exists. A failure prevents World opening and is followed by reverse-order
    // cleanup of completed stages.
    [[nodiscard]] virtual Core::RuntimeResult OnInit(const GameInstanceContext& context) = 0;

    // Once, immediately after OnInit. Returns the descriptor of the first
    // World to open. An unusable descriptor is a named startup failure.
    [[nodiscard]] virtual World::WorldDesc StartupWorld() const = 0;
    // Called immediately before OnWorldOpening with the newly opened scope.
    // The seat stays session-borrowed, but this scope expires on World close.
    virtual void OnWorldAssetScope(Asset::AssetAccess) {
    }
    virtual void OnLevelAssetScope(World::LevelId, Asset::AssetAccess) {
    }

    // Once per World, while it is in phase Created. Everything the World needs
    // at open must exist before begin-play; nothing is populated after
    // begin-play as part of World opening. `world` is borrowed for this
    // callback only.
    [[nodiscard]] virtual Core::RuntimeResult OnWorldOpening(World::World& world,
                                                             const World::WorldDesc& desc) = 0;

    // Once per World, after end-play and before destruction. Must be
    // idempotent and safe after a partial open. `world` is borrowed for this
    // callback only.
    virtual void OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess) noexcept {
    }

    // After native BeginPlay/settlement, before publication. World is a
    // callback borrow. Failure takes checked startup rollback.
    [[nodiscard]] virtual Core::RuntimeResult OnWorldReady(World::World&) {
        return Core::RuntimeResult::Success();
    }
    // Close capability expires on return. An exception cannot certify safety.
    // Defaults delegate legacy hooks exactly once; managed adapters latch their
    // own author attempts and retry only unfinished internal cleanup.
    [[nodiscard]] virtual GameCleanupResult
    OnWorldClosingChecked(World::World& world, ObjectRuntime::ObjectCloseAccess access,
                          WorldCloseReason) {
        OnWorldClosing(world, access);
        return {};
    }

    // Optional game-global update, after the World tick. Runs even when no
    // World is playing. The default implementation does nothing.
    [[nodiscard]] virtual Core::RuntimeResult OnTick(const GameUpdateContext&) {
        return Core::RuntimeResult::Success();
    }

    // Asked exactly once per frame, during the Extract phase, while a World
    // is playing. The default reports an invalid entity, so a game that
    // draws nothing and a headless host both remain valid. When Framework
    // gains its object layer, this is the question its viewpoint-owning
    // object answers -- the seam does not move.
    [[nodiscard]] virtual ViewpointDesc CurrentViewpoint() const {
        return {};
    }

    // Once, during final teardown, after the last World is destroyed. Must be
    // idempotent.
    virtual void OnShutdown() noexcept {
    }
    [[nodiscard]] virtual GameCleanupResult OnShutdownChecked() {
        OnShutdown();
        return {};
    }

protected:
    IGameInstance() = default;
};

using GameInstancePtr = Core::Owned<IGameInstance>;
using GameInstanceFactory = GameInstancePtr (*)();

} // namespace JetEngine::EngineRuntime
