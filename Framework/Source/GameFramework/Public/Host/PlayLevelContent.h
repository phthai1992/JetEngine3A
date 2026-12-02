#pragma once
#include "IGameInstanceSource.h"
#include "AssetSessionService.h"
#include "PlayTypeRegistry.h"
#include "PlayLevel.h"
#include "ComponentBuilder.h"
namespace JetEngine::GameFramework {
// Copied initial selection. Empty component means the compatible owner/lens
// lane; a copied key is resolved only after composition and Start.
enum class StartupViewKind : std::uint8_t { None, LegacyOwner, ComponentKey };
struct StartupViewSelection {
    StartupViewKind kind = StartupViewKind::None;
    PlayViewpoint viewpoint{};
    ComponentKey component{};
};
struct CompositionRequirements {
    std::uint32_t owners = 0, components = 0;
    std::size_t ownerBytes = 0, componentBytes = 0;
};
// Application-owned storage, borrowed by a fresh provider until its checked
// close. All plan/config/scratch blocks and their overhead fit this reservation.
// No worker may retain this borrow after provider drain; owner thread only.
struct PlayPlanStorage {
    std::uint8_t* data = nullptr;
    std::size_t size = 0;
};
struct PlayContentAttempt {
    Asset::AssetId world{}, level{};
    EngineRuntime::ContentOperationId operation{};
    EngineRuntime::ContentRootKind rootKind = EngineRuntime::ContentRootKind::WorldDocument;
    EngineRuntime::LevelTarget target = EngineRuntime::LevelTarget::Active;
};
struct PlayModelObjectFactory {
    const ObjectRuntime::ClassInfo* type = nullptr;
    Core::Owned<ObjectRuntime::Object> (*factory)(void*) = nullptr;
};

// Narrow ISP host interface for level/world opening preparation & residency (<= 12 virtuals).
class IPlayLevelPreparationSession {
public:
    virtual ~IPlayLevelPreparationSession() = default;
    virtual Core::RuntimeResult PrepareStartup(Asset::AssetId, Asset::AssetAccess,
                                               EngineRuntime::LevelOperationStatus&) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Play.Content.Startup", "No startup provider.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    virtual void ReleaseStartup() noexcept {
    }
    virtual Core::RuntimeResult PrepareWorld(const PlayContentAttempt& a, Asset::AssetAccess access,
                                             EngineRuntime::LevelOperationStatus& status) {
        return PrepareStartup(a.world, access, status);
    }
    virtual EngineRuntime::GameCleanupResult FinishWorld(EngineRuntime::ContentOperationId, bool) {
        ReleaseStartup();
        return {};
    }
    // Owner-thread call borrows at the native opening boundary. Legacy defaults
    // preserve World semantics; Level-root providers explicitly implement prepare
    // and finish, retaining charged storage until releaseReady acknowledgement.
    virtual Core::RuntimeResult PrepareOpening(const EngineRuntime::ContentOpeningRequest& r,
                                               Asset::AssetAccess access,
                                               EngineRuntime::LevelOperationStatus& status) {
        if (r.rootKind != EngineRuntime::ContentRootKind::WorldDocument)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                                "Play.Content.Root", "No Level-root provider.",
                                                Core::RuntimeResultSeverity::Recoverable);
        return PrepareWorld({r.world, {}, r.operation}, access, status);
    }
    virtual EngineRuntime::GameCleanupResult
    FinishOpening(const EngineRuntime::ContentOpeningRequest& r, bool committed) {
        if (r.rootKind == EngineRuntime::ContentRootKind::WorldDocument)
            return FinishWorld(r.operation, committed);
        ReleaseStartup();
        return {};
    }
    virtual Core::RuntimeResult HoldLevel(std::uint32_t, Asset::AssetAccess) {
        return Core::RuntimeResult::Success();
    }
    virtual void ReleaseResident(std::uint32_t) noexcept {
    }
    // Declared-slot attempt, scoped to one native preparation. Status/payloads
    // are copied or call-borrowed; ReleaseLevel drops only that attempt's plan.
    virtual Core::RuntimeResult PrepareLevel(const PlayContentAttempt& a, Asset::AssetAccess access,
                                             EngineRuntime::LevelOperationStatus&) {
        return Prepare(a, access);
    }
    virtual EngineRuntime::GameCleanupResult ReleaseLevel(EngineRuntime::ContentOperationId id) {
        auto r = Cancel(id);
        return {r, bool(r)};
    }
    virtual Core::RuntimeResult Prepare(const PlayContentAttempt&, Asset::AssetAccess) {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::Unsupported, "Play.Content.Prepare",
            "No content preparation provider.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult Cancel(EngineRuntime::ContentOperationId) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Play.Content.Cancel", "No content attempt.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
};

// Narrow ISP host interface for prepared model & sectioned-mesh queries (<= 10 virtuals).
class IPlayPreparedModelSession {
public:
    virtual ~IPlayPreparedModelSession() = default;
    virtual Core::RuntimeResult DescribePreparedModels(std::uint32_t,
                                                       std::uint32_t& outCount) const {
        outCount = 0;
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Play.Content.Models", "No prepared model provider.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult FindPreparedModel(std::uint32_t, Asset::AssetId,
                                                  GameFramework::PreparedModelInfo&) const {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Play.Content.Models", "No prepared model provider.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult DescribePreparedModelAt(std::uint32_t, std::uint32_t,
                                                        GameFramework::PreparedModelInfo&) const {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Play.Content.Models", "No prepared model provider.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult ReservePreparedModelBatch(std::uint32_t, std::uint32_t,
                                                          const GameFramework::PlayModelDesc&,
                                                          GameFramework::CompositionRequirements&,
                                                          std::uint64_t&) {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::Unsupported, "Play.Content.ModelReserve",
            "No prepared model composition provider.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult
    ComposePreparedModelNode(std::uint64_t, std::uint32_t, GameFramework::ModelNodeKey&,
                             std::int32_t&, Math::Transform&, bool&, bool&,
                             GameFramework::PlayMeshSectionsSettings&) const {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::Unsupported, "Play.Content.ModelCompose",
            "No prepared model composition provider.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult FinishPreparedModelBatch(std::uint64_t batchId) {
        return CancelPreparedModelBatch(batchId);
    }
    virtual Core::RuntimeResult CancelPreparedModelBatch(std::uint64_t) {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::Unsupported, "Play.Content.ModelCancel",
            "No prepared model composition provider.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult
    DescribePreparedSectionedMesh(std::uint32_t, Asset::AssetId,
                                  GameFramework::PlayMeshSectionsSettings&) const {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::Unsupported, "Play.Content.MeshSections",
            "No sectioned mesh provider.", Core::RuntimeResultSeverity::Recoverable);
    }
    virtual PlayModelObjectFactory DefaultModelObject() const noexcept {
        return {&GameFramework::PlayObject::StaticClass(),
                &GameFramework::PlayObject::CreateDefaultHostObject};
    }
};

// Core play-level content session (10 own virtuals; composes narrow preparation and prepared-model bases).
class IPlayLevelContentSession : public IPlayLevelPreparationSession,
                                 public IPlayPreparedModelSession {
public:
    ~IPlayLevelContentSession() override = default;
    virtual Core::RuntimeResult Configure(PlayTypeRegistry&) {
        return Core::RuntimeResult::Success();
    }
    virtual std::string_view WorldName() const noexcept {
        return {};
    }
    virtual EngineRuntime::InitialLevelSet InitialLevels() const noexcept {
        return {};
    }
    virtual Core::RuntimeResult Populate(std::uint32_t, PlayLevel, PlayViewpoint&) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Play.Content.Populate", "No saved population.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    virtual Core::RuntimeResult PopulateWithViewSelection(std::uint32_t slot, PlayLevel level,
                                                          StartupViewSelection& selection) {
        auto legacy = selection.viewpoint;
        auto r = Populate(slot, level, legacy);
        if (r) {
            selection = {};
            selection.kind =
                legacy.object.IsValid() ? StartupViewKind::LegacyOwner : StartupViewKind::None;
            selection.viewpoint = legacy;
        }
        return r;
    }
    virtual Core::RuntimeResult ComposeObject(PlayLevel, PlayObjectRef, ComponentBuilder&) {
        return Core::RuntimeResult::Success();
    }
    // Host-only checked codec boundary. Failure aborts initial composition and
    // follows the ordinary certified rollback; it never publishes a partial graph.
    static PlayComponentCreateResult ConstructComponent(
        ComponentBuilder&, const ObjectRuntime::ClassInfo&, const ComponentSpawnDesc&,
        PlayComponentCreateResult (*)(ComponentBuilder&, const ComponentSpawnDesc&, const void*),
        const void*);
    virtual EngineRuntime::ContentMemoryStatistics ContentMemory() const noexcept {
        return {};
    }
    virtual Core::RuntimeResult PopulationRequirements(std::uint32_t, std::uint32_t& count,
                                                       std::size_t& bytes) const {
        count = 0;
        bytes = 0;
        return Core::RuntimeResult::Success();
    }
    // Declared components exclude roots. The adapter adds one mandatory root
    // per owner exactly once, including for old providers.
    virtual Core::RuntimeResult
    CompositionRequirements(std::uint32_t slot, GameFramework::CompositionRequirements& out) const {
        GameFramework::CompositionRequirements next;
        auto r = PopulationRequirements(slot, next.owners, next.ownerBytes);
        if (r)
            out = next;
        return r;
    }
    virtual EngineRuntime::GameCleanupResult CloseChecked() = 0;
};

class IPlayLevelContentFactory {
public:
    virtual ~IPlayLevelContentFactory() = default;
    virtual std::size_t MetadataBytes() const noexcept {
        return 0;
    }
    // Transfer a fresh idle provider on success; no asynchronous work may begin
    // in this factory. Failed/null/throwing provisional outputs are destroyed.
    virtual Core::RuntimeResult CreateSession(PlayPlanStorage,
                                              Core::Owned<IPlayLevelContentSession>& out) = 0;
};
} // namespace JetEngine::GameFramework
