#include "TestFramework.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "CookedFixtureSource.h"
#include "GameContentStatus.h"
#include <thread>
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
struct AssetProbe final {
    Asset::AssetId id;
    Asset::AssetAccess session, world, closed;
    Asset::AssetDemand demand{}, old{};
    unsigned opened = 0, closedCount = 0, ready = 0;
    bool rejectClose = false, rejectShutdown = false, failInit = false, failOpen = false;
    EngineRuntime::IGameVisualStatus* visual = nullptr;
    EngineRuntime::GameVisualQuery visualQuery{};
    bool openingVisual = false;
};
AssetProbe* active = nullptr;
class HeldBytes final : public Asset::IAssetByteSource {
public:
    Tests::CookedFixtureSource source;
    bool hold = true;
    unsigned cancelled = 0, released = 0;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc,
                                  Asset::ByteReadTicket& out) override {
        return source.BeginRead(desc, out);
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket ticket,
                             Asset::ByteReadCompletion& out) override {
        if (hold) {
            out = {};
            return Core::RuntimeResult::Success();
        }
        return source.Poll(ticket, out);
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket ticket) override {
        ++cancelled;
        return source.Cancel(ticket);
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket ticket) override {
        ++released;
        return source.Release(ticket);
    }
};
class AssetGame final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override {
        active->session = context.assets;
        active->visual = context.visualStatus;
        active->visualQuery.sessionGeneration = context.sessionGeneration;
        if (context.startupContent) {
            active->visualQuery.mesh = context.startupContent->files[0].payload.id;
            active->visualQuery.material = context.startupContent->files[2].payload.id;
        }
        if (active->failInit) {
            Asset::AssetDemand request;
            auto admitted = context.assets.Request(active->id, request);
            if (!admitted)
                return admitted;
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Probe.Init",
                                                "Expected failure.");
        }
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        return {"AssetScopeWorld"};
    }
    
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&, JetEngine::Asset::AssetAccess access) override {
        active->world = access;
        active->visualQuery.sceneScope = access.Scope();

        active->visualQuery.world = world.Id();
        active->visualQuery.worldGeneration = world.Generation();
        if (active->visual) {
            EngineRuntime::GameVisualObservation out;
            auto result = active->visual->Query(active->visualQuery, out);
            active->openingVisual =
                result && (out.state == EngineRuntime::GameVisualState::Unavailable ||
                           out.state == EngineRuntime::GameVisualState::NotRequested);
        }
        ++active->opened;
        auto admitted = active->world.Request(active->id, active->demand);
        if (!admitted)
            return admitted;
        return active->failOpen ? Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                               "Probe.Open", "Expected failure.")
                                : Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess, EngineRuntime::WorldCloseReason) override {
        ++active->closedCount;
        Asset::AssetDemand forbidden;
        active->rejectClose = !active->world.Request(active->id, forbidden);
        active->closed = active->world;
        active->old = active->demand;
        (void)active->world.Release(active->demand);
        active->demand = {};
    
        return {};
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override {
        Asset::AssetRequestStatus status;
        auto polled = context.assets.Poll(active->demand, status);
        if (!polled)
            return polled;
        if (status.state == Asset::AssetRequestState::Ready && status.payload)
            ++active->ready;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
        Asset::AssetDemand forbidden;
        active->rejectShutdown = !active->session.Request(active->id, forbidden);
    
        return {};
    }
};
EngineRuntime::GameInstancePtr Make() {
    return std::make_unique<AssetGame>();
}
Application::ApplicationLaunchDesc Launch() {
    Application::ApplicationLaunchDesc desc;
    desc.windowTitle = "Asset integration";
    return desc;
}
}
JET_TEST(
    "Runtime pumps real session asset completions before game Tick and expires replaced World scopes") {
    for (std::uint32_t workers = 0; workers < 3; ++workers) {
        Tests::CookedFixtureSource bytes;
        Tests::FixtureProjectRecords project("Sandbox");
        Tests::NullRenderBackend graphics;
        AssetProbe probe;
        probe.id = project.descriptor.files[0].payload.id;
        active = &probe;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
            graphics, &Make, 1,
            EngineRuntime::RuntimeFailureInjection{EngineRuntime::RuntimeFailureStage::None},
            &bytes, &project.descriptor, Asset::ProjectContentLimits{}, nullptr, workers));
        JET_CHECK(runtime.Initialize(Launch()));
        JET_CHECK(runtime.Tick(0.01, {}));
        JET_CHECK(probe.ready == 1 && probe.opened == 1);
        const auto oldScope = probe.world.Scope();
        JET_CHECK(runtime.RequestOpenWorld({"Replacement"}));
        JET_CHECK(runtime.Tick(0.01, {}));
        JET_CHECK(probe.opened == 2 && probe.closedCount == 1 && probe.rejectClose &&
                  probe.ready == 2);
        JET_CHECK(oldScope.generation != probe.world.Scope().generation ||
                  oldScope.index != probe.world.Scope().index);
        Asset::AssetRequestStatus status;
        JET_CHECK(!probe.closed.Poll(probe.old, status));
        JET_CHECK(runtime.FinalizeShutdown());
        JET_CHECK(probe.closedCount == 2 && probe.rejectShutdown);
    }
}
JET_TEST(
    "Runtime visual query validates candidate identity scope and immutable owner without admitting work") {
    Tests::CookedFixtureSource bytes;
    Tests::FixtureProjectRecords project("Sandbox");
    Tests::NullRenderBackend graphics;
    AssetProbe probe;
    probe.id = project.descriptor.files[0].payload.id;
    active = &probe;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &Make, 760,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &project.descriptor));
    JET_CHECK(runtime.Initialize(Launch()));
    JET_CHECK(probe.visual && probe.openingVisual);
    EngineRuntime::GameVisualObservation out;
    auto before = runtime.AssetStats();
    JET_CHECK(probe.visual->Query(probe.visualQuery, out) &&
              out.state == EngineRuntime::GameVisualState::Unavailable);
    auto invalid = probe.visualQuery;
    invalid.world = World::WorldId{invalid.world.Value() + 1};
    out.frame = 77;
    JET_CHECK(!probe.visual->Query(invalid, out) && out.frame == 77);
    auto code = Core::RuntimeResultCode::Success;
    std::thread other([&] { code = probe.visual->Query(probe.visualQuery, out).Code(); });
    other.join();
    JET_CHECK(code == Core::RuntimeResultCode::ThreadViolation && out.frame == 77);
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
    JET_CHECK(probe.visual->Query(probe.visualQuery, out) &&
              out.state == EngineRuntime::GameVisualState::Unavailable);
    const auto after = runtime.AssetStats();
    JET_CHECK(before.demands == after.demands && before.requests == after.requests);
    const auto old = probe.visualQuery;
    JET_CHECK(runtime.RequestOpenWorld({"VisualScopeReplacement"}) && runtime.Tick(0.01, {}));
    out.frame = 78;
    JET_CHECK(!probe.visual->Query(old, out) && out.frame == 78 && probe.openingVisual);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST("Runtime cancels demands created by failed OnInit and failed World open before teardown") {
    for (bool failedInit : {true, false}) {
        Tests::CookedFixtureSource bytes;
        Tests::FixtureProjectRecords project("Sandbox");
        Tests::NullRenderBackend graphics;
        AssetProbe probe;
        probe.id = project.descriptor.files[0].payload.id;
        probe.failInit = failedInit;
        probe.failOpen = !failedInit;
        active = &probe;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
            graphics, &Make, 2,
            EngineRuntime::RuntimeFailureInjection{EngineRuntime::RuntimeFailureStage::None},
            &bytes, &project.descriptor));
        JET_CHECK(!runtime.Initialize(Launch()));
        JET_CHECK(runtime.FinalizeShutdown());
        if (!failedInit)
            JET_CHECK(probe.closedCount == 1 && probe.rejectClose);
    }
}
JET_TEST(
    "Runtime World replacement suppresses delayed old-scope IO and restarts only after acknowledgement") {
    HeldBytes bytes;
    Tests::FixtureProjectRecords project("Sandbox");
    Tests::NullRenderBackend graphics;
    AssetProbe probe;
    probe.id = project.descriptor.files[0].payload.id;
    active = &probe;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
        graphics, &Make, 3, EngineRuntime::RuntimeFailureInjection{}, &bytes, &project.descriptor));
    JET_CHECK(runtime.Initialize(Launch()));
    JET_CHECK(runtime.Tick(0.01, {}));
    JET_CHECK(probe.ready == 0 && runtime.AssetStats().pending == 1);
    JET_CHECK(runtime.RequestOpenWorld({"ReplacementDuringIO"}) && runtime.Tick(0.01, {}));
    Asset::AssetRequestStatus stale;
    JET_CHECK(!probe.closed.Poll(probe.old, stale));
    JET_CHECK(bytes.cancelled == 1 && bytes.released == 0 && probe.ready == 0);
    bytes.hold = false;
    JET_CHECK(runtime.Tick(0.01, {}));
    JET_CHECK(runtime.Tick(0.01, {}));
    JET_CHECK(probe.ready == 1 && bytes.released >= 2);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Measured preparation modes keep real Asset and World results identical") {
    for (std::uint32_t workers = 0; workers < 3; ++workers) {
        Tests::CookedFixtureSource bytes;
        Tests::FixtureProjectRecords project("Sandbox");
        Tests::NullRenderBackend graphics;
        AssetProbe probe;
        probe.id = project.descriptor.files[0].payload.id;
        active = &probe;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &Make, 701,
                                             EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                             &project.descriptor, {}, nullptr, workers));
        JET_CHECK(runtime.Initialize(Launch()));
        std::vector<World::EntityId> ids;
        for (unsigned i = 0; i < 256; ++i) {
            ids.push_back(runtime.CurrentWorld()->CreateEntity());
            auto local = Math::Transform::Identity();
            local.translation = Math::Vec3(1, 0, 0);
            JET_CHECK(runtime.CurrentWorld()->SetLocalTransform(ids.back(), local));
            if (i)
                JET_CHECK(runtime.CurrentWorld()->SetParent(ids.back(), ids[i - 1]));
        }
        for (unsigned i = 0; i < 20; ++i)
            JET_CHECK(runtime.Tick(0.01, {}));
        std::array<double, 200> samples{};
        for (auto& sample : samples) {
            const auto start = std::chrono::steady_clock::now();
            JET_CHECK(runtime.Tick(0.01, {}));
            sample =
                std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                    .count();
            auto matrix = Math::Mat4::Identity();
            JET_CHECK(runtime.CurrentWorld()->GetWorldMatrix(ids.back(), matrix));
            JET_CHECK(float(matrix.Col(3).x) == 256.f);
        }
        std::sort(samples.begin(), samples.end());
        const auto stats = runtime.AssetStats();
        std::printf(
            "P2Preparation workers=%u entities=256 samples=200 p95_us=%.3f p99_us=%.3f asset_current=%llu asset_peak=%llu oracle=passed\n",
            workers, samples[189], samples[197],
            static_cast<unsigned long long>(stats.allocatedBytes),
            static_cast<unsigned long long>(stats.peakBytes));
        JET_CHECK(probe.ready == 220);
        for (std::size_t i = 1; i < ids.size(); ++i)
            JET_CHECK(runtime.CurrentWorld()->DestroyEntity(ids[i]));
        JET_CHECK(runtime.Tick(0.01, {}));
        World::World::SettlementWork sparse;
        JET_CHECK(runtime.CurrentWorld()->CaptureSettlement(sparse));
        std::size_t capturedBytes = 0;
        for (const auto& range : sparse.Access())
            capturedBytes += range.size;
        JET_CHECK(capturedBytes < 4096);
        World::World::Prepare(sparse);
        JET_CHECK(runtime.CurrentWorld()->ApplySettlement(sparse));
        JET_CHECK(runtime.FinalizeShutdown());
    }
}
