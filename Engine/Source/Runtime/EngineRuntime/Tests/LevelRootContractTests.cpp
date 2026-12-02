#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "TestFramework.h"
#include <cstddef>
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
using namespace EngineRuntime;
Asset::AssetId RootAsset(unsigned value) {
    Asset::AssetId id;
    id.bytes[0] = static_cast<std::uint8_t>(value);
    return id;
}
struct RootProbe {
    unsigned creates = 0, opens = 0, closes = 0, prepares = 0, commits = 0, cancels = 0,
             streams = 0;
    bool loading = false, fail = false, hold = false, finishFail = false;
    ContentOpeningRequest last{}, finished{};
    LevelPreparationRequest streamed{};
};
class RootGame final : public IGameInstance, public IAdditiveLevelHost, public ILevelPreparationHost {
public:
    explicit RootGame(RootProbe& probe) : p(probe) {
        ++p.creates;
    }
    WorldStartupPolicy StartupPolicy() const noexcept override {
        return WorldStartupPolicy::Deferred;
    }
    SourceBootOptions StartupContent() const noexcept override {
        SourceBootOptions b;
        b.policy = StartupPolicy();
        b.rootKind = ContentRootKind::LevelDocument;
        b.level = RootAsset(1);
        return b;
    }
    Core::RuntimeResult OnInit(const GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc d;
        d.name = "Native Level root callback";
        return d;
    }
    InitialLevelSet InitialLevels() const noexcept override {
        InitialLevelSet set;
        set.count = 2;
        set.levels[0].required = true;
        set.levels[0].asset = p.last.level;
        set.levels[1].asset = RootAsset(2);
        return set;
    }
    Core::RuntimeResult AdvanceOpeningPreparation(const ContentOpeningRequest& request,
                                                  Asset::AssetAccess,
                                                  LevelOperationStatus& status) override {
        ++p.prepares;
        p.last = request;
        if (p.fail)
            return Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::DataInvalid, "Root.Preflight",
                "Injected root validation failure.", Core::RuntimeResultSeverity::Recoverable);
        status.actual = p.loading ? LevelActualState::Loading : LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    GameCleanupResult FinishOpeningPreparation(const ContentOpeningRequest& request,
                                               bool committed) override {
        p.finished = request;
        if (committed)
            ++p.commits;
        else
            ++p.cancels;
        return {p.finishFail ? Core::RuntimeResult::Failure(
                                   Core::RuntimeResultCode::DataInvalid, "Root.Finish",
                                   "Certified plan release reported an error.",
                                   Core::RuntimeResultSeverity::Recoverable)
                             : Core::RuntimeResult::Success(),
                !p.hold};
    }
    Core::RuntimeResult AdvanceLevelPreparation(const LevelPreparationRequest& request,
                                                Asset::AssetAccess,
                                                LevelOperationStatus& status) override {
        p.streamed = request;
        status.actual = LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        ++p.opens;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnInitialLevelOpening(World::World&, World::LevelId,
                                              std::uint32_t) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnAdditiveLevelOpening(World::World&, World::LevelId,
                                               std::uint32_t) override {
        ++p.streams;
        return Core::RuntimeResult::Success();
    }
    GameCleanupResult OnLevelClosingChecked(World::World&, World::LevelId, bool) override {
        return {};
    }
    GameCleanupResult OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess,
                                            WorldCloseReason) override {
        ++p.closes;
        return {};
    }
    RootProbe& p;

public:
    ILevelPreparationHost* QueryLevelPreparationHost() noexcept override { return this; }
    IAdditiveLevelHost* QueryAdditiveLevelHost() noexcept override { return this; }
};
class RootSource final : public IGameInstanceSource {
public:
    explicit RootSource(RootProbe& probe) : p(probe) {
    }
    Core::RuntimeResult Create(GameInstancePtr& out) override {
        out = std::make_unique<RootGame>(p);
        return Core::RuntimeResult::Success();
    }
    RootProbe& p;
};
}

JET_TEST("Root boot values preserve eager World defaults and distinct qualified Level identity") {
    using namespace EngineRuntime;
    SourceBootOptions boot;
    JET_CHECK(boot.rootKind == ContentRootKind::WorldDocument &&
              boot.policy == WorldStartupPolicy::Eager);
    JET_CHECK(!boot.world.IsValid() && !boot.level.IsValid() && !boot.catalog);
    boot.level = RootAsset(7);
    JET_CHECK(!boot.HasValidRoot());
    boot.rootKind = ContentRootKind::LevelDocument;
    JET_CHECK(boot.HasValidRoot());
    boot.world = RootAsset(7);
    JET_CHECK(!boot.HasValidRoot());
    boot.level = {};
    boot.rootKind = ContentRootKind::WorldDocument;
    JET_CHECK(boot.HasValidRoot());
    boot.rootKind = static_cast<ContentRootKind>(255);
    JET_CHECK(!boot.HasValidRoot());
    static_assert(sizeof(World::WorldId) == 8 && sizeof(World::EntityId) == 12 &&
                      sizeof(World::LevelId) == 24,
                  "Runtime identities remain unchanged.");
    static_assert(sizeof(ObjectRuntime::ObjectId) == 16 && sizeof(ObjectRuntime::ClassInfo) == 32,
                  "Object identity/class layout remains unchanged.");
    static_assert(offsetof(World::EntityId, generation) == 8 &&
                      offsetof(World::LevelId, index) == 16,
                  "No identity-layout migration.");
}

JET_TEST(
    "Opted-in Level root driver prepares commits streams selectively closes and reopens a fresh World") {
    using namespace EngineRuntime;
    RootProbe p;
    RootSource source(p);
    Tests::NullRenderBackend graphics;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 21301));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(!runtime.CurrentWorld() && p.opens == 0);
    JET_CHECK(runtime.GetStartupStatus().level == RootAsset(1) &&
              !runtime.GetStartupStatus().world.IsValid());
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld() && p.creates == 1 && p.opens == 1 && p.commits == 1);
    JET_CHECK(p.last.rootKind == ContentRootKind::LevelDocument && !p.last.world.IsValid() &&
              p.last.level == RootAsset(1));
    auto world = runtime.CurrentWorld()->Id();
    auto persistent = runtime.CurrentWorld()->PersistentLevel();
    LevelRequestReceipt stream;
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Active, stream));
    JET_CHECK(runtime.Tick(.01, {}));
    JET_CHECK(p.streams == 1 && runtime.CurrentWorld()->Id() == world &&
              runtime.CurrentWorld()->PersistentLevel() == persistent);
    JET_CHECK(p.streamed.rootKind == ContentRootKind::LevelDocument &&
              !p.streamed.world.IsValid() && p.streamed.level == RootAsset(2));
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Unloaded, stream));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() == world);
    LevelRequestReceipt opened, again;
    JET_CHECK(runtime.RequestOpenLevel(RootAsset(1), opened));
    JET_CHECK(opened.disposition == LevelRequestDisposition::Accepted);
    JET_CHECK(runtime.RequestOpenLevel(RootAsset(1), again));
    JET_CHECK(again.disposition == LevelRequestDisposition::Coalesced &&
              again.operation == opened.operation);
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() != world && p.opens == 2 && p.closes == 1 &&
              p.creates == 1);
    LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(opened.operation, status));
    JET_CHECK(status.kind == ContentOperationKind::OpenLevel && status.asset == RootAsset(1) &&
              status.state == ContentOperationState::Succeeded);
    JET_CHECK(runtime.LevelStatus(stream.operation, status));
    JET_CHECK(status.kind == ContentOperationKind::UnloadStreamLevel &&
              status.asset == RootAsset(2) && status.state == ContentOperationState::Succeeded);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST(
    "Level root preflight failure preserves the published World and explicit supersession drains the exact root attempt") {
    using namespace EngineRuntime;
    RootProbe p;
    RootSource source(p);
    Tests::NullRenderBackend graphics;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 21302));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    auto world = runtime.CurrentWorld()->Id();
    p.fail = true;
    LevelRequestReceipt failed;
    JET_CHECK(runtime.RequestOpenLevel(RootAsset(3), failed));
    JET_CHECK(runtime.Tick(.1, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() == world && p.closes == 0 && p.cancels == 1 &&
              p.finished.level == RootAsset(3));
    auto polls = p.prepares;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.prepares == polls);
    p.fail = false;
    p.loading = true;
    LevelRequestReceipt old, next;
    JET_CHECK(runtime.RequestOpenLevel(RootAsset(4), old));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.RequestOpenLevel(RootAsset(5), next));
    p.loading = false;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.cancels == 2 && p.last.level == RootAsset(5) &&
              runtime.CurrentWorld()->Id() != world);
    LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(old.operation, status));
    JET_CHECK(status.state == ContentOperationState::Cancelled);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST(
    "Certified root plan release errors remain observable independently of release readiness") {
    using namespace EngineRuntime;
    RootProbe p;
    p.finishFail = true;
    RootSource source(p);
    Tests::NullRenderBackend graphics;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, source, 21303));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld() && runtime.CanTick());
    LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(p.finished.operation, status));
    JET_CHECK(status.state == ContentOperationState::Failed &&
              status.code == Core::RuntimeResultCode::DataInvalid &&
              runtime.GetStartupStatus().code == Core::RuntimeResultCode::DataInvalid);
    p.finishFail = false;
    JET_CHECK(runtime.FinalizeShutdown());
}
