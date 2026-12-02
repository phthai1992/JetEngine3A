#include "Host/PlayApplication.h"
#include "PlayGame.h"
#include "PlayLevelManager.h"
#include "CookedFixtureSource.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "TestFramework.h"
#include <cstring>
#include <type_traits>
namespace {
template <typename GameArg>
JetEngine::EngineRuntime::EngineRuntimeConfig MakeTestRuntimeConfig(
    JetEngine::RenderBackend::IRenderBackend& backend, GameArg&& game,
    JetEngine::EngineRuntime::RuntimeSessionGeneration generation,
    JetEngine::EngineRuntime::RuntimeFailureInjection failureInjection = JetEngine::EngineRuntime::RuntimeFailureInjection{},
    JetEngine::Asset::IAssetByteSource* bytes = nullptr,
    const JetEngine::Asset::ProjectContentDesc* content = nullptr,
    JetEngine::Asset::ProjectContentLimits contentLimits = {},
    JetEngine::EngineRuntime::IGameDiagnosticSink* observer = nullptr,
    std::uint32_t preparationWorkers = 0) {
    JetEngine::EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &backend;
    if constexpr (std::is_base_of_v<JetEngine::EngineRuntime::IGameInstanceSource,
                                    std::remove_cv_t<std::remove_reference_t<GameArg>>>) {
        cfg.gameSource = &game;
    } else {
        cfg.gameFactory = game;
    }
    cfg.sessionGeneration = generation;
    cfg.failureInjection = failureInjection;
    cfg.assetBytes = bytes;
    cfg.startupContent = content;
    cfg.contentLimits = contentLimits;
    cfg.diagnosticObserver = observer;
    cfg.preparationWorkers = preparationWorkers;
    return cfg;
}
} // namespace

using namespace JetEngine;
namespace {
Asset::AssetId ProviderAsset(unsigned v) {
    Asset::AssetId id;
    id.bytes[0] = static_cast<std::uint8_t>(v);
    return id;
}
struct LeaseProbe {
    unsigned created = 0, destroyed = 0, configured = 0, prepared = 0, finished = 0, cancelled = 0,
             released = 0, closed = 0;
    bool loading = false, holdFinish = false, holdRelease = false;
    EngineRuntime::ContentOpeningRequest root{}, finish{}, cancel{};
    GameFramework::PlayContentAttempt stream{};
    EngineRuntime::ContentOperationId releasedId{};
    Asset::AssetScope scope{};
    std::array<Asset::CookedFileDesc, 3> files{};
    Asset::ProjectContentDesc catalog{};
    LeaseProbe() {
        static const char* paths[] = {"Cooked/lease-main.jec", "Cooked/lease-later.jec",
                                      "Cooked/lease-next.jec"};
        for (unsigned i = 0; i < 3; ++i) {
            auto& f = files[i];
            f.path = paths[i];
            f.payload.id = ProviderAsset(i + 1);
            f.payload.key.bytes[0] = f.payload.digest.bytes[0] = static_cast<std::uint8_t>(i + 1);
            f.payload.kind = Asset::AssetKind::LevelDocument;
            f.payload.byteSize = 165;
        }
        JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), nullptr, 0, catalog));
    }
};
class LeaseProvider final : public GameFramework::IPlayLevelContentSession {
public:
    explicit LeaseProvider(LeaseProbe& p) : p_(p) {
        ++p_.created;
    }
    ~LeaseProvider() override {
        ++p_.destroyed;
    }
    Core::RuntimeResult Configure(GameFramework::PlayTypeRegistry&) override {
        ++p_.configured;
        return Core::RuntimeResult::Success();
    }
    std::string_view WorldName() const noexcept override {
        return "Leased root fixture";
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet set;
        set.count = 2;
        set.levels[0].asset = p_.root.level;
        set.levels[0].required = true;
        std::strcpy(set.levels[0].key.data(), "persistent");
        set.levels[1].asset = ProviderAsset(2);
        std::strcpy(set.levels[1].key.data(), "later");
        return set;
    }
    Core::RuntimeResult PrepareOpening(const EngineRuntime::ContentOpeningRequest& r,
                                       Asset::AssetAccess access,
                                       EngineRuntime::LevelOperationStatus& status) override {
        ++p_.prepared;
        p_.root = r;
        p_.scope = access.Scope();
        status.operation = r.operation;
        status.actual = p_.loading ? EngineRuntime::LevelActualState::Loading
                                   : EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult FinishOpening(const EngineRuntime::ContentOpeningRequest& r,
                                                   bool committed) override {
        ++p_.finished;
        p_.finish = r;
        if (!committed) {
            ++p_.cancelled;
            p_.cancel = r;
        }
        return {Core::RuntimeResult::Success(), !p_.holdFinish};
    }
    Core::RuntimeResult PrepareLevel(const GameFramework::PlayContentAttempt& r,
                                     Asset::AssetAccess access,
                                     EngineRuntime::LevelOperationStatus& status) override {
        p_.stream = r;
        p_.scope = access.Scope();
        status.actual = EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Populate(std::uint32_t, GameFramework::PlayLevel,
                                 GameFramework::PlayViewpoint&) override {
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult ReleaseLevel(EngineRuntime::ContentOperationId id) override {
        ++p_.released;
        p_.releasedId = id;
        return {Core::RuntimeResult::Success(), !p_.holdRelease};
    }
    EngineRuntime::ContentMemoryStatistics ContentMemory() const noexcept override {
        EngineRuntime::ContentMemoryStatistics m;
        m.planReserved = 4 * 1024 * 1024;
        m.planPeak = 32;
        m.planCurrent = p_.holdFinish || p_.holdRelease ? 32 : 0;
        m.retainedOwners = m.planCurrent ? 1 : 0;
        return m;
    }
    EngineRuntime::GameCleanupResult CloseChecked() override {
        ++p_.closed;
        return {};
    }

private:
    LeaseProbe& p_;
};
class LeaseFactory final : public GameFramework::IPlayLevelContentFactory {
public:
    explicit LeaseFactory(LeaseProbe& p) : p_(p) {
    }
    std::size_t MetadataBytes() const noexcept override {
        return sizeof(LeaseFactory) + sizeof(LeaseProvider);
    }
    Core::RuntimeResult
    CreateSession(GameFramework::PlayPlanStorage pool,
                  Core::Owned<GameFramework::IPlayLevelContentSession>& out) override {
        if (!pool.data || pool.size != 4 * 1024 * 1024)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "Lease.Pool", "Missing source reservation.");
        out = std::make_unique<LeaseProvider>(p_);
        return Core::RuntimeResult::Success();
    }

private:
    LeaseProbe& p_;
};
class LeaseGame final : public GameFramework::PlayGame {
    Core::RuntimeResult OnFrame(float) override {
        GameFramework::PlayStartupStatus status;
        auto r = StartupStatus(status);
        if (!r)
            return r;
        if (status.rootKind != GameFramework::PlayContentRootKind::LevelDocument ||
            !status.level.IsValid() || status.world.IsValid())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Lease.Observation",
                                                "Level root must not fabricate a World asset.");
        auto world = GetWorld();
        if (world.IsOpen()) {
            GameFramework::PlayLevelStatus level;
            r = GetLevelManager().LevelStatus(ProviderAsset(2), level);
            if (!r)
                return r;
            JET_CHECK(world.LevelStatus("later", level).Code() ==
                      Core::RuntimeResultCode::Unsupported);
            if (level.asset != ProviderAsset(2))
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                    "Lease.Status", "Copied target asset changed.");
            if (level.operation.IsValid()) {
                GameFramework::PlayLevelStatus copied;
                r = RequestStatus(level.operation, copied);
                if (!r)
                    return r;
                if (copied.kind != level.kind || copied.asset != level.asset)
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                        "Lease.Status",
                                                        "Request metadata changed across copying.");
            }
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult
    OnLevelInstanceSetup(GameFramework::PlayLevel,
                         const GameFramework::PlayLevelInstanceInfo& info) override {
        return info.mainLevelAsset.IsValid() && info.levelAsset.IsValid() &&
                       !info.worldAsset.IsValid()
                   ? Core::RuntimeResult::Success()
                   : Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                  "Lease.Instance",
                                                  "Missing explicit main Level identity.");
    }
};
Core::Owned<GameFramework::PlayGame> MakeLeaseGame() {
    return std::make_unique<LeaseGame>();
}
EngineRuntime::SourceBootOptions LeaseBoot(LeaseProbe& p) {
    EngineRuntime::SourceBootOptions boot;
    boot.catalog = &p.catalog;
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    boot.level = ProviderAsset(1);
    return boot;
}
}

JET_TEST(
    "Real application factory lease forwards tagged root finish stream target and retained memory without losing releaseReady") {
    LeaseProbe p;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(GameFramework::CreatePlayApplication(
        MakeLeaseGame, {}, std::make_unique<LeaseFactory>(p), LeaseBoot(p), source));
    Tests::NullRenderBackend graphics;
    Tests::CookedFixtureSource bytes;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
        graphics, *source, 21311, EngineRuntime::RuntimeFailureInjection{}, &bytes, &p.catalog));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(p.created == 1 && p.configured == 1);
    p.holdFinish = true;
    JET_CHECK(!runtime.Tick(0, {}));
    JET_CHECK(!runtime.CanTick() && p.finished == 1 && p.destroyed == 0);
    JET_CHECK(p.root.rootKind == EngineRuntime::ContentRootKind::LevelDocument &&
              !p.root.world.IsValid() && p.root.level == ProviderAsset(1));
    JET_CHECK(p.finish.operation == p.root.operation && p.finish.level == p.root.level &&
              p.scope.IsValid());
    auto memory = runtime.ContentResources().memory;
    JET_CHECK(memory.retainedOwners == 1 && memory.planCurrent == 32 &&
              memory.planReserved == 4 * 1024 * 1024);
    p.holdFinish = false;
    JET_CHECK(runtime.RetryContentCleanup());
    JET_CHECK(runtime.CanTick() && p.finished == 2);
    EngineRuntime::LevelRequestReceipt loaded;
    JET_CHECK(runtime.RequestLevel(1, EngineRuntime::LevelTarget::Loaded, loaded));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.stream.operation == loaded.operation && p.stream.level == ProviderAsset(2) &&
              !p.stream.world.IsValid());
    JET_CHECK(p.stream.rootKind == EngineRuntime::ContentRootKind::LevelDocument &&
              p.stream.target == EngineRuntime::LevelTarget::Loaded);
    p.holdRelease = true;
    EngineRuntime::LevelRequestReceipt unloaded;
    JET_CHECK(runtime.RequestLevel(1, EngineRuntime::LevelTarget::Unloaded, unloaded));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.released == 1 && p.releasedId == loaded.operation &&
              runtime.ContentResources().memory.retainedOwners == 1);
    p.holdRelease = false;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.released == 2 && p.releasedId == loaded.operation);
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(p.closed == 1 && p.destroyed == 1);
}

JET_TEST("Leased provider cancellation preserves full old root qualification across supersession") {
    LeaseProbe p;
    p.loading = true;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(GameFramework::CreatePlayApplication(
        MakeLeaseGame, {}, std::make_unique<LeaseFactory>(p), LeaseBoot(p), source));
    Tests::NullRenderBackend graphics;
    Tests::CookedFixtureSource bytes;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
        graphics, *source, 21312, EngineRuntime::RuntimeFailureInjection{}, &bytes, &p.catalog));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    auto first = p.root;
    EngineRuntime::LevelRequestReceipt next;
    JET_CHECK(runtime.RequestOpenLevel(ProviderAsset(3), next));
    p.loading = false;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.cancelled == 1 && p.cancel.operation == first.operation &&
              p.cancel.level == first.level && p.cancel.rootKind == first.rootKind &&
              !p.cancel.world.IsValid());
    JET_CHECK(p.root.level == ProviderAsset(3) && p.root.operation == next.operation &&
              runtime.CurrentWorld());
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST(
    "Copied Level observations retain invalid legacy defaults and explicit operation metadata") {
    using namespace GameFramework;
    PlayStartupStatus startup;
    PlayLevelInstanceInfo instance;
    PlayLevelStatus status;
    JET_CHECK(!startup.world.IsValid() && !startup.level.IsValid() &&
              startup.rootKind == PlayContentRootKind::WorldDocument);
    JET_CHECK(!instance.worldAsset.IsValid() && !instance.mainLevelAsset.IsValid() &&
              !instance.levelAsset.IsValid());
    JET_CHECK(status.kind == PlayContentOperationKind::Unknown && !status.asset.IsValid());
}
