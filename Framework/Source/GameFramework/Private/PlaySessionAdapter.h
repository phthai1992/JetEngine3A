#pragma once
#include "PlayGame.h"
#include "PlayWorldState.h"

namespace JetEngine::GameFramework::Detail {
class PlaySessionAdapter final : public EngineRuntime::IGameInstance,
                                 public EngineRuntime::ILevelPreparationHost,
                                 public EngineRuntime::IAdditiveLevelHost {
    friend class PlayWorldState;
    friend struct ComponentDiagnosticTestAccess;
    friend class ::JetEngine::GameFramework::PlayLevelManager;

public:
    PlaySessionAdapter(PlayAccessArena&, AccessKey, Core::Owned<PlayGame>, const PlayLimits&,
                       Core::Owned<IPlayLevelContentSession> content = {},
                       EngineRuntime::SourceBootOptions boot = {}, std::size_t contentMetadata = 0);
    ~PlaySessionAdapter() override;
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override;
    World::WorldDesc StartupWorld() const override;
    EngineRuntime::WorldStartupPolicy StartupPolicy() const noexcept override {
        return content_ ? EngineRuntime::WorldStartupPolicy::Deferred
                        : EngineRuntime::WorldStartupPolicy::Eager;
    }
    EngineRuntime::SourceBootOptions StartupContent() const noexcept override {
        return boot_;
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        return arena_.OnOwnerThread() && content_ ? content_->InitialLevels()
                                                  : EngineRuntime::InitialLevelSet{};
    }
    Core::RuntimeResult AdvanceLevelPreparation(const EngineRuntime::LevelPreparationRequest&,
                                                Asset::AssetAccess,
                                                EngineRuntime::LevelOperationStatus&) override;
    Core::RuntimeResult AdvanceOpeningPreparation(const EngineRuntime::ContentOpeningRequest&,
                                                  Asset::AssetAccess,
                                                  EngineRuntime::LevelOperationStatus&) override;
    EngineRuntime::GameCleanupResult
    FinishOpeningPreparation(const EngineRuntime::ContentOpeningRequest&, bool) override;
    Core::RuntimeResult OnInitialLevelOpening(World::World&, World::LevelId,
                                              std::uint32_t) override;
    Core::RuntimeResult OnInitialLevelGroups(World::World&,
                                             const std::array<World::LevelId, 16>&) override;
    Core::RuntimeResult OnInitialPopulationPrepared(World::World&) override;
    Core::RuntimeResult OnInitialPopulationReady(World::World&) override;
    Core::RuntimeResult OnAdditiveLevelOpening(World::World&, World::LevelId,
                                               std::uint32_t) override;
    Core::RuntimeResult OnAdditiveLevelReady(World::World&, World::LevelId) override;
    EngineRuntime::GameCleanupResult OnLevelClosingChecked(World::World&, World::LevelId,
                                                           bool) override;
    EngineRuntime::GameCleanupResult OnLevelReleaseChecked(World::World&, World::LevelId) override;
    EngineRuntime::GameCleanupResult
    CancelLevelPreparation(EngineRuntime::ContentOperationId) override;
    EngineRuntime::ContentMemoryStatistics ContentMemory() const noexcept override {
        if (!arena_.OnOwnerThread())
            return {};
        auto s = content_ ? content_->ContentMemory() : EngineRuntime::ContentMemoryStatistics{};
        s.nativeRequested = world_.nativeBytes_ + world_.reservedModelBytes_;
        s.nativeReserved = world_.nativeBytes_ + world_.reservedModelBytes_;
        s.frameworkMetadata = world_.metadataBytes_;
        return s;
    }
    void OnLevelAssetScope(World::LevelId id, Asset::AssetAccess a) override {
        if (arena_.OnOwnerThread() && id.index < 16)
            world_.levelAssets_[id.index] = a;
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&,
                                       Asset::AssetAccess) override;
    Core::RuntimeResult OnWorldReady(World::World&) override;
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override;
    EngineRuntime::GameCleanupResult
    OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess,
                   EngineRuntime::WorldCloseReason) override;
    EngineRuntime::GameCleanupResult OnShutdown() override;
    EngineRuntime::ILevelPreparationHost* QueryLevelPreparationHost() noexcept override {
        return this;
    }
    EngineRuntime::IAdditiveLevelHost* QueryAdditiveLevelHost() noexcept override {
        return this;
    }
    EngineRuntime::ViewpointDesc CurrentViewpoint() const override;
    PlayWorld IssuedWorld() const noexcept {
        return world_.IssuedView();
    }
    bool IsMainOpeningLevel(World::LevelId level) const noexcept;
    PlayLevelManager IssuedManager(ObjectRuntime::ObjectId extra = {}) const noexcept;
    Core::RuntimeResult RegisterType(const ObjectRuntime::ClassInfo& info, bool component = false) {
        return world_.RegisterType(info, component);
    }
    Core::RuntimeResult RequestLevel(PlayLevelDesc);
    PlayContentResult OpenWorld(Asset::AssetId);
    Core::RuntimeResult StartupStatus(PlayStartupStatus&) const;
    Core::RuntimeResult RequestStatus(PlayContentRequestId, PlayLevelStatus&) const;
    Core::RuntimeResult ContentStatistics(PlayContentStatistics&) const;
    Core::RuntimeResult ContentRetention(PlayContentRetention&) const;
    Core::RuntimeResult TrimContentCache();
    Core::RuntimeResult Diagnostic(const char*, const char*, bool critical = false);
    static std::size_t RequestedBytes(const PlayLimits& limits) noexcept {
        MetadataLayout layout;
        layout.Array<PlaySessionAdapter>(1);
        layout.Add(1, PlayWorldState::ArrayBytes(limits), alignof(std::max_align_t));
        return layout.Bytes();
    }

private:
    template <class F>
    Core::RuntimeResult InvokeLevel(World::LevelId id, Stage stage, F&& call,
                                    bool terminal = false) {
        return Invoke(
            world_.key_, stage,
            [&] {
                LevelCeiling ceiling(arena_, world_.key_, world_.levelKeys_[id.index], true);
                return call();
            },
            terminal);
    }
    Core::RuntimeResult FlushLevel();
    void DiscardLevel() noexcept;
    Core::RuntimeResult FailStep(const Core::RuntimeResult&);
    template <class F>
    Core::RuntimeResult Invoke(const AccessKey& key, Stage stage, F&& call, bool terminal = false) {
        Invocation invocation(
            arena_, key, stage,
            world_.engine_ ? &EngineRuntime::SessionInput(*world_.engine_) : nullptr, terminal);
        if (!invocation.Result())
            return invocation.Result();
        try {
            return call();
        } catch (...) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Play.GameHook", "Game callback threw.");
        }
    }
    PlayAccessArena& arena_;
    AccessKey sessionKey_;
    PlayWorldState world_;
    Core::Owned<PlayGame> game_;
    Core::Owned<IPlayLevelContentSession> content_;
    Asset::AssetAccess openingAssets_{};
    bool entered_ = false, sessionReleased_ = false, shutdownAttempted_ = false,
         shutdownReady_ = false, providerCloseRetained_ = false;
    FailureSummary shutdownFailure_{}, fatalFailure_{};
    std::optional<PlayLevelDesc> pendingLevel_;
    std::uint64_t levelOriginWorld_ = 0, levelOriginGeneration_ = 0;
    bool committed_ = false;
    // Session-owned: never reset by World Bind/Unbind/travel.
    std::uint64_t nextComponentFailureSerial_ = 1;
    EngineRuntime::SourceBootOptions boot_{};
    std::size_t baseMetadata_ = 0;
    std::array<PlayLevelInstanceInfo, 16> levelInfo_{};
    std::array<bool, 16> setupEntered_{}, levelReadyAttempted_{}, levelCloseAttempted_{};
    StartupViewSelection startupViewpoint_{};
    EngineRuntime::InitialLevelSet activeDeclarations_{};
    Asset::AssetId preparingWorld_{}, activeWorldAsset_{};
    EngineRuntime::ContentOpeningRequest preparingOpening_{}, activeOpening_{};
};
}
