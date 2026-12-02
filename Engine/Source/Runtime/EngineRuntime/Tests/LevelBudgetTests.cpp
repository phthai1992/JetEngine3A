#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "TestFramework.h"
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
struct BudgetProbe {
    unsigned count = 16, required = 1, opens = 0, prepares = 0;
    bool pending = false, ack = true;
    std::array<bool, 16> retained{};
    EngineRuntime::ContentMemoryStatistics memory{};
};
BudgetProbe* budget = nullptr;
class BudgetGame final : public EngineRuntime::IGameInstance, public EngineRuntime::IAdditiveLevelHost, public EngineRuntime::ILevelPreparationHost {
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::WorldStartupPolicy StartupPolicy() const noexcept override {
        return EngineRuntime::WorldStartupPolicy::Deferred;
    }
    EngineRuntime::SourceBootOptions StartupContent() const noexcept override {
        EngineRuntime::SourceBootOptions b;
        b.world.bytes[0] = 1;
        return b;
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc d;
        d.name = "Budget";
        return d;
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet s;
        s.count = budget->count;
        for (unsigned i = 0; i < 16; ++i)
            s.levels[i].required = i < budget->required;
        return s;
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        ++budget->opens;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnInitialLevelOpening(World::World&, World::LevelId,
                                              std::uint32_t) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnAdditiveLevelOpening(World::World&, World::LevelId,
                                               std::uint32_t) override {
        ++budget->opens;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnLevelClosingChecked(World::World&, World::LevelId,
                                                           bool) override {
        return {};
    }
    Core::RuntimeResult AdvanceOpeningPreparation(const EngineRuntime::ContentOpeningRequest& r,
                                                  Asset::AssetAccess access,
                                                  EngineRuntime::LevelOperationStatus& s) override {
        return AdvanceLevelPreparation(
            {r.operation, r.world, {}, EngineRuntime::LevelTarget::Active}, access, s);
    }
    Core::RuntimeResult AdvanceLevelPreparation(const EngineRuntime::LevelPreparationRequest& r,
                                                Asset::AssetAccess,
                                                EngineRuntime::LevelOperationStatus& s) override {
        if (r.operation.world) {
            budget->retained[r.operation.slot] = true;
            ++budget->prepares;
        }
        s.actual = r.operation.world && budget->pending ? EngineRuntime::LevelActualState::Loading
                                                        : EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult
    CancelLevelPreparation(EngineRuntime::ContentOperationId id) override {
        if (!id.world)
            return {};
        if (budget->ack)
            budget->retained[id.slot] = false;
        return {Core::RuntimeResult::Success(), budget->ack};
    }
    EngineRuntime::ContentMemoryStatistics ContentMemory() const noexcept override {
        auto m = budget->memory;
        for (auto retained : budget->retained)
            m.retainedOwners += retained;
        return m;
    }

public:
    EngineRuntime::ILevelPreparationHost* QueryLevelPreparationHost() noexcept override { return this; }
    EngineRuntime::IAdditiveLevelHost* QueryAdditiveLevelHost() noexcept override { return this; }
};
EngineRuntime::GameInstancePtr BudgetFactory() {
    return std::make_unique<BudgetGame>();
}
}
JET_TEST(
    "Content reservation caps accept exact boundaries and reject one byte or owner over before World construction") {
    for (int over = -1; over < 6; ++over) {
        BudgetProbe p;
        budget = &p;
        p.memory.planCurrent = p.memory.planPeak = p.memory.planReserved = 4 * 1024 * 1024;
        p.memory.nativeRequested = p.memory.nativeReserved = 8 * 1024 * 1024;
        p.memory.frameworkMetadata = 4 * 1024 * 1024;
        if (over == 0)
            ++p.memory.planCurrent;
        if (over == 1)
            ++p.memory.planReserved;
        if (over == 2)
            ++p.memory.planPeak;
        if (over == 3)
            ++p.memory.nativeReserved;
        if (over == 4)
            ++p.memory.frameworkMetadata;
        if (over == 5)
            p.memory.retainedOwners = 5;
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, BudgetFactory, 23000));
        JET_CHECK(runtime.Initialize({}));
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK((runtime.CurrentWorld() != nullptr) == (over == -1));
        JET_CHECK(p.opens == (over == -1 ? 1u : 0u));
        if (over >= 0)
            JET_CHECK(runtime.GetStartupStatus().code == Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(runtime.FinalizeShutdown());
    }
}
JET_TEST(
    "Exactly four retained Level preparations stay charged while cancellation acknowledgement is withheld") {
    BudgetProbe p;
    budget = &p;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, BudgetFactory, 23001));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    p.pending = true;
    EngineRuntime::LevelRequestReceipt op;
    for (unsigned i = 1; i < 16; ++i)
        JET_CHECK(runtime.RequestLevel(i, EngineRuntime::LevelTarget::Active, op));
    JET_CHECK(runtime.Tick(0, {}));
    unsigned retained = 0;
    for (bool v : p.retained)
        retained += v;
    JET_CHECK(retained == 4);
    p.ack = false;
    for (unsigned i = 1; i <= 4; ++i)
        JET_CHECK(runtime.RequestLevel(i, EngineRuntime::LevelTarget::Unloaded, op));
    for (unsigned i = 0; i < 3; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    retained = 0;
    for (bool v : p.retained)
        retained += v;
    JET_CHECK(retained == 4);
    p.ack = true;
    p.pending = false;
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "Initial slot and plan limits reject before population and one hundred cycles reuse scopes and generations") {
    for (auto pair : {std::pair<unsigned, unsigned>{17, 1}, {16, 5}, {16, 4}}) {
        BudgetProbe p;
        p.count = pair.first;
        p.required = pair.second;
        budget = &p;
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, BudgetFactory, 23002));
        JET_CHECK(runtime.Initialize({}));
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(bool(runtime.CurrentWorld()) == (pair.first == 16 && pair.second == 4));
        JET_CHECK(runtime.FinalizeShutdown());
    }
    BudgetProbe p;
    budget = &p;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, BudgetFactory, 23003));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.Tick(0, {}));
    auto initial = runtime.AssetStats();
    EngineRuntime::ContentOperationId previous{};
    for (unsigned i = 0; i < 120; ++i) {
        EngineRuntime::LevelRequestReceipt op;
        JET_CHECK(runtime.RequestLevel(15, EngineRuntime::LevelTarget::Active, op));
        JET_CHECK(op.operation != previous);
        previous = op.operation;
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.RequestLevel(15, EngineRuntime::LevelTarget::Unloaded, op));
        JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.AssetStats().scopes == initial.scopes &&
                  runtime.AssetStats().allocatedBytes == initial.allocatedBytes);
    }
    JET_CHECK(runtime.FinalizeShutdown());
}
