#pragma once
#include "WorldDocument.h"
#include "PreparedLevel.h"
namespace JetEngine::SceneFramework::Detail {
class LevelContentSession final : public GameFramework::IPlayLevelContentSession {
public:
    LevelContentSession(GameFramework::PlayPlanStorage, const Asset::ProjectContentDesc&,
                        const WorldTypeRegistry&, GameFramework::PlayLimits);
    Core::RuntimeResult Configure(GameFramework::PlayTypeRegistry&) override;
    Core::RuntimeResult PrepareStartup(Asset::AssetId, Asset::AssetAccess,
                                       EngineRuntime::LevelOperationStatus&) override;
    Core::RuntimeResult PrepareWorld(const GameFramework::PlayContentAttempt&, Asset::AssetAccess,
                                     EngineRuntime::LevelOperationStatus&) override;
    EngineRuntime::GameCleanupResult FinishWorld(EngineRuntime::ContentOperationId, bool) override;
    Core::RuntimeResult PrepareOpening(const EngineRuntime::ContentOpeningRequest&,
                                       Asset::AssetAccess,
                                       EngineRuntime::LevelOperationStatus&) override;
    EngineRuntime::GameCleanupResult FinishOpening(const EngineRuntime::ContentOpeningRequest& r,
                                                   bool committed) override {
        return FinishWorld(r.operation, committed);
    }
    Core::RuntimeResult HoldLevel(std::uint32_t, Asset::AssetAccess) override;
    void ReleaseResident(std::uint32_t) noexcept override;
    EngineRuntime::ContentMemoryStatistics ContentMemory() const noexcept override {
        EngineRuntime::ContentMemoryStatistics s;
        s.planCurrent = pool_.UsedBytes();
        s.planPeak = pool_.PeakBytes();
        s.planReserved = 4 * 1024 * 1024;
        for (unsigned i = 0; i < 4; ++i)
            s.retainedOwners += plans_[i] || attempts_[i].id.IsValid();
        return s;
    }
    std::string_view WorldName() const noexcept override {
        return {world_.name.data(), world_.nameBytes};
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override;
    Core::RuntimeResult Populate(std::uint32_t, GameFramework::PlayLevel,
                                 GameFramework::PlayViewpoint&) override;
    Core::RuntimeResult PopulateWithViewSelection(std::uint32_t, GameFramework::PlayLevel,
                                                  GameFramework::StartupViewSelection&) override;
    Core::RuntimeResult ComposeObject(GameFramework::PlayLevel, GameFramework::PlayObjectRef,
                                      GameFramework::ComponentBuilder&) override;
    Core::RuntimeResult
    CompositionRequirements(std::uint32_t, GameFramework::CompositionRequirements&) const override;
    void ReleaseStartup() noexcept override;
    Core::RuntimeResult PrepareLevel(const GameFramework::PlayContentAttempt&, Asset::AssetAccess,
                                     EngineRuntime::LevelOperationStatus&) override;
    EngineRuntime::GameCleanupResult ReleaseLevel(EngineRuntime::ContentOperationId) override;
    Core::RuntimeResult PopulationRequirements(std::uint32_t, std::uint32_t&,
                                               std::size_t&) const override;
    Core::RuntimeResult DescribePreparedModels(std::uint32_t, std::uint32_t&) const override;
    Core::RuntimeResult FindPreparedModel(std::uint32_t, Asset::AssetId,
                                          GameFramework::PreparedModelInfo&) const override;
    Core::RuntimeResult DescribePreparedModelAt(std::uint32_t, std::uint32_t,
                                                GameFramework::PreparedModelInfo&) const override;
    Core::RuntimeResult ReservePreparedModelBatch(std::uint32_t, std::uint32_t,
                                                  const GameFramework::PlayModelDesc&,
                                                  GameFramework::CompositionRequirements&,
                                                  std::uint64_t&) override;
    Core::RuntimeResult
    ComposePreparedModelNode(std::uint64_t, std::uint32_t, GameFramework::ModelNodeKey&,
                             std::int32_t&, Math::Transform&, bool&, bool&,
                             GameFramework::PlayMeshSectionsSettings&) const override;
    Core::RuntimeResult FinishPreparedModelBatch(std::uint64_t) override;
    Core::RuntimeResult CancelPreparedModelBatch(std::uint64_t) override;
    Core::RuntimeResult
    DescribePreparedSectionedMesh(std::uint32_t, Asset::AssetId,
                                  GameFramework::PlayMeshSectionsSettings&) const override;
    EngineRuntime::GameCleanupResult CloseChecked() override;

private:
    void ReleaseDemands() noexcept;
    struct MeshPreflight final {
        std::array<Asset::AssetId, 64> ids{};
        std::array<Asset::ContentKey, 64> expectedKeys{};
        std::array<bool, 64> hasExpectedKey{};
        std::array<bool, 64> requireSectioned{};
        std::array<Asset::AssetDemand, 64> demands{};
        std::uint32_t count = 0;
        std::uint64_t resolvedMask = 0;
    };
    struct ModelPreflight final {
        std::array<Asset::AssetId, 64> ids{};
        std::array<Asset::AssetDemand, 64> demands{};
        std::uint32_t count = 0;
        std::uint64_t decodedMask = 0;
        std::uint64_t claimedMask = 0;
    };
    struct EnvironmentPreflight final {
        std::array<Asset::AssetId, 64> ids{};
        std::array<Asset::AssetDemand, 64> demands{};
        std::uint32_t count = 0;
        std::uint64_t readyMask = 0;
    };
    const Asset::ProjectContentDesc& catalog_;
    const WorldTypeRegistry& registry_;
    PlanPool pool_;
    PreparedModelStore modelStore_{pool_, catalog_};
    GameFramework::PlayLimits limits_{};
    WorldDocument world_{};
    Asset::AssetId worldId_{};
    Asset::AssetAccess access_{};
    Asset::AssetDemand rootDemand_{};
    std::array<Asset::AssetDemand, 4> demands_{};
    ModelPreflight startupModels_{};
    MeshPreflight startupMeshes_{};
    EnvironmentPreflight startupEnvs_{};
    std::array<Core::Owned<PreparedLevel>, 4> plans_{};
    std::array<std::uint32_t, 4> slots_{};
    std::uint32_t required_ = 0;
    bool rootReady_ = false, failed_ = false, complete_ = false;
    Core::RuntimeResult error_ = Core::RuntimeResult::Success();
    struct Attempt {
        EngineRuntime::ContentOperationId id{};
        Asset::AssetId asset{};
        Asset::AssetAccess access{};
        Asset::AssetDemand demand{};
        std::array<Asset::AssetDemand, 128> dependencies{};
        Core::Owned<PreparedLevel> pendingPlan{};
        ModelPreflight models{};
        MeshPreflight meshes{};
        EnvironmentPreflight environments{};
    };
    // Per-slot qualification only; never an asset tombstone or retained owner.
    std::array<EngineRuntime::ContentOperationId, 16> latest_{};
    std::array<Attempt, 4> attempts_{};
    bool startupReleased_ = false;
    WorldDocument committedWorld_{};
    Asset::AssetId committedWorldId_{};
    EngineRuntime::ContentOperationId startupAttempt_{};
    EngineRuntime::ContentRootKind rootKind_ = EngineRuntime::ContentRootKind::WorldDocument,
                                   committedRootKind_ =
                                       EngineRuntime::ContentRootKind::WorldDocument;
    struct Resident {
        Asset::AssetAccess access{};
        std::array<Asset::AssetDemand, 129> demands{};
    };
    std::array<Resident, 16> resident_{};
    std::array<std::uint32_t, 16> slotGenerations_{};
};
}
