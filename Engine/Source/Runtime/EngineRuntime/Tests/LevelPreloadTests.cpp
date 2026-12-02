#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "LevelTransitionQueue.h"
#include "NullRenderBackend.h"
#include "TestFramework.h"
#include "CookedFixtureSource.h"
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
using namespace EngineRuntime;
namespace {
Asset::AssetId PreloadAsset(unsigned n) {
    Asset::AssetId id;
    id.bytes[0] = static_cast<std::uint8_t>(n);
    return id;
}
struct PreloadProbe {
    int polls = 0, opens = 0, releases = 0;
    bool loading = false, hold = false, fail = false, dynamic = false;
    ContentOperationId retained{}, lastRelease{};
    std::array<bool, 16> owners{};
};
PreloadProbe* preload = nullptr;
class PreloadGame final : public IGameInstance, public IAdditiveLevelHost, public ILevelPreparationHost {
    WorldStartupPolicy StartupPolicy() const noexcept override {
        return preload->dynamic ? WorldStartupPolicy::Deferred : WorldStartupPolicy::Eager;
    }
    SourceBootOptions StartupContent() const noexcept override {
        SourceBootOptions b;
        b.rootKind = ContentRootKind::LevelDocument;
        b.level = PreloadAsset(1);
        return b;
    }
    Core::RuntimeResult AdvanceOpeningPreparation(const ContentOpeningRequest&, Asset::AssetAccess,
                                                  LevelOperationStatus& out) override {
        out.actual = LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    GameCleanupResult FinishOpeningPreparation(const ContentOpeningRequest&, bool) override {
        return {};
    }
    Core::RuntimeResult OnInit(const GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc d;
        d.name = "Preload";
        return d;
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnInitialLevelOpening(World::World&, World::LevelId,
                                              std::uint32_t) override {
        return Core::RuntimeResult::Success();
    }
    InitialLevelSet InitialLevels() const noexcept override {
        InitialLevelSet set;
        set.count = preload->dynamic ? 1 : 7;
        set.levels[0].asset = PreloadAsset(1);
        set.levels[0].required = true;
        return set;
    }
    Core::RuntimeResult AdvanceLevelPreparation(const LevelPreparationRequest& request,
                                                Asset::AssetAccess,
                                                LevelOperationStatus& out) override {
        ++preload->polls;
        preload->retained = request.operation;
        preload->owners[request.operation.slot] = true;
        if (preload->fail)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Preload.Test", "Injected",
                                                Core::RuntimeResultSeverity::Recoverable);
        out.actual = preload->loading ? LevelActualState::Loading : LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnAdditiveLevelOpening(World::World&, World::LevelId,
                                               std::uint32_t) override {
        ++preload->opens;
        return Core::RuntimeResult::Success();
    }
    GameCleanupResult CancelLevelPreparation(ContentOperationId id) override {
        JET_CHECK(id.IsValid());
        preload->lastRelease = id;
        ++preload->releases;
        if (!preload->hold)
            preload->owners[id.slot] = false;
        return {Core::RuntimeResult::Success(), !preload->hold};
    }
    ContentMemoryStatistics ContentMemory() const noexcept override {
        ContentMemoryStatistics s;
        s.planReserved = 4 * 1024 * 1024;
        for (bool held : preload->owners)
            if (held) {
                ++s.retainedOwners;
                s.planCurrent += 128;
            }
        s.planPeak = s.planCurrent;
        return s;
    }

public:
    ILevelPreparationHost* QueryLevelPreparationHost() noexcept override { return this; }
    IAdditiveLevelHost* QueryAdditiveLevelHost() noexcept override { return this; }
};
GameInstancePtr PreloadFactory() {
    return std::make_unique<PreloadGame>();
}
struct PreloadCatalog {
    std::array<std::string, 24> paths{};
    std::array<Asset::CookedFileDesc, 24> files{};
    Asset::ProjectContentDesc descriptor{};
    PreloadCatalog() {
        for (unsigned i = 0; i < files.size(); ++i) {
            paths[i] = "Cooked/preload-" + std::to_string(i) + ".jec";
            auto& f = files[i];
            f.path = paths[i].c_str();
            f.payload.id = PreloadAsset(i + 1);
            f.payload.key.bytes[0] = f.payload.digest.bytes[0] = static_cast<std::uint8_t>(i + 1);
            f.payload.kind = Asset::AssetKind::LevelDocument;
            f.payload.byteSize = 165;
        }
        JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), nullptr, 0, descriptor));
    }
};
}
JET_TEST("Preload minimum target receipts preserve Active pending Active and staged intent") {
    LevelTransitionQueue q;
    InitialLevelSet set;
    set.count = 3;
    q.Reset(1, 2, set, {});
    LevelRequestReceipt first, again;
    JET_CHECK(q.Request(1, LevelTarget::Loaded, first));
    JET_CHECK(q.Request(1, LevelTarget::Loaded, again));
    JET_CHECK(again.operation == first.operation &&
              again.disposition == LevelRequestDisposition::Coalesced);
    JET_CHECK(q.Request(1, LevelTarget::Active, first));
    JET_CHECK(q.Request(1, LevelTarget::Loaded, again));
    JET_CHECK(again.operation == first.operation && q.slots[1].target == LevelTarget::Active);
    q.slots[1].actual = LevelActualState::Active;
    q.Finish(q.slots[1].desired, ContentOperationState::Succeeded);
    JET_CHECK(q.Request(1, LevelTarget::Loaded, again));
    JET_CHECK(again.disposition == LevelRequestDisposition::AlreadyAtTarget &&
              !again.operation.IsValid());
    JET_CHECK(q.StageRequest(1, LevelTarget::Unloaded, first));
    auto sentinel = again;
    JET_CHECK(q.StageRequest(1, LevelTarget::Loaded, again).Code() ==
              Core::RuntimeResultCode::InvalidTransition);
    JET_CHECK(again.operation == sentinel.operation);
    q.DiscardStaged();
    JET_CHECK(q.StageRequest(2, LevelTarget::Active, first));
    JET_CHECK(q.StageRequest(2, LevelTarget::Loaded, again));
    JET_CHECK(again.operation == first.operation);
    q.CommitStaged();
    JET_CHECK(q.slots[2].target == LevelTarget::Active);
    JET_CHECK(q.Request(1, LevelTarget::Unloaded, first));
    JET_CHECK(q.Request(1, LevelTarget::Loaded, again).Code() ==
              Core::RuntimeResultCode::InvalidTransition);
}
JET_TEST(
    "Loaded retains data with zero population and activates without another preparation or lost history ownership") {
    PreloadProbe p;
    preload = &p;
    Tests::NullRenderBackend graphics;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, PreloadFactory, 19910));
    JET_CHECK(runtime.Initialize({}));
    LevelRequestReceipt receipt, again;
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Loaded, receipt));
    JET_CHECK(runtime.Tick(0, {}));
    auto prepared = p.retained;
    LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(receipt.operation, status));
    JET_CHECK(status.actual == LevelActualState::Loaded &&
              status.state == ContentOperationState::Succeeded);
    JET_CHECK(p.polls == 1 && p.opens == 0 && runtime.Objects().AliveCount() == 0);
    for (int i = 0; i < 70; ++i) {
        JET_CHECK(runtime.RequestLevel(2, LevelTarget::Loaded, again));
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.RequestLevel(2, LevelTarget::Unloaded, again));
        JET_CHECK(runtime.Tick(0, {}));
    }
    auto polls = p.polls;
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Active, receipt));
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Loaded, again));
    JET_CHECK(again.operation == receipt.operation);
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.opens == 1 && p.polls == polls && p.lastRelease == prepared);
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Loaded, again));
    JET_CHECK(again.disposition == LevelRequestDisposition::AlreadyAtTarget);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "Preload cancellation keeps four owners charged until acknowledgement and failed data needs explicit retry") {
    PreloadProbe p;
    preload = &p;
    Tests::NullRenderBackend graphics;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, PreloadFactory, 19911));
    JET_CHECK(runtime.Initialize({}));
    LevelRequestReceipt receipt;
    for (unsigned i = 1; i <= 5; ++i)
        JET_CHECK(runtime.RequestLevel(i, LevelTarget::Loaded, receipt));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.polls == 4 && p.opens == 0);
    p.hold = true;
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Unloaded, receipt));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.polls == 4);
    LevelRequestReceipt unchanged = receipt;
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Loaded, receipt).Code() ==
              Core::RuntimeResultCode::InvalidTransition);
    JET_CHECK(receipt.operation == unchanged.operation);
    p.hold = false;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.polls == 5 && p.opens == 0);
    JET_CHECK(runtime.RequestLevel(5, LevelTarget::Unloaded, receipt));
    JET_CHECK(runtime.Tick(0, {}));
    p.fail = true;
    JET_CHECK(runtime.RequestLevel(5, LevelTarget::Loaded, receipt));
    JET_CHECK(runtime.Tick(0, {}));
    auto polls = p.polls;
    for (int i = 0; i < 4; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.polls == polls);
    p.fail = false;
    JET_CHECK(runtime.RequestLevel(5, LevelTarget::Loaded, receipt));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.polls == polls + 1);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "Loading preload cancels without population and minimum preparation joins an executing Active load") {
    PreloadProbe p;
    p.loading = true;
    preload = &p;
    Tests::NullRenderBackend graphics;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, PreloadFactory, 19912));
    JET_CHECK(runtime.Initialize({}));
    LevelRequestReceipt prepared, unload, active, joined;
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Loaded, prepared));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.polls == 1 && p.opens == 0);
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Unloaded, unload));
    p.hold = true;
    JET_CHECK(runtime.Tick(0, {}));
    LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(prepared.operation, status));
    JET_CHECK(status.state == ContentOperationState::Running &&
              status.actual == LevelActualState::Unloading);
    p.hold = false;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.LevelStatus(prepared.operation, status));
    JET_CHECK(status.state == ContentOperationState::Cancelled && p.opens == 0);
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Active, active));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Loaded, joined));
    JET_CHECK(joined.disposition == LevelRequestDisposition::Coalesced &&
              joined.operation == active.operation);
    p.loading = false;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.LevelStatus(active.operation, status));
    JET_CHECK(status.target == LevelTarget::Active && status.actual == LevelActualState::Active &&
              p.opens == 1);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "A new Active target cannot reactivate a Loaded plan whose cancellation is awaiting acknowledgement") {
    PreloadProbe p;
    preload = &p;
    Tests::NullRenderBackend graphics;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, PreloadFactory, 19913));
    JET_CHECK(runtime.Initialize({}));
    LevelRequestReceipt receipt;
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Loaded, receipt));
    JET_CHECK(runtime.Tick(0, {}));
    auto old = p.retained;
    p.hold = true;
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Unloaded, receipt));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.opens == 0 && p.polls == 1);
    JET_CHECK(runtime.RequestLevel(1, LevelTarget::Active, receipt));
    auto waited = runtime.Tick(0, {});
    bool blocked = p.opens == 0 && p.polls == 1 && p.lastRelease == old;
    p.hold = false;
    if (!waited)
        (void)runtime.RetryContentCleanup();
    auto resumed = runtime.Tick(0, {});
    bool fresh = p.opens == 1 && p.polls == 2 && p.retained != old;
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(waited && blocked && resumed && fresh);
}
JET_TEST(
    "Dynamic AssetId preload retains data through history eviction and activates without preparing again") {
    PreloadProbe p;
    p.dynamic = true;
    preload = &p;
    PreloadCatalog catalog;
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
        graphics, PreloadFactory, 24300, RuntimeFailureInjection{}, &bytes, &catalog.descriptor));
    JET_CHECK(runtime.Initialize({}) && runtime.Tick(0, {}));
    const auto world = runtime.CurrentWorld()->Id();
    LevelRequestReceipt first, again;
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(2), LevelTarget::Loaded, first) &&
              runtime.Tick(0, {}));
    const auto owner = p.retained;
    LevelOperationStatus status;
    JET_CHECK(
        runtime.LevelStatus(first.operation, status) && status.actual == LevelActualState::Loaded &&
        status.kind == ContentOperationKind::PreloadStreamLevel && status.asset == PreloadAsset(2));
    JET_CHECK(p.polls == 1 && p.opens == 0 && runtime.Objects().AliveCount() == 0 &&
              runtime.CurrentWorld()->AliveEntityCount() == 0);
    for (unsigned i = 0; i < 70; ++i) {
        JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(3), LevelTarget::Loaded, again) &&
                  runtime.Tick(0, {}));
        JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(3), LevelTarget::Unloaded, again) &&
                  runtime.Tick(0, {}));
    }
    JET_CHECK(runtime.LevelStatus(first.operation, status).Code() ==
              Core::RuntimeResultCode::NotFound);
    JET_CHECK(runtime.ContentResources().memory.retainedOwners == 1 &&
              runtime.ContentResources().memory.planCurrent == 128);
    const auto polls = p.polls;
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(2), LevelTarget::Active, first));
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(2), LevelTarget::Loaded, again) &&
              again.operation == first.operation &&
              again.disposition == LevelRequestDisposition::Coalesced);
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.opens == 1 && p.polls == polls && p.lastRelease == owner &&
              runtime.ContentResources().memory.retainedOwners == 0);
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(2), LevelTarget::Loaded, again) &&
              again.disposition == LevelRequestDisposition::AlreadyAtTarget);
    JET_CHECK(runtime.CurrentWorld()->Id() == world && runtime.FinalizeShutdown());
}
JET_TEST(
    "Dynamic preload cancellation keeps four owners charged rejects downgrade and retries only explicitly") {
    LevelRequestReceipt again;
    PreloadProbe p;
    p.dynamic = true;
    preload = &p;
    PreloadCatalog catalog;
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
        graphics, PreloadFactory, 24301, RuntimeFailureInjection{}, &bytes, &catalog.descriptor));
    JET_CHECK(runtime.Initialize({}) && runtime.Tick(0, {}));
    LevelRequestReceipt first, discard, waiting, active, unchanged;
    for (unsigned n = 2; n <= 5; ++n)
        JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(n), LevelTarget::Loaded, first));
    JET_CHECK(runtime.Tick(0, {}) && p.polls == 4);
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(6), LevelTarget::Loaded, waiting) &&
              runtime.Tick(0, {}) && p.polls == 4);
    p.hold = true;
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(2), LevelTarget::Unloaded, discard));
    unchanged = discard;
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(2), LevelTarget::Loaded, discard).Code() ==
                  Core::RuntimeResultCode::InvalidTransition &&
              discard.operation == unchanged.operation);
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.ContentResources().memory.retainedOwners == 4 &&
              runtime.ContentResources().memory.planCurrent == 512 && p.opens == 0 && p.polls == 4);
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(2), LevelTarget::Active, active) &&
              runtime.Tick(0, {}) && p.polls == 4 && p.opens == 0);
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(2), LevelTarget::Loaded, discard).Code() ==
              Core::RuntimeResultCode::InvalidTransition);
    p.hold = false;
    for (unsigned i = 0; i < 3; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.opens == 1 && p.polls == 6 &&
              runtime.ContentResources().memory.retainedOwners == 4);
    LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(unchanged.operation, status) &&
              status.state == ContentOperationState::Cancelled);
    JET_CHECK(runtime.LevelStatus(waiting.operation, status) &&
              status.actual == LevelActualState::Loaded);
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(6), LevelTarget::Unloaded, discard) &&
              runtime.Tick(0, {}));
    p.fail = true;
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(7), LevelTarget::Loaded, first) &&
              runtime.Tick(0, {}));
    JET_CHECK(runtime.LevelStatus(first.operation, status) &&
              status.state == ContentOperationState::Failed);
    const auto polls = p.polls;
    for (unsigned i = 0; i < 4; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(p.polls == polls);
    p.fail = false;
    JET_CHECK(runtime.RequestStreamLevel(PreloadAsset(7), LevelTarget::Loaded, again));
    JET_CHECK(again.operation != first.operation && runtime.Tick(0, {}) && p.polls == polls + 1);
    JET_CHECK(runtime.FinalizeShutdown());
}
