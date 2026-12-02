#include "LevelTransitionQueue.h"
#include "TestFramework.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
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
Asset::AssetId DynamicAsset(unsigned n) {
    Asset::AssetId id;
    id.bytes[0] = static_cast<std::uint8_t>(n);
    return id;
}
void StartDynamic(LevelTransitionQueue& queue) {
    InitialLevelSet set;
    set.count = 1;
    set.levels[0].asset = DynamicAsset(1);
    set.levels[0].required = true;
    queue.Reset(24100, 500, set, {}, true);
    queue.slots[0].actual = LevelActualState::Active;
    queue.slots[0].target = LevelTarget::Active;
}
}
namespace JetEngine::EngineRuntime {
struct LevelTransitionQueueTestAccess {
    static void ExhaustRank(LevelTransitionQueue& q) {
        q.nextRank_ = UINT64_MAX;
    }
};
}
JET_TEST(
    "Dynamic admission accepts sixteen populations rejects the seventeenth and coalesces without changing survivors") {
    LevelTransitionQueue q;
    StartDynamic(q);
    LevelRequestReceipt r, same;
    JET_CHECK(q.RequestAsset(DynamicAsset(1), LevelTarget::Active, r));
    JET_CHECK(r.disposition == LevelRequestDisposition::AlreadyAtTarget);
    JET_CHECK(!q.RequestAsset(DynamicAsset(1), LevelTarget::Unloaded, r));
    for (unsigned n = 2; n <= 16; ++n) {
        JET_CHECK(q.RequestAsset(DynamicAsset(n), LevelTarget::Active, r));
        JET_CHECK(q.RequestAsset(DynamicAsset(n), LevelTarget::Active, same) &&
                  same.operation == r.operation);
        JET_CHECK(q.slots[r.operation.slot].rank == n - 1);
    }
    const auto unchanged = r;
    JET_CHECK(q.RequestAsset(DynamicAsset(17), LevelTarget::Active, r).Code() ==
                  Core::RuntimeResultCode::CapacityExceeded &&
              r.operation == unchanged.operation);
    LevelOperationStatus status;
    JET_CHECK(q.StatusAsset(DynamicAsset(17), status) &&
              status.actual == LevelActualState::Unloaded);
    JET_CHECK(q.RequestAsset(DynamicAsset(17), LevelTarget::Unloaded, r) &&
              r.disposition == LevelRequestDisposition::AlreadyAtTarget);
}
JET_TEST(
    "More than sixteen historical successful failed and cancelled assets reuse drained slots without retry or lost terminal outcomes") {
    LevelTransitionQueue q;
    StartDynamic(q);
    std::uint32_t previousGeneration = 0;
    std::uint64_t rank = 0;
    for (unsigned n = 2; n < 48; ++n) {
        LevelRequestReceipt r;
        JET_CHECK(q.RequestAsset(DynamicAsset(n), LevelTarget::Active, r));
        auto& slot = q.slots[r.operation.slot];
        JET_CHECK(r.operation.slot == 1 && r.operation.generation > previousGeneration &&
                  slot.rank > rank);
        previousGeneration = r.operation.generation;
        rank = slot.rank;
        slot.actual = n % 3 == 0 ? LevelActualState::Failed : LevelActualState::Unloaded;
        const auto outcome = n % 3 == 0   ? ContentOperationState::Failed
                             : n % 3 == 1 ? ContentOperationState::Cancelled
                                          : ContentOperationState::Succeeded;
        q.Finish(slot.desired, outcome,
                 n % 3 == 0 ? Core::RuntimeResultCode::DataInvalid
                            : Core::RuntimeResultCode::Success);
        q.ReclaimDrained();
        LevelOperationStatus old, current;
        JET_CHECK(q.Status(r.operation, old) && old.state == outcome &&
                  old.asset == DynamicAsset(n));
        JET_CHECK(q.StatusAsset(DynamicAsset(n), current) &&
                  current.actual == LevelActualState::Unloaded);
        JET_CHECK(!q.declarations.levels[1].asset.IsValid());
        for (unsigned i = 0; i < 16; ++i)
            JET_CHECK(!q.Pending(q.slots[q.Next()].desired));
    }
}
JET_TEST(
    "Reclamation waits for native CPU preparation cancellation and newer intent obligations independently of history eviction") {
    LevelTransitionQueue q;
    StartDynamic(q);
    LevelRequestReceipt r;
    JET_CHECK(q.RequestAsset(DynamicAsset(2), LevelTarget::Loaded, r));
    auto& s = q.slots[1];
    s.actual = LevelActualState::Unloaded;
    s.preparation = r.operation;
    q.Finish(s.desired, ContentOperationState::Cancelled);
    q.ReclaimDrained();
    JET_CHECK(q.declarations.levels[1].asset == DynamicAsset(2));
    LevelRequestReceipt history;
    for (unsigned i = 0; i < 70; ++i) {
        JET_CHECK(q.WorldRequest(history));
        q.WorldResult(history.operation, ContentOperationState::Succeeded,
                      Core::RuntimeResultCode::Success);
    }
    LevelOperationStatus status;
    JET_CHECK(q.Status(r.operation, status).Code() == Core::RuntimeResultCode::NotFound);
    JET_CHECK(s.preparation == r.operation);
    q.ReclaimDrained();
    JET_CHECK(q.declarations.levels[1].asset.IsValid());
    s.preparation = {};
    s.scope = {24100, 1, 1};
    q.ReclaimDrained();
    JET_CHECK(q.declarations.levels[1].asset.IsValid());
    s.scope = {};
    s.cancelling = true;
    q.ReclaimDrained();
    JET_CHECK(q.declarations.levels[1].asset.IsValid());
    s.cancelling = false;
    JET_CHECK(q.RequestAsset(DynamicAsset(2), LevelTarget::Active, r));
    q.ReclaimDrained();
    JET_CHECK(q.declarations.levels[1].asset.IsValid());
    q.Finish(s.desired, ContentOperationState::Cancelled);
    q.ReclaimDrained();
    JET_CHECK(!q.declarations.levels[1].asset.IsValid());
}
JET_TEST(
    "Dynamic candidate rollback preserves committed intent and releases only its drained admission reservation") {
    LevelTransitionQueue q;
    StartDynamic(q);
    LevelRequestReceipt committed, staged;
    JET_CHECK(q.RequestAsset(DynamicAsset(2), LevelTarget::Active, committed));
    const auto desired = q.slots[1].desired;
    JET_CHECK(q.RequestAsset(DynamicAsset(2), LevelTarget::Unloaded, staged, true));
    JET_CHECK(q.slots[1].desired == desired);
    q.DiscardStaged();
    LevelOperationStatus status;
    JET_CHECK(q.Status(committed.operation, status) &&
              status.state == ContentOperationState::Queued);
    JET_CHECK(q.Status(staged.operation, status) &&
              status.state == ContentOperationState::Cancelled);
    JET_CHECK(q.RequestAsset(DynamicAsset(3), LevelTarget::Active, staged, true));
    const auto slot = staged.operation.slot;
    q.DiscardStaged();
    q.ReclaimDrained();
    JET_CHECK(!q.declarations.levels[slot].asset.IsValid());
    JET_CHECK(q.Status(staged.operation, status) &&
              status.state == ContentOperationState::Cancelled);
}
JET_TEST(
    "Dynamic generation rank and shared history exhaustion reject before mutating admission or prior intent") {
    LevelTransitionQueue q;
    StartDynamic(q);
    q.slots[1].generation = UINT32_MAX;
    LevelRequestReceipt r;
    JET_CHECK(q.RequestAsset(DynamicAsset(2), LevelTarget::Active, r) && r.operation.slot == 2);
    LevelTransitionQueueTestAccess::ExhaustRank(q);
    JET_CHECK(q.RequestAsset(DynamicAsset(3), LevelTarget::Active, r).Code() ==
              Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(!q.declarations.levels[3].asset.IsValid());
    LevelTransitionQueue full;
    StartDynamic(full);
    for (unsigned i = 0; i < 64; ++i)
        JET_CHECK(full.WorldRequest(r));
    JET_CHECK(full.RequestAsset(DynamicAsset(4), LevelTarget::Active, r).Code() ==
              Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(!full.declarations.levels[1].asset.IsValid());
}
namespace {
struct DynamicProbe {
    Asset::AssetId root = DynamicAsset(1);
    bool loading = false, ack = true, stale = false, mismatch = false;
    unsigned fail = 0, blocked = 0, activations = 0, lastSlot = 0;
    World::LevelId lastNative{};
    JetEngine::EngineRuntime::EngineRuntime* runtime = nullptr;
    std::array<unsigned, 64> prepares{};
    std::array<bool, 16> owners{};
    std::array<std::string, 48> paths{};
    std::array<Asset::CookedFileDesc, 48> files{};
    Asset::ProjectContentDesc catalog{};
    DynamicProbe() {
        for (unsigned i = 0; i < files.size(); ++i) {
            auto& f = files[i];
            paths[i] = "Cooked/dynamic-" + std::to_string(i) + ".jec";
            f.path = paths[i].c_str();
            f.payload.id = DynamicAsset(i + 1);
            f.payload.key.bytes[0] = f.payload.digest.bytes[0] = static_cast<std::uint8_t>(i + 1);
            f.payload.kind = Asset::AssetKind::LevelDocument;
            f.payload.byteSize = 165;
        }
        JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), nullptr, 0, catalog));
    }
};
DynamicProbe* dynamicProbe = nullptr;
class DynamicGame final : public IGameInstance, public IAdditiveLevelHost, public ILevelPreparationHost {
    Core::RuntimeResult OnInit(const GameInstanceContext& c) override {
        dynamicProbe->runtime = &c.engine;
        return Core::RuntimeResult::Success();
    }
    WorldStartupPolicy StartupPolicy() const noexcept override {
        return WorldStartupPolicy::Deferred;
    }
    SourceBootOptions StartupContent() const noexcept override {
        SourceBootOptions b;
        b.rootKind = ContentRootKind::LevelDocument;
        b.level = DynamicAsset(1);
        return b;
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc d;
        d.name = "Dynamic lower-owned provider";
        return d;
    }
    InitialLevelSet InitialLevels() const noexcept override {
        InitialLevelSet s;
        s.count = dynamicProbe->mismatch ? 3 : 1;
        s.levels[0].asset = dynamicProbe->root;
        s.levels[0].required = true;
        if (s.count == 3) {
            s.levels[1].asset = DynamicAsset(2);
            s.levels[2].asset = DynamicAsset(3);
            s.levels[2].required = true;
        }
        return s;
    }
    Core::RuntimeResult AdvanceOpeningPreparation(const ContentOpeningRequest& r,
                                                  Asset::AssetAccess,
                                                  LevelOperationStatus& s) override {
        dynamicProbe->root = r.level;
        s.actual = LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    GameCleanupResult FinishOpeningPreparation(const ContentOpeningRequest&, bool) override {
        return {};
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnInitialLevelOpening(World::World&, World::LevelId,
                                              std::uint32_t) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult AdvanceLevelPreparation(const LevelPreparationRequest& r,
                                                Asset::AssetAccess,
                                                LevelOperationStatus& s) override {
        auto& p = *dynamicProbe;
        p.owners[r.operation.slot] = true;
        ++p.prepares[r.level.bytes[0]];
        if (p.fail == r.level.bytes[0])
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Dynamic.Prepare", "Injected",
                                                Core::RuntimeResultSeverity::Recoverable);
        s.actual = p.loading || p.blocked == r.level.bytes[0] ? LevelActualState::Loading
                                                              : LevelActualState::Loaded;
        if (p.stale)
            ++s.operation.attempt;
        return Core::RuntimeResult::Success();
    }
    GameCleanupResult CancelLevelPreparation(ContentOperationId id) override {
        if (dynamicProbe->ack)
            dynamicProbe->owners[id.slot] = false;
        return {Core::RuntimeResult::Success(), dynamicProbe->ack};
    }
    ContentMemoryStatistics ContentMemory() const noexcept override {
        ContentMemoryStatistics s;
        for (auto held : dynamicProbe->owners)
            s.retainedOwners += held;
        return s;
    }
    GameCleanupResult OnLevelClosingChecked(World::World&, World::LevelId, bool) override {
        return {};
    }
    Core::RuntimeResult OnAdditiveLevelOpening(World::World&, World::LevelId id,
                                               std::uint32_t slot) override {
        auto& p = *dynamicProbe;
        ++p.activations;
        p.lastNative = id;
        p.lastSlot = slot;
        InitialLevelDesc descriptor;
        std::uint64_t rank = 0;
        JET_CHECK(p.runtime->LevelDescriptor(slot, descriptor, rank) &&
                  descriptor.asset.IsValid() && rank);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnTick(const GameUpdateContext&) override {
        return Core::RuntimeResult::Success();
    }

public:
    ILevelPreparationHost* QueryLevelPreparationHost() noexcept override { return this; }
    IAdditiveLevelHost* QueryAdditiveLevelHost() noexcept override { return this; }
};
GameInstancePtr MakeDynamic() {
    return std::make_unique<DynamicGame>();
}
}
JET_TEST(
    "Actual dynamic transitions reuse slots across successful failed and cancelled assets without stale completions or automatic retry") {
    DynamicProbe p;
    dynamicProbe = &p;
    JetEngine::Tests::NullRenderBackend graphics;
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, MakeDynamic, 24140,
                                                    RuntimeFailureInjection{}, &bytes, &p.catalog));
    JET_CHECK(runtime.Initialize({}) && runtime.Tick(0, {}));
    const auto world = runtime.CurrentWorld()->Id();
    for (unsigned n = 2; n < 40; ++n) {
        p.fail = n % 3 == 0 ? n : 0;
        p.loading = n % 3 == 1;
        LevelRequestReceipt r;
        JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(n), LevelTarget::Active, r));
        JET_CHECK(runtime.Tick(.01, {}));
        LevelOperationStatus status;
        if (p.loading) {
            p.ack = false;
            LevelRequestReceipt unload;
            JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(n), LevelTarget::Unloaded, unload));
            JET_CHECK(runtime.Tick(.01, {}));
            JET_CHECK(runtime.ContentResources().memory.retainedOwners == 1);
            p.ack = true;
            p.loading = false;
            JET_CHECK(runtime.Tick(.01, {}));
            JET_CHECK(runtime.LevelStatus(r.operation, status) &&
                      status.state == ContentOperationState::Cancelled);
        } else if (p.fail) {
            JET_CHECK(runtime.LevelStatus(r.operation, status) &&
                      status.state == ContentOperationState::Failed);
            const auto count = p.prepares[n];
            for (unsigned i = 0; i < 3; ++i)
                JET_CHECK(runtime.Tick(.01, {}));
            JET_CHECK(p.prepares[n] == count);
        } else {
            JET_CHECK(runtime.LevelStatus(r.operation, status) &&
                      status.state == ContentOperationState::Succeeded);
            LevelRequestReceipt unload;
            JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(n), LevelTarget::Unloaded, unload) &&
                      runtime.Tick(.01, {}));
        }
        JET_CHECK(runtime.StreamLevelStatus(DynamicAsset(n), status) &&
                  status.actual == LevelActualState::Unloaded);
        JET_CHECK(runtime.CurrentWorld()->Id() == world &&
                  runtime.ContentResources().memory.retainedOwners == 0);
    }
    p.fail = 0;
    p.stale = true;
    LevelRequestReceipt stale;
    JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(40), LevelTarget::Active, stale) &&
              runtime.Tick(0, {}));
    LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(stale.operation, status) &&
              status.state == ContentOperationState::Failed &&
              status.code == Core::RuntimeResultCode::DataInvalid);
    p.stale = false;
    LevelRequestReceipt fresh;
    JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(40), LevelTarget::Active, fresh) &&
              fresh.operation != stale.operation && runtime.Tick(0, {}));
    JET_CHECK(runtime.LevelStatus(fresh.operation, status) &&
              status.state == ContentOperationState::Succeeded);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "Native group indices differ from admission indices and remain mapped through selective close and reuse") {
    DynamicProbe p;
    p.mismatch = true;
    dynamicProbe = &p;
    JetEngine::Tests::NullRenderBackend graphics;
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, MakeDynamic, 24141,
                                                    RuntimeFailureInjection{}, &bytes, &p.catalog));
    JET_CHECK(runtime.Initialize({}) && runtime.Tick(0, {}));
    LevelRequestReceipt r;
    JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(4), LevelTarget::Active, r) &&
              runtime.Tick(0, {}));
    JET_CHECK(p.lastSlot == 3 && p.lastNative.index == 2);
    const auto survivor = p.lastNative;
    JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(3), LevelTarget::Unloaded, r) &&
              runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld()->IsLevelOpen(survivor));
    JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(5), LevelTarget::Active, r) &&
              runtime.Tick(0, {}));
    JET_CHECK(p.lastNative.index == 1 && p.lastSlot == 2);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "Actual dynamic admission rejects the seventeenth asset before preparation and travel drains four retained owners without a fifth") {
    DynamicProbe p;
    dynamicProbe = &p;
    JetEngine::Tests::NullRenderBackend graphics;
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, MakeDynamic, 24142,
                                                    RuntimeFailureInjection{}, &bytes, &p.catalog));
    JET_CHECK(runtime.Initialize({}) && runtime.Tick(0, {}));
    const auto old = runtime.CurrentWorld()->Id();
    p.loading = true;
    std::array<LevelRequestReceipt, 15> requests{};
    for (unsigned n = 2; n <= 16; ++n)
        JET_CHECK(
            runtime.RequestStreamLevel(DynamicAsset(n), LevelTarget::Active, requests[n - 2]));
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.ContentResources().memory.retainedOwners == 4 && p.activations == 0);
    const auto scopes = runtime.AssetStats().scopes;
    LevelRequestReceipt excess;
    JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(17), LevelTarget::Active, excess).Code() ==
              Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(49), LevelTarget::Active, excess).Code() ==
              Core::RuntimeResultCode::NotFound);
    JET_CHECK(p.prepares[17] == 0 && runtime.AssetStats().scopes == scopes);
    p.ack = false;
    JET_CHECK(runtime.RequestOpenLevel(DynamicAsset(48), excess));
    for (unsigned i = 0; i < 3; ++i)
        JET_CHECK(runtime.Tick(.01, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() == old &&
              runtime.ContentResources().memory.retainedOwners == 4);
    p.ack = true;
    p.loading = false;
    JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld()->Id() != old &&
              runtime.ContentResources().memory.retainedOwners == 0 &&
              runtime.GetStartupStatus().level == DynamicAsset(48));
    for (const auto& r : requests) {
        LevelOperationStatus status;
        JET_CHECK(runtime.LevelStatus(r.operation, status) &&
                  status.state == ContentOperationState::Cancelled);
    }
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "A blocked dynamically admitted asset cannot starve peers and only one activation batch commits per transition") {
    DynamicProbe p;
    p.blocked = 2;
    dynamicProbe = &p;
    JetEngine::Tests::NullRenderBackend graphics;
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, MakeDynamic, 24143,
                                                    RuntimeFailureInjection{}, &bytes, &p.catalog));
    JET_CHECK(runtime.Initialize({}) && runtime.Tick(0, {}));
    LevelRequestReceipt slow, ready, a, b;
    JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(2), LevelTarget::Active, slow) &&
              runtime.RequestStreamLevel(DynamicAsset(3), LevelTarget::Active, ready) &&
              runtime.Tick(0, {}));
    LevelOperationStatus status;
    JET_CHECK(runtime.LevelStatus(slow.operation, status) &&
              status.actual == LevelActualState::Loading);
    JET_CHECK(runtime.LevelStatus(ready.operation, status) &&
              status.state == ContentOperationState::Succeeded && p.activations == 1);
    JET_CHECK(runtime.RequestStreamLevel(DynamicAsset(4), LevelTarget::Active, a) &&
              runtime.RequestStreamLevel(DynamicAsset(5), LevelTarget::Active, b));
    JET_CHECK(runtime.Tick(0, {}) && p.activations == 2);
    JET_CHECK(runtime.Tick(0, {}) && p.activations == 3);
    p.blocked = 0;
    JET_CHECK(runtime.Tick(0, {}) && p.activations == 4);
    JET_CHECK(runtime.FinalizeShutdown());
}
