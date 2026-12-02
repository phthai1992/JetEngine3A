#include "LevelContentSession.h"
#include "LevelStartupFixture.h"
#include "Host/LevelStreamingApplication.h"
#include "EngineRuntime.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "CookedCatalogFixture.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>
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
int decodedPlans = 0, constructedPlans = 0;
Core::RuntimeResult DecodeTest(SceneFramework::WorldValue, SceneFramework::PlanDecodeContext&,
                               const void*& out) {
    ++decodedPlans;
    out = nullptr;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult TestDeps(SceneFramework::WorldValue, const void*,
                             SceneFramework::CodecDependencies& out) {
    out = {};
    return Core::RuntimeResult::Success();
}
GameFramework::PlayCreateResult TestConstruct(GameFramework::PlayLevel level,
                                              const GameFramework::PlaySpawnDesc& spawn,
                                              const void*) {
    ++constructedPlans;
    return level.Create<SceneFramework::SceneObject>(spawn);
}
}
JET_TEST(
    "World preflight retry restores committed declarations after failure and uses fresh attempt configuration") {
    Tests::FixtureLevelRecords fixture("Sandbox");
    Tests::CookedFixtureSource bytes;
    Asset::AssetSessionService assets(&bytes, 19201, &fixture.descriptor);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope scope;
    JET_CHECK(assets.OpenScope(scope));
    SceneFramework::WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject());
    JET_CHECK(
        registry.Register({"sandbox.saved_mover", 1, &SceneFramework::SceneObject::StaticClass(),
                           DecodeTest, TestDeps, TestConstruct}));
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024},
                                                        fixture.descriptor, registry, {});
    GameFramework::PlayContentAttempt request;
    request.world = fixture.boot.world;
    request.operation = {19201, 0, 1, UINT32_MAX, 1};
    EngineRuntime::LevelOperationStatus status;
    for (int i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareWorld(request, assets.Access(scope), status));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded);
    auto old = session.InitialLevels();
    JET_CHECK(session.FinishWorld(request.operation, true).releaseReady);
    request.operation.attempt = 2;
    request.world.bytes[0] ^= 255;
    status = {};
    JET_CHECK(!session.PrepareWorld(request, assets.Access(scope), status));
    JET_CHECK(session.FinishWorld(request.operation, false).releaseReady);
    auto restored = session.InitialLevels();
    JET_CHECK(old.count == restored.count && restored.levels[1].asset == old.levels[1].asset);
    request.operation.attempt = 3;
    request.world = fixture.boot.world;
    status = {};
    for (int i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareWorld(request, assets.Access(scope), status));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded);
    JET_CHECK(session.FinishWorld(request.operation, true).releaseReady);
    JET_CHECK(session.CloseChecked().releaseReady);
    JET_CHECK(assets.CloseScope(scope));
    JET_CHECK(assets.Shutdown());
}
JET_TEST(
    "Declared Level provider prepares independent RoomB data without constructing and releases only matching attempt") {
    Tests::FixtureLevelRecords fixture("Sandbox");
    Tests::CookedFixtureSource bytes;
    Asset::AssetSessionService assets(&bytes, 19200, &fixture.descriptor);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope startup, later;
    JET_CHECK(assets.OpenScope(startup));
    JET_CHECK(assets.OpenScope(later));
    SceneFramework::WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject());
    JET_CHECK(
        registry.Register({"sandbox.saved_mover", 1, &SceneFramework::SceneObject::StaticClass(),
                           DecodeTest, TestDeps, TestConstruct}));
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024},
                                                        fixture.descriptor, registry, {});
    EngineRuntime::LevelOperationStatus status;
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareStartup(fixture.boot.world, assets.Access(startup), status));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded);
    auto declarations = session.InitialLevels();
    JET_CHECK(declarations.count == 3);
    session.ReleaseStartup();
    GameFramework::PlayContentAttempt attempt;
    attempt.world = fixture.boot.world;
    attempt.level = declarations.levels[2].asset;
    attempt.operation = {19200, 1, 1, 2, 1};
    status = {};
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareLevel(attempt, assets.Access(later), status));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded);
    auto before = session.ContentMemory();
    auto decodes = decodedPlans;
    auto constructions = constructedPlans;
    auto demands = assets.Stats().demands;
    JET_CHECK(before.planCurrent > 0 && before.retainedOwners == 1 && demands > 0 &&
              constructedPlans == 0);
    for (unsigned i = 0; i < 10; ++i)
        JET_CHECK(session.PrepareLevel(attempt, assets.Access(later), status));
    JET_CHECK(decodedPlans == decodes && constructedPlans == constructions &&
              session.ContentMemory().planCurrent == before.planCurrent);
    auto stale = attempt.operation;
    ++stale.attempt;
    JET_CHECK(session.ReleaseLevel(stale).releaseReady);
    JET_CHECK(session.ContentMemory().planCurrent == before.planCurrent &&
              assets.Stats().demands == demands);
    auto wrong = attempt;
    wrong.level = declarations.levels[0].asset;
    JET_CHECK(!session.PrepareLevel(wrong, assets.Access(later), status));
    JET_CHECK(session.ReleaseLevel(attempt.operation).releaseReady);
    JET_CHECK(session.ContentMemory().planCurrent == 0 &&
              session.ContentMemory().retainedOwners == 0 && assets.Stats().demands == 0);
    JET_CHECK(session.CloseChecked().releaseReady);
    JET_CHECK(assets.CloseScope(later));
    JET_CHECK(assets.CloseScope(startup));
    JET_CHECK(assets.Shutdown());
}
JET_TEST(
    "Resident Level definitions outlive released plans and one Level release cannot drop its peer demand") {
    Tests::FixtureLevelRecords fixture("Sandbox");
    Tests::CookedFixtureSource bytes;
    Asset::AssetSessionService assets(&bytes, 19202, &fixture.descriptor);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope startup, a, b;
    JET_CHECK(assets.OpenScope(startup) && assets.OpenScope(a) && assets.OpenScope(b));
    SceneFramework::WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject());
    JET_CHECK(
        registry.Register({"sandbox.saved_mover", 1, &SceneFramework::SceneObject::StaticClass(),
                           DecodeTest, TestDeps, TestConstruct}));
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024},
                                                        fixture.descriptor, registry, {});
    EngineRuntime::LevelOperationStatus status;
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareStartup(fixture.boot.world, assets.Access(startup), status));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded);
    JET_CHECK(session.HoldLevel(0, assets.Access(a)) && session.HoldLevel(1, assets.Access(b)));
    session.ReleaseStartup();
    JET_CHECK(session.ContentMemory().planCurrent == 0 && assets.Stats().demands == 4);
    session.ReleaseResident(0);
    JET_CHECK(assets.CloseScope(a));
    JET_CHECK(assets.TrimCache());
    JET_CHECK(assets.Stats().demands == 3 && assets.Stats().requests == 3);
    JET_CHECK(session.CloseChecked().releaseReady);
    JET_CHECK(assets.Stats().demands == 0);
    JET_CHECK(assets.CloseScope(b) && assets.CloseScope(startup) && assets.Shutdown());
}
JET_TEST(
    "Production Level-root provider reserves direct initial populations without recursive opening or empty constructors") {
    for (const auto* flavor : {"LevelRoot", "LevelRootEmpty"}) {
        Tests::FixtureLevelRecords fixture("Sandbox", "Main", flavor);
        Tests::CookedFixtureSource bytes;
        Asset::AssetSessionService assets(&bytes, 23700, &fixture.descriptor);
        JET_CHECK(assets.Initialize());
        Asset::AssetScope scope;
        JET_CHECK(assets.OpenScope(scope));
        SceneFramework::WorldTypeRegistry registry;
        JET_CHECK(registry.RegisterSceneObject());
        JET_CHECK(registry.Register({"sandbox.saved_mover", 1,
                                     &SceneFramework::SceneObject::StaticClass(), DecodeTest,
                                     TestDeps, TestConstruct}));
        auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
        SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024},
                                                            fixture.descriptor, registry, {});
        EngineRuntime::ContentOpeningRequest request;
        request.operation = {23700, 0, 1, UINT32_MAX, 1};
        request.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
        request.level = fixture.boot.level;
        EngineRuntime::LevelOperationStatus status;
        auto before = constructedPlans;
        for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded;
             ++i) {
            JET_CHECK(session.PrepareOpening(request, assets.Access(scope), status));
            JET_CHECK(assets.Pump());
        }
        JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded &&
                  constructedPlans == before);
        const bool empty = std::string(flavor) == "LevelRootEmpty";
        auto initial = session.InitialLevels();
        JET_CHECK(initial.count == (empty ? 1u : 2u) &&
                  initial.levels[0].asset == fixture.boot.level);
        JET_CHECK(session.ContentMemory().retainedOwners == initial.count);
        std::uint32_t count = 999;
        std::size_t native = 999;
        JET_CHECK(session.PopulationRequirements(0, count, native));
        JET_CHECK(count == (empty ? 0u : 1u));
        JET_CHECK(session.FinishOpening(request, true).releaseReady);
        JET_CHECK(session.ContentMemory().planCurrent == 0 &&
                  session.ContentMemory().retainedOwners == 0);
        JET_CHECK(session.CloseChecked().releaseReady);
        JET_CHECK(assets.CloseScope(scope) && assets.Shutdown());
    }
}
JET_TEST(
    "Direct destination preflight cancellation restores committed main metadata with bounded owners and no constructors") {
    Tests::FixtureLevelRecords fixture("Sandbox", "Main", "LevelRoot");
    Tests::CookedFixtureSource bytes;
    Asset::AssetSessionService assets(&bytes, 24010, &fixture.descriptor);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope scope;
    JET_CHECK(assets.OpenScope(scope));
    SceneFramework::WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject());
    JET_CHECK(
        registry.Register({"sandbox.saved_mover", 1, &SceneFramework::SceneObject::StaticClass(),
                           DecodeTest, TestDeps, TestConstruct}));
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024},
                                                        fixture.descriptor, registry, {});
    EngineRuntime::ContentOpeningRequest request;
    request.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    request.level = fixture.boot.level;
    request.operation = {24010, 0, 1, UINT32_MAX, 1};
    EngineRuntime::LevelOperationStatus status;
    const auto constructors = constructedPlans;
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareOpening(request, assets.Access(scope), status));
        JET_CHECK(session.ContentMemory().retainedOwners <= 4);
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded);
    const auto committed = session.InitialLevels();
    JET_CHECK(session.FinishOpening(request, true).releaseReady);
    request.operation.attempt = 2;
    request.level = committed.levels[1].asset;
    status = {};
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareOpening(request, assets.Access(scope), status));
        JET_CHECK(session.ContentMemory().retainedOwners <= 4);
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded);
    JET_CHECK(session.InitialLevels().levels[0].asset == request.level);
    JET_CHECK(session.FinishOpening(request, false).releaseReady);
    JET_CHECK(session.InitialLevels().levels[0].asset == committed.levels[0].asset &&
              session.InitialLevels().count == committed.count);
    JET_CHECK(constructedPlans == constructors && session.ContentMemory().retainedOwners == 0);
    JET_CHECK(session.CloseChecked().releaseReady);
    JET_CHECK(assets.CloseScope(scope) && assets.Shutdown());
}
JET_TEST(
    "Included undeclared Level preparation ignores opening settings and rejects stale slot asset and scope attempts") {
    Tests::FixtureLevelRecords fixture("Sandbox", "Main", "LevelRootEmpty"),
        alternate("Sandbox", "Main", "LevelRootAlternate");
    Tests::CookedFixtureSource bytes;
    Asset::AssetSessionService assets(&bytes, 24120, &fixture.descriptor);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope startup, later;
    JET_CHECK(assets.OpenScope(startup) && assets.OpenScope(later));
    SceneFramework::WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject());
    JET_CHECK(
        registry.Register({"sandbox.saved_mover", 1, &SceneFramework::SceneObject::StaticClass(),
                           DecodeTest, TestDeps, TestConstruct}));
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024},
                                                        fixture.descriptor, registry, {});
    EngineRuntime::ContentOpeningRequest root;
    root.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    root.level = fixture.boot.level;
    root.operation = {24120, 0, 1, UINT32_MAX, 1};
    EngineRuntime::LevelOperationStatus status;
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareOpening(root, assets.Access(startup), status));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded &&
              session.InitialLevels().count == 1);
    JET_CHECK(session.FinishOpening(root, true).releaseReady);
    GameFramework::PlayContentAttempt request;
    request.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    request.level = alternate.boot.level;
    request.operation = {24120, 900, 2, 7, 1};
    status = {};
    const auto constructed = constructedPlans;
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareLevel(request, assets.Access(later), status));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded &&
              constructedPlans == constructed && session.InitialLevels().count == 1 &&
              session.ContentMemory().retainedOwners == 1);
    auto wrong = request;
    wrong.level = fixture.boot.level;
    JET_CHECK(!session.PrepareLevel(wrong, assets.Access(later), status));
    JET_CHECK(session.HoldLevel(7, assets.Access(later)));
    JET_CHECK(assets.Stats().demands ==
              2); // Two definition demands, no demand for its initial stream.
    const auto old = request.operation;
    JET_CHECK(session.ReleaseLevel(old).releaseReady);
    session.ReleaseResident(7);
    ++request.operation.attempt;
    ++request.operation.generation;
    status = {};
    JET_CHECK(session.PrepareLevel(request, assets.Access(later), status));
    JET_CHECK(!session.PrepareLevel({{}, alternate.boot.level, old, request.rootKind},
                                    assets.Access(later), status));
    JET_CHECK(session.ReleaseLevel(old).releaseReady &&
              session.ContentMemory().retainedOwners == 1);
    JET_CHECK(session.ReleaseLevel(request.operation).releaseReady);
    JET_CHECK(assets.CloseScope(later));
    JET_CHECK(!session.PrepareLevel(request, assets.Access(later), status));
    JET_CHECK(session.CloseChecked().releaseReady && assets.CloseScope(startup) &&
              assets.Shutdown());
}
namespace {
unsigned configDecodes = 0, configDestructors = 0, configConstructors = 0;
struct RetainedConfig {
    explicit RetainedConfig(int n) noexcept : value(n) {
    }
    int value;
    ~RetainedConfig() noexcept {
        ++configDestructors;
    }
};
class RetainedActor final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(RetainedActor, GameFramework::PlayObject)
public:
    explicit RetainedActor(const RetainedConfig& config) : value_(config.value) {
        JET_CHECK(value_ == 73);
        ++configConstructors;
    }

private:
    int value_;
};
JET_OBJECT_IMPL_NO_FACTORY(RetainedActor, GameFramework::PlayObject)
Core::RuntimeResult DecodeRetained(SceneFramework::WorldValue,
                                   SceneFramework::PlanDecodeContext& storage, const void*& out) {
    RetainedConfig* value = nullptr;
    auto r = storage.Create(value, 73);
    if (r) {
        ++configDecodes;
        out = value;
    }
    return r;
}
class RetainedGame final : public GameFramework::PlayGame {};
Core::Owned<GameFramework::PlayGame> MakeRetainedGame() {
    return std::make_unique<RetainedGame>();
}
class HeldPlanBytes final : public Asset::IAssetByteSource {
public:
    bool hold = false, cancelled = false;
    unsigned releases = 0;
    Tests::CookedFixtureSource bytes;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& r,
                                  Asset::ByteReadTicket& out) override {
        cancelled = false;
        return bytes.BeginRead(r, out);
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket id, Asset::ByteReadCompletion& out) override {
        if (hold) {
            out = {};
            return Core::RuntimeResult::Success();
        }
        return bytes.Poll(id, out);
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket id) override {
        cancelled = true;
        return bytes.Cancel(id);
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket id) override {
        ++releases;
        return bytes.Release(id);
    }
};
}
JET_TEST(
    "A real constructor-only Level codec activates the retained config once and discard destroys it without construction") {
    Tests::FixtureLevelRecords content("Sandbox", "Main", "LevelRootEmpty");
    Tests::CookedFixtureSource bytes;
    Tests::NullRenderBackend graphics;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    SceneFramework::WorldTypeCodec codec{
        "sandbox.saved_mover",
        1,
        &RetainedActor::StaticClass(),
        DecodeRetained,
        TestDeps,
        +[](GameFramework::PlayLevel level, const GameFramework::PlaySpawnDesc& spawn,
            const void* value) {
            return level.Create<RetainedActor>(spawn, *static_cast<const RetainedConfig*>(value));
        }};
    JET_CHECK(SceneFramework::CreateLevelStreamingApplication(
        MakeRetainedGame, {}, content.descriptor, content.boot, &codec, 1, source));
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 24320,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &content.descriptor));
    JET_CHECK(runtime.Initialize({}));
    for (unsigned i = 0;
         i < 64 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(runtime.CurrentWorld() && runtime.Objects().AliveCount() == 0);
    Asset::AssetId target;
    JET_CHECK(Asset::TryParseAssetId("138791a3-fef3-4c04-8e3a-0a46b0bcf911", target));
    const auto decoded = configDecodes, destroyed = configDestructors,
               constructed = configConstructors;
    auto prepare = [&] {
        EngineRuntime::LevelRequestReceipt r;
        JET_CHECK(runtime.RequestStreamLevel(target, EngineRuntime::LevelTarget::Loaded, r));
        EngineRuntime::LevelOperationStatus s;
        for (unsigned i = 0; i < 64; ++i) {
            JET_CHECK(runtime.Tick(0, {}) && runtime.LevelStatus(r.operation, s));
            if (s.state == EngineRuntime::ContentOperationState::Succeeded)
                break;
        }
        JET_CHECK(s.actual == EngineRuntime::LevelActualState::Loaded &&
                  runtime.ContentResources().memory.planCurrent > 0 &&
                  runtime.ContentResources().memory.retainedOwners == 1 &&
                  runtime.Objects().AliveCount() == 0);
        return r;
    };
    prepare();
    JET_CHECK(configDecodes == decoded + 1 && configDestructors == destroyed &&
              configConstructors == constructed);
    EngineRuntime::LevelRequestReceipt discard;
    JET_CHECK(runtime.RequestStreamLevel(target, EngineRuntime::LevelTarget::Unloaded, discard) &&
              runtime.Tick(0, {}));
    JET_CHECK(configDestructors == destroyed + 1 && configConstructors == constructed &&
              runtime.ContentResources().memory.planCurrent == 0);
    prepare();
    const auto retainedDecodes = configDecodes;
    EngineRuntime::LevelRequestReceipt active;
    JET_CHECK(runtime.RequestStreamLevel(target, EngineRuntime::LevelTarget::Active, active));
    for (unsigned i = 0; i < 8 && runtime.Objects().AliveCount() == 0; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(configDecodes == retainedDecodes && configConstructors == constructed + 1 &&
              configDestructors == destroyed + 2 && runtime.Objects().AliveCount() == 2 &&
              runtime.ContentResources().memory.planCurrent == 0);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "Discarded dynamic preparation keeps pending byte charges until the actual read acknowledges cancellation") {
    Tests::FixtureLevelRecords content("Sandbox", "Main", "LevelRootEmpty");
    HeldPlanBytes bytes;
    Asset::AssetSessionService assets(&bytes, 24321, &content.descriptor);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope root, later;
    JET_CHECK(assets.OpenScope(root) && assets.OpenScope(later));
    SceneFramework::WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject());
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024},
                                                        content.descriptor, registry, {});
    EngineRuntime::ContentOpeningRequest opening;
    opening.rootKind = content.boot.rootKind;
    opening.level = content.boot.level;
    opening.operation = {24321, 0, 1, UINT32_MAX, 1};
    EngineRuntime::LevelOperationStatus status;
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareOpening(opening, assets.Access(root), status) && assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded &&
              session.FinishOpening(opening, true).releaseReady);
    JET_CHECK(assets.TrimCache());
    const auto before = assets.Stats().allocatedBytes;
    GameFramework::PlayContentAttempt attempt;
    attempt.rootKind = content.boot.rootKind;
    attempt.operation = {24321, 2, 2, 9, 1};
    JET_CHECK(Asset::TryParseAssetId("138791a3-fef3-4c04-8e3a-0a46b0bcf911", attempt.level));
    bytes.hold = true;
    const auto constructors = configConstructors;
    JET_CHECK(session.PrepareLevel(attempt, assets.Access(later), status) && assets.Pump());
    JET_CHECK(session.ContentMemory().retainedOwners == 1 &&
              session.ContentMemory().planCurrent == 0);
    const auto charged = assets.Stats().allocatedBytes;
    JET_CHECK(charged > before && assets.Stats().pending == 1);
    const auto released = bytes.releases;
    JET_CHECK(session.ReleaseLevel(attempt.operation).releaseReady && bytes.cancelled);
    JET_CHECK(assets.CloseScope(later) && assets.Pump() && assets.TrimCache());
    JET_CHECK(session.ContentMemory().retainedOwners == 0 && assets.Stats().demands == 0 &&
              assets.Stats().allocatedBytes == charged && bytes.releases == released &&
              configConstructors == constructors);
    bytes.hold = false;
    JET_CHECK(assets.Pump() && assets.TrimCache());
    JET_CHECK(bytes.releases == released + 1 && assets.Stats().pending == 0 &&
              assets.Stats().allocatedBytes == before && configConstructors == constructors);
    JET_CHECK(session.CloseChecked().releaseReady && assets.CloseScope(root) && assets.Shutdown());
}

namespace {
using DBytes = std::vector<std::uint8_t>;
void PutU32(DBytes& b, std::uint32_t n) {
    for (unsigned i = 0; i < 4; ++i)
        b.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
}
DBytes DS(std::string_view s) {
    DBytes b{4};
    PutU32(b, static_cast<std::uint32_t>(s.size()));
    b.insert(b.end(), s.begin(), s.end());
    return b;
}
DBytes DI(std::uint64_t n) {
    DBytes b{2};
    for (unsigned i = 0; i < 8; ++i)
        b.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
    return b;
}
DBytes DF(double n) {
    DBytes b{3};
    std::uint64_t bits;
    std::memcpy(&bits, &n, 8);
    for (unsigned i = 0; i < 8; ++i)
        b.push_back(static_cast<std::uint8_t>(bits >> (8 * i)));
    return b;
}
DBytes DA(std::initializer_list<DBytes> v) {
    DBytes b{5};
    PutU32(b, static_cast<std::uint32_t>(v.size()));
    for (const auto& x : v)
        b.insert(b.end(), x.begin(), x.end());
    return b;
}
DBytes DT(std::map<std::string, DBytes> v) {
    DBytes b{6};
    PutU32(b, static_cast<std::uint32_t>(v.size()));
    for (const auto& x : v) {
        PutU32(b, static_cast<std::uint32_t>(x.first.size()));
        b.insert(b.end(), x.first.begin(), x.first.end());
        b.insert(b.end(), x.second.begin(), x.second.end());
    }
    return b;
}
DBytes PackLevelV4(Asset::AssetId id, std::uint8_t keyTag, const DBytes& body,
                   const std::vector<Asset::CookedFileDesc>& deps, Asset::CookedFileDesc& outDesc) {
    DBytes depRows;
    for (const auto& dep : deps) {
        depRows.insert(depRows.end(), dep.payload.id.bytes.begin(), dep.payload.id.bytes.end());
        depRows.insert(depRows.end(), dep.payload.key.bytes.begin(), dep.payload.key.bytes.end());
    }
    const std::uint32_t bodyLen = static_cast<std::uint32_t>(body.size());
    const std::uint32_t depCount = static_cast<std::uint32_t>(deps.size());
    const std::uint32_t totalLen = 160u + bodyLen + depCount * 48u;
    DBytes out(160u, 0);
    auto w32 = [&](unsigned at, std::uint32_t n) {
        for (unsigned k = 0; k < 4; ++k)
            out[at + k] = static_cast<std::uint8_t>(n >> (8 * k));
    };
    std::memcpy(out.data(), "JETCOOK2", 8);
    w32(8, 2);
    w32(12, 96);
    std::copy_n(id.bytes.begin(), 16, out.begin() + 16);
    Asset::ContentKey key{};
    key.bytes[0] = keyTag;
    std::copy_n(key.bytes.begin(), 32, out.begin() + 32);
    w32(64, totalLen);
    w32(72, 96);
    w32(80, 2);
    w32(84, 5);
    w32(96, 0x4c415644);
    w32(100, 1);
    w32(104, 160);
    w32(112, bodyLen);
    w32(124, 1);
    w32(128, 0x53504544);
    w32(132, depCount);
    w32(136, 160u + bodyLen);
    w32(144, depCount * 48u);
    w32(152, 48);
    out.insert(out.end(), body.begin(), body.end());
    out.insert(out.end(), depRows.begin(), depRows.end());
    outDesc.payload.id = id;
    outDesc.payload.key = key;
    outDesc.payload.kind = Asset::AssetKind::LevelDocument;
    outDesc.payload.byteSize = out.size();
    outDesc.payload.digest = Asset::ComputeSha256({out.data(), out.size()});
    return out;
}
class MergedLevelBytes final : public Asset::IAssetByteSource {
public:
    Tests::CookedFixtureSource base;
    std::map<std::string, DBytes> extra;
    struct Read {
        std::string path;
        std::uint64_t offset = 0;
        std::uint32_t size = 0;
        bool open = false;
    };
    std::array<Read, 64> reads{};
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc,
                                  Asset::ByteReadTicket& out) override {
        if (desc.relativePath) {
            auto it = extra.find(desc.relativePath);
            if (it != extra.end()) {
                for (std::uint32_t i = 0; i < reads.size(); ++i) {
                    if (!reads[i].open) {
                        reads[i] = {desc.relativePath, desc.offset, desc.byteCount, true};
                        out = MakeTicket(i + 1u, 1u);
                        return Core::RuntimeResult::Success();
                    }
                }
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::CapacityExceeded,
                                                    "MergedBytes", "Read slots full.");
            }
        }
        return base.BeginRead(desc, out);
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket t, Asset::ByteReadCompletion& out) override {
        if (Owns(t)) {
            const auto& r = reads[t.Value() - 1u];
            const auto& bytes = extra.at(r.path);
            out.state = Asset::ByteReadState::Ready;
            out.bytes = {bytes.data() + r.offset, static_cast<std::size_t>(std::min<std::uint64_t>(
                                                      r.size, bytes.size() - r.offset))};
            return Core::RuntimeResult::Success();
        }
        return base.Poll(t, out);
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket t) override {
        return Owns(t) ? Core::RuntimeResult::Success() : base.Cancel(t);
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket t) override {
        if (Owns(t)) {
            reads[t.Value() - 1u] = {};
            return Core::RuntimeResult::Success();
        }
        return base.Release(t);
    }
};
std::string V4FixtureRoot() {
    const char* value = std::getenv("JETENGINE_COOKED_FIXTURES");
    return value ? value : "DerivedData/CookedFixtures";
}
} // namespace

JET_TEST(
    "US3 Level v4 data-only preload skips unused mesh defaults and keeps shared survivor resident across peer close") {
    std::array<std::string, 8> paths{};
    std::array<Asset::CookedFileDesc, 8> fxFiles{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    std::size_t shaderCount = 0;
    Asset::MeshSectionsView meshLayout{};
    Asset::AssetId meshValid{}, matC{};
    {
        const char* targets[] = {"MeshSections/tex_a.jec",      "MeshSections/tex_b.jec",
                                 "MeshSections/mat_a.jec",      "MeshSections/mat_b.jec",
                                 "MeshSections/mat_c.jec",      "MeshSections/mat_unused.jec",
                                 "MeshSections/mesh_valid.jec", "MeshSections/mesh_32slots.jec"};
        std::ifstream idx(V4FixtureRoot() + "/MeshSections/index.txt");
        JET_CHECK(idx.good());
        std::string p, id, k, d;
        unsigned kind = 0;
        std::uint64_t sz = 0;
        while (idx >> p >> kind >> id >> k >> d >> sz) {
            for (std::size_t i = 0; i < 8; ++i) {
                if (p != targets[i])
                    continue;
                paths[i] = "Cooked/" + p;
                fxFiles[i].path = paths[i].c_str();
                JET_CHECK(Asset::TryParseAssetId(id, fxFiles[i].payload.id));
                JET_CHECK(Asset::TryParseContentKey(k, fxFiles[i].payload.key));
                JET_CHECK(Asset::TryParseContentKey(d, fxFiles[i].payload.digest));
                fxFiles[i].payload.kind = static_cast<Asset::AssetKind>(kind);
                fxFiles[i].payload.byteSize = sz;
                if (kind == 3) {
                    std::ifstream f(V4FixtureRoot() + "/" + p, std::ios::binary);
                    DBytes bytes{std::istreambuf_iterator<char>(f), {}};
                    Asset::CookedPayloadView view{};
                    JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()},
                                                           fxFiles[i].payload, {}, view));
                    Asset::ContentKey sk{};
                    std::copy_n(bytes.data() + view.chunks[0].offset + 16, 32, sk.bytes.begin());
                    bool seen = false;
                    for (std::size_t s = 0; s < shaderCount; ++s)
                        if (shaders[s].key == sk)
                            seen = true;
                    if (!seen) {
                        JET_CHECK(shaderCount < 2);
                        auto& sh = shaders[shaderCount++];
                        sh.key = sk;
                        sh.variant = bytes[view.chunks[0].offset + 8];
                        sh.layoutKey = sh.variant;
                        sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                        sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                    }
                    if (i == 4)
                        matC = fxFiles[i].payload.id;
                } else if (i == 6) {
                    std::ifstream f(V4FixtureRoot() + "/" + p, std::ios::binary);
                    DBytes bytes{std::istreambuf_iterator<char>(f), {}};
                    Asset::CookedPayloadView view{};
                    JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()},
                                                           fxFiles[i].payload, {}, view));
                    JET_CHECK(Asset::DecodeMeshSections(view, meshLayout));
                    meshValid = fxFiles[i].payload.id;
                }
            }
        }
    }
    JET_CHECK(meshValid.IsValid() && matC.IsValid());
    std::uint32_t usedSlot = 0;
    while (usedSlot < meshLayout.slotCount && (meshLayout.usedSlotMask & (1u << usedSlot)) == 0u)
        ++usedSlot;
    JET_CHECK(usedSlot < meshLayout.slotCount);
    Asset::AssetId unusedDefault{};
    for (std::uint32_t s = 0; s < meshLayout.slotCount; ++s) {
        if ((meshLayout.usedSlotMask & (1u << s)) == 0u) {
            unusedDefault = meshLayout.slots[s].defaultMaterial;
            break;
        }
    }
    JET_CHECK(unusedDefault.IsValid() && unusedDefault != matC);

    std::vector<Asset::CookedFileDesc> files(fxFiles.begin(), fxFiles.end());
    const Asset::CookedFileDesc* meshDesc = &fxFiles[6];
    const Asset::CookedFileDesc* matCDesc = &fxFiles[4];
    std::vector<Asset::CookedFileDesc> effDeps{*meshDesc, *matCDesc};
    std::sort(effDeps.begin(), effDeps.end(),
              [](const auto& a, const auto& b) { return a.payload.id.bytes < b.payload.id.bytes; });

    auto trs = DT({{"translation", DA({DF(0), DF(0), DF(0)})},
                   {"rotation", DA({DF(0), DF(0), DF(0), DF(1)})},
                   {"scale", DA({DF(1), DF(1), DF(1)})}});
    auto matsTable =
        DT({{std::string(meshLayout.slots[usedSlot].key.View()), DS(Asset::ToString(matC))}});
    auto compData = DT({{"materials", matsTable}, {"mesh", DS(Asset::ToString(meshValid))}});
    DBytes comps{5};
    PutU32(comps, 1);
    {
        auto c = DT({{"data", compData},
                     {"dataVersion", DI(2)},
                     {"key", DS("body")},
                     {"scene", DT({{"parent", DS("@root")}})},
                     {"type", DS("jet.mesh")},
                     {"updateEnabled", {1, 0}}});
        comps.insert(comps.end(), c.begin(), c.end());
    }
    auto makeLevelBody = [&](const char* name, const char* ownerUuid, bool empty) {
        DBytes depArray{5};
        if (!empty) {
            PutU32(depArray, static_cast<std::uint32_t>(effDeps.size()));
            for (const auto& d : effDeps) {
                auto ds = DS(Asset::ToString(d.payload.id));
                depArray.insert(depArray.end(), ds.begin(), ds.end());
            }
        } else {
            PutU32(depArray, 0);
        }
        DBytes objs{5};
        if (!empty) {
            PutU32(objs, 1);
            auto o = DT({{"components", comps},
                         {"data", DT({})},
                         {"dataVersion", DI(1)},
                         {"id", DS(ownerUuid)},
                         {"name", DS("ModelPart")},
                         {"transform", trs},
                         {"type", DS("jet.scene.object")},
                         {"updateEnabled", {1, 0}},
                         {"visible", {1, 1}}});
            objs.insert(objs.end(), o.begin(), o.end());
        } else {
            PutU32(objs, 0);
        }
        return DT({{"dependencies", depArray},
                   {"format", DS("jetlevel")},
                   {"name", DS(name)},
                   {"objects", objs},
                   {"version", DI(4)}});
    };

    MergedLevelBytes merged;
    Asset::AssetId idMain{}, idA{}, idB{};
    idMain.bytes[0] = 0x91;
    idA.bytes[0] = 0x92;
    idB.bytes[0] = 0x93;
    Asset::CookedFileDesc dMain{}, dA{}, dB{};
    merged.extra["Cooked/v4_main.jec"] =
        PackLevelV4(idMain, 0x91,
                    makeLevelBody("Main", "00000000-0000-4000-8000-000000000001", true), {}, dMain);
    dMain.path = "Cooked/v4_main.jec";
    merged.extra["Cooked/v4_a.jec"] = PackLevelV4(
        idA, 0x92, makeLevelBody("RoomA", "00000000-0000-4000-8000-000000000002", false), effDeps,
        dA);
    dA.path = "Cooked/v4_a.jec";
    merged.extra["Cooked/v4_b.jec"] = PackLevelV4(
        idB, 0x93, makeLevelBody("RoomB", "00000000-0000-4000-8000-000000000003", false), effDeps,
        dB);
    dB.path = "Cooked/v4_b.jec";
    files.push_back(dMain);
    files.push_back(dA);
    files.push_back(dB);
    Asset::ProjectContentDesc customCatalog{};
    JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), shaders.data(), shaderCount,
                                       customCatalog));

    Asset::AssetSessionService assets(&merged, 24510, &customCatalog);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope startup, scopeA, scopeB;
    JET_CHECK(assets.OpenScope(startup) && assets.OpenScope(scopeA) && assets.OpenScope(scopeB));
    SceneFramework::WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject() && registry.RegisterBuiltinComponents());
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024},
                                                        customCatalog, registry, {});
    EngineRuntime::ContentOpeningRequest opening{};
    opening.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    opening.level = idMain;
    opening.operation = {24510, 0, 1, UINT32_MAX, 1};
    EngineRuntime::LevelOperationStatus status{};
    for (int i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareOpening(opening, assets.Access(startup), status) && assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded &&
              session.FinishOpening(opening, true).releaseReady);

    const auto prevConstructed = constructedPlans;
    GameFramework::PlayContentAttempt attA{}, attB{};
    attA.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    attA.level = idA;
    attA.operation = {24510, 1, 2, 1, 1};
    attB.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    attB.level = idB;
    attB.operation = {24510, 1, 3, 2, 1};
    EngineRuntime::LevelOperationStatus stA{}, stB{};
    for (int i = 0; i < 64 && (stA.actual != EngineRuntime::LevelActualState::Loaded ||
                               stB.actual != EngineRuntime::LevelActualState::Loaded);
         ++i) {
        if (stA.actual != EngineRuntime::LevelActualState::Loaded)
            JET_CHECK(session.PrepareLevel(attA, assets.Access(scopeA), stA));
        if (stB.actual != EngineRuntime::LevelActualState::Loaded)
            JET_CHECK(session.PrepareLevel(attB, assets.Access(scopeB), stB));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(stA.actual == EngineRuntime::LevelActualState::Loaded &&
              stB.actual == EngineRuntime::LevelActualState::Loaded);
    JET_CHECK(constructedPlans ==
              prevConstructed); // Data-only preload creates zero owners/components!
    Asset::AssetRetentionObservation ret{};
    JET_CHECK(assets.ObserveRetention(ret));
    bool sawUnused = false, sawMesh = false, sawMatC = false, sawB = false;
    for (std::uint32_t i = 0; i < ret.entryCount; ++i) {
        if (ret.entries[i].asset == unusedDefault)
            sawUnused = true;
        if (ret.entries[i].asset == meshValid && ret.entries[i].demands == 2)
            sawMesh = true;
        if (ret.entries[i].asset == matC && ret.entries[i].demands == 2)
            sawMatC = true;
        if (ret.entries[i].asset == idB && ret.entries[i].demands == 1)
            sawB = true;
    }
    JET_CHECK(!sawUnused && sawMesh && sawMatC && sawB);

    // Close peer RoomA: surviving RoomB and shared mesh_valid/mat_c stay resident!
    JET_CHECK(session.ReleaseLevel(attA.operation).releaseReady);
    JET_CHECK(assets.CloseScope(scopeA) && assets.TrimCache());
    JET_CHECK(assets.ObserveRetention(ret));
    sawMesh = sawMatC = sawB = false;
    bool sawA = false;
    for (std::uint32_t i = 0; i < ret.entryCount; ++i) {
        if (ret.entries[i].asset == idA)
            sawA = true;
        if (ret.entries[i].asset == meshValid && ret.entries[i].demands == 1 &&
            Asset::HasReason(ret.entries[i].reasons, Asset::AssetRetentionReason::LevelDemand))
            sawMesh = true;
        if (ret.entries[i].asset == matC && ret.entries[i].demands == 1 &&
            Asset::HasReason(ret.entries[i].reasons, Asset::AssetRetentionReason::LevelDemand))
            sawMatC = true;
        if (ret.entries[i].asset == idB && ret.entries[i].demands == 1)
            sawB = true;
    }
    JET_CHECK(!sawA && sawMesh && sawMatC && sawB);

    JET_CHECK(session.ReleaseLevel(attB.operation).releaseReady);
    JET_CHECK(session.CloseChecked().releaseReady);
    JET_CHECK(assets.CloseScope(scopeB) && assets.CloseScope(startup) && assets.TrimCache());
    JET_CHECK(assets.Stats().allocatedBytes == assets.Stats().metadataBytes && assets.Shutdown());
}

JET_TEST(
    "LevelContentSession preloads Environment from dependency closure and never injects DefaultDaylight when omitted") {
    auto makeEnvPayload = [](Asset::AssetId id, Asset::CookedFileDesc& outDesc) {
        auto pushU32 = [](DBytes& b, std::uint32_t v) {
            for (int i = 0; i < 4; ++i)
                b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        };
        auto pushU64 = [](DBytes& b, std::uint64_t v) {
            for (int i = 0; i < 8; ++i)
                b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        };
        auto pushF32 = [&](DBytes& b, float f) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &f, 4);
            pushU32(b, bits);
        };
        constexpr std::uint32_t kIblSize = 16u;
        constexpr std::uint32_t kSkySize = 16u;
        DBytes info;
        pushU32(info, Asset::kCookedEnvFormatR11G11B10F);
        pushU32(info, kIblSize);
        pushU32(info, 1u);
        pushU32(info, kSkySize);
        pushF32(info, 30000.0f);
        pushU32(info, 0u);
        DBytes sh3(Asset::kCookedEnvSh3ByteSize, 0u);
        DBytes ibl(6u * kIblSize * kIblSize * 4u, 0u);
        DBytes sky(6u * kSkySize * kSkySize * 4u, 0u);
        const std::size_t off0 = 96 + 4 * 32;
        const std::size_t off1 = off0 + info.size();
        const std::size_t off2 = off1 + sh3.size();
        const std::size_t off3 = off2 + ibl.size();
        const std::size_t totalBytes = off3 + sky.size();
        Asset::ContentKey key{};
        key.bytes[0] = 0xE7;
        DBytes out;
        const char magic[8] = {'J', 'E', 'T', 'C', 'O', 'O', 'K', '3'};
        out.insert(out.end(), magic, magic + 8);
        pushU32(out, Asset::kCookedEnvelopeVersion3);
        pushU32(out, 96u);
        out.insert(out.end(), id.bytes.begin(), id.bytes.end());
        out.insert(out.end(), key.bytes.begin(), key.bytes.end());
        pushU64(out, static_cast<std::uint64_t>(totalBytes));
        pushU64(out, 96u);
        pushU32(out, 4u);
        pushU32(out, static_cast<std::uint32_t>(Asset::AssetKind::Environment));
        pushU64(out, 0u);
        auto pushEntry = [&](std::uint32_t tag, std::uint32_t cnt, std::size_t off,
                             std::size_t len, std::uint32_t stride, std::uint32_t aux) {
            pushU32(out, tag);
            pushU32(out, cnt);
            pushU64(out, off);
            pushU64(out, len);
            pushU32(out, stride);
            pushU32(out, aux);
        };
        pushEntry(Asset::kChunkTagEnvInfo, 1u, off0, info.size(),
                  static_cast<std::uint32_t>(Asset::kCookedEnvInfoByteSize), 0u);
        pushEntry(Asset::kChunkTagEnvSh3, static_cast<std::uint32_t>(Asset::kCookedEnvSh3Count),
                  off1, sh3.size(), 12u, 0u);
        pushEntry(Asset::kChunkTagEnvIblMips, 6u, off2, ibl.size(), 4u, kIblSize);
        pushEntry(Asset::kChunkTagEnvSkybox, 6u, off3, sky.size(), 4u, kSkySize);
        out.insert(out.end(), info.begin(), info.end());
        out.insert(out.end(), sh3.begin(), sh3.end());
        out.insert(out.end(), ibl.begin(), ibl.end());
        out.insert(out.end(), sky.begin(), sky.end());
        outDesc.payload.id = id;
        outDesc.payload.key = key;
        outDesc.payload.kind = Asset::AssetKind::Environment;
        outDesc.payload.typeId = Asset::kAssetTypeEnvironment;
        outDesc.payload.byteSize = out.size();
        outDesc.payload.digest = Asset::ComputeSha256({out.data(), out.size()});
        return out;
    };

    Asset::AssetId envId{}, lvlWithEnvId{}, lvlNoEnvId{};
    JET_CHECK(SceneFramework::CanonicalId("79c77b44-ef79-4b40-a42a-5c1d29b90e01", envId));
    JET_CHECK(SceneFramework::CanonicalId("79c77b44-ef79-4b40-a42a-5c1d29b90e02", lvlWithEnvId));
    JET_CHECK(SceneFramework::CanonicalId("79c77b44-ef79-4b40-a42a-5c1d29b90e03", lvlNoEnvId));

    Asset::CookedFileDesc envDesc{};
    envDesc.path = "Environments/TestEnv.jec";
    DBytes envBytes = makeEnvPayload(envId, envDesc);

    auto makeLevelBody = [](const std::string& name, const char* depUuid) {
        DBytes depArray{5};
        PutU32(depArray, depUuid ? 1u : 0u);
        if (depUuid) {
            auto s = DS(depUuid);
            depArray.insert(depArray.end(), s.begin(), s.end());
        }
        DBytes emptyObjs{5};
        PutU32(emptyObjs, 0u);
        return DT({{"dependencies", depArray},
                   {"format", DS("jetlevel")},
                   {"name", DS(name)},
                   {"objects", emptyObjs},
                   {"version", DI(5)}});
    };

    Asset::CookedFileDesc withEnvDesc{}, noEnvDesc{};
    withEnvDesc.path = "Levels/WithEnv.jec";
    noEnvDesc.path = "Levels/NoEnv.jec";
    DBytes withEnvBytes = PackLevelV4(
        lvlWithEnvId, 0xE2, makeLevelBody("WithEnv", "79c77b44-ef79-4b40-a42a-5c1d29b90e01"),
        {envDesc}, withEnvDesc);
    DBytes noEnvBytes =
        PackLevelV4(lvlNoEnvId, 0xE3, makeLevelBody("NoEnv", nullptr), {}, noEnvDesc);

    Asset::CookedFileDesc catFiles[3] = {envDesc, withEnvDesc, noEnvDesc};
    Asset::ProjectContentDesc cat{};
    JET_CHECK(Asset::SetProjectCatalog(catFiles, 3, nullptr, 0, cat));

    MergedLevelBytes io;
    io.extra[envDesc.path] = envBytes;
    io.extra[withEnvDesc.path] = withEnvBytes;
    io.extra[noEnvDesc.path] = noEnvBytes;

    Asset::AssetSessionService assets(&io, 24599, &cat);
    JET_CHECK(assets.Initialize());

    SceneFramework::WorldTypeRegistry reg;
    JET_CHECK(reg.RegisterSceneObject() && reg.RegisterBuiltinComponents());
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);

    // Case 1: Level WITH Environment dependency preloads Environment during PrepareOpening
    {
        Asset::AssetScope scope;
        JET_CHECK(assets.OpenScope(scope));
        SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024}, cat,
                                                            reg, {});
        EngineRuntime::ContentOpeningRequest opening{};
        opening.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
        opening.level = lvlWithEnvId;
        opening.operation = {24599, 0, 1, UINT32_MAX, 1};
        EngineRuntime::LevelOperationStatus st{};
        for (int i = 0; i < 32 && st.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
            JET_CHECK(session.PrepareOpening(opening, assets.Access(scope), st) && assets.Pump());
        }
        JET_CHECK(st.actual == EngineRuntime::LevelActualState::Loaded);
        Asset::AssetRetentionObservation ret{};
        JET_CHECK(assets.ObserveRetention(ret));
        bool sawEnv = false;
        for (std::uint32_t i = 0; i < ret.entryCount; ++i)
            if (ret.entries[i].asset == envId && ret.entries[i].demands >= 1)
                sawEnv = true;
        JET_CHECK(sawEnv);
        JET_CHECK(session.FinishOpening(opening, true).releaseReady);
        JET_CHECK(session.CloseChecked().releaseReady);
        JET_CHECK(assets.CloseScope(scope) && assets.TrimCache());
    }

    // Case 2: Level WITHOUT SkyLight/Environment dependency must NOT preload any Environment
    {
        Asset::AssetScope scope;
        JET_CHECK(assets.OpenScope(scope));
        SceneFramework::Detail::LevelContentSession session({storage.get(), 4 * 1024 * 1024}, cat,
                                                            reg, {});
        EngineRuntime::ContentOpeningRequest opening{};
        opening.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
        opening.level = lvlNoEnvId;
        opening.operation = {24599, 0, 2, UINT32_MAX, 2};
        EngineRuntime::LevelOperationStatus st{};
        for (int i = 0; i < 32 && st.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
            JET_CHECK(session.PrepareOpening(opening, assets.Access(scope), st) && assets.Pump());
        }
        JET_CHECK(st.actual == EngineRuntime::LevelActualState::Loaded);
        Asset::AssetRetentionObservation ret{};
        JET_CHECK(assets.ObserveRetention(ret));
        bool sawEnv = false;
        for (std::uint32_t i = 0; i < ret.entryCount; ++i)
            if (ret.entries[i].asset == envId)
                sawEnv = true;
        JET_CHECK(!sawEnv);
        JET_CHECK(session.FinishOpening(opening, true).releaseReady);
        JET_CHECK(session.CloseChecked().releaseReady);
        JET_CHECK(assets.CloseScope(scope) && assets.TrimCache());
    }

    JET_CHECK(assets.Stats().allocatedBytes == assets.Stats().metadataBytes && assets.Shutdown());
}
