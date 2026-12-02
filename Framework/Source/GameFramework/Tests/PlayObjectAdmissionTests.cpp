#include "SceneComponent.h"
#include "GameFrameworkTestFixture.h"
#include "TestFramework.h"
#include "../Private/PlaySessionAdapter.h"
#include <cstdio>
#include "ObjectTable.h"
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

namespace {
using namespace JetEngine;
using namespace GameFramework;
using GameFramework::Tests::CountedPlayObject;
using GameFramework::Tests::HookCounters;

JET_TEST(
    "Unbound managed raw construction and external registration publish no native identity or lifecycle") {
    HookCounters counters;
    ObjectRuntime::ObjectTable table;
    JET_CHECK(!table.Create<CountedPlayObject>(&counters).IsValid());
    CountedPlayObject external(&counters);
    JET_CHECK(!table.Control().Register(external).IsValid());
    JET_CHECK(!external.Id().IsValid() && table.AliveCount() == 0);
    JET_CHECK(!counters.constructorHadIdentity && counters.count == 0);
    JET_CHECK(counters.prepares == 0 && counters.starts == 0 && counters.releases == 0);
}
JET_TEST("PlayObject reuses the native class chain and has no named base factory") {
    const auto& base = PlayObject::StaticClass();
    JET_CHECK(base.parent == &ObjectRuntime::Object::StaticClass() && base.create == nullptr);
    JET_CHECK(ObjectRuntime::ClassDescendsFrom(&CountedPlayObject::StaticClass(), base));
    static_assert(std::is_same<CountedPlayObject::JetDeclaredClass, CountedPlayObject>::value,
                  "Own metadata alias.");
    static_assert(sizeof(ObjectRuntime::ObjectId) == 16, "No duplicate native identity.");
}
JET_TEST("Unissued public values cannot create resolve borrow or overwrite an input snapshot") {
    PlayWorld world;
    HookCounters counters;
    JET_CHECK(!world.IsOpen());
    auto created = world.Create<CountedPlayObject>({}, &counters);
    JET_CHECK(!created && !created.object.IsValid());
    auto lookup = world.Find<CountedPlayObject>({});
    JET_CHECK(!lookup && !lookup.borrow);
    JET_CHECK(counters.count == 0 && !world.RequestDestroy({}));
    PlayInputView input;
    Application::InputSnapshot snapshot;
    snapshot.sampleSequence = 77;
    JET_CHECK(!input.ReadSnapshot(snapshot));
    JET_CHECK(snapshot.sampleSequence == 77);
}

struct AdmissionScenario {
    HookCounters counters;
    PlayObjectRef typed{}, named{};
    int constructors = 0, preparedValue = 0;
    bool constructorWorld = false, constructorIdentity = false, pending = false, ready = false,
         rejections = false;
};
AdmissionScenario* admissionSeed = nullptr;
class TypedOnly final : public PlayObject {
    JET_OBJECT_BODY(TypedOnly, PlayObject)
public:
    TypedOnly(AdmissionScenario& s, int value) : s_(s), value_(value) {
        ++s.constructors;
        s.constructorIdentity = Id().IsValid();
        s.constructorWorld = GetWorld().IsOpen();
    }

protected:
    Core::RuntimeResult OnPrepare() override {
        ++s_.counters.prepares;
        s_.preparedValue = value_;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStart() override {
        ++s_.counters.starts;
        return Core::RuntimeResult::Success();
    }

private:
    AdmissionScenario& s_;
    int value_;
};
JET_OBJECT_IMPL_NO_FACTORY(TypedOnly, PlayObject)
class Unregistered final : public PlayObject {
    JET_OBJECT_BODY(Unregistered, PlayObject)
};
JET_OBJECT_IMPL(Unregistered, PlayObject)
class AdmissionGame final : public PlayGame {
public:
    explicit AdmissionGame(AdmissionScenario& s) : s_(s) {
    }

protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto result = types.Register<TypedOnly>();
        if (!result)
            return result;
        return types.Register<CountedPlayObject>();
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld world) override {
        auto typed = world.Create<TypedOnly>({}, s_, 42);
        if (!typed)
            return typed.result;
        s_.typed = typed.object;
        auto named = world.CreateByName("CountedPlayObject", {});
        if (!named)
            return named.result;
        s_.named = named.object;
        auto inspected = world.Inspect(s_.typed);
        s_.pending = inspected && inspected.state == PlayReferenceState::Pending;
        auto noFactory = world.CreateByName("TypedOnly", {});
        auto unknown = world.CreateByName("Unknown", {});
        auto unregistered = world.Create<Unregistered>({});
        s_.rejections = !noFactory && !unknown && !unregistered && s_.constructors == 1;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnFrame(float) override {
        auto a = GetWorld().Inspect(s_.typed), b = GetWorld().Inspect(s_.named);
        s_.ready =
            a && b && a.state == PlayReferenceState::Ready && b.state == PlayReferenceState::Ready;
        return Core::RuntimeResult::Success();
    }

private:
    AdmissionScenario& s_;
};
Core::Owned<PlayGame> MakeAdmissionGame() {
    return std::make_unique<AdmissionGame>(*admissionSeed);
}
JET_TEST(
    "US1 typed and named admissions reuse exactly one native identity with constructor only configuration") {
    AdmissionScenario s;
    admissionSeed = &s;
    GameFramework::Tests::GameFrameworkFixture fixture;
    JET_CHECK(fixture.Open(&MakeAdmissionGame));
    JET_CHECK(s.pending && s.rejections && !s.constructorIdentity && !s.constructorWorld);
    JET_CHECK(s.preparedValue == 42 && s.counters.prepares == 1 && s.counters.starts == 1);
    auto& objects = fixture.Host().Runtime();
    JET_CHECK(objects.Objects().AliveCount() == 4);
    JET_CHECK(objects.Objects().Resolve(s.typed.Object())->Id() == s.typed.Object());
    JET_CHECK(&objects.Objects().Resolve(s.typed.Object())->GetClass() ==
              &TypedOnly::StaticClass());
    JET_CHECK(&objects.Objects().Resolve(s.named.Object())->GetClass() ==
              &CountedPlayObject::StaticClass());
    JET_CHECK(s.typed.Object().domain == s.named.Object().domain && s.typed != s.named);
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.ready);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US5 object preparation type byte and metadata limits reject before constructor side effects") {
    using namespace GameFramework::Tests;
    for (int mode = 0; mode < 6; ++mode) {
        PlayLimits limits;
        if (mode == 0)
            limits.maxObjects = 1;
        else if (mode == 1)
            limits.maxPendingPreparations = 1;
        else if (mode == 2)
            limits.maxTypes = 0;
        else if (mode == 3)
            limits.nativeObjectBytes = sizeof(CountedPlayObject) - 1;
        else if (mode == 4)
            limits.maxObjectBytes = sizeof(CountedPlayObject) - 1;
        else
            limits.metadataBytes = 1;
        ScriptScenario s;
        GameFrameworkFixture fixture;
        auto result = OpenScript(fixture, s, limits);
        JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(s.counters[0].constructors == (mode < 2 ? 1u : 0u) &&
                  s.counters[1].constructors == 0);
        JET_CHECK(s.counters[0].count == 0 && fixture.Host().Runtime().Objects().AliveCount() == 0);
        JET_CHECK(fixture.Close());
    }
}
JET_TEST("US5 command exhaustion preserves peers and removal can reuse its pending setting entry") {
    using namespace GameFramework::Tests;
    ScriptScenario s;
    s.desc[0].updateEnabled = true;
    s.desc[1].updateEnabled = true;
    s.onHook = +[](CountedPlayObject& object, HookEvent event, float, ScriptActor& actor) {
        auto& state = *actor.scenario;
        if (actor.index == 0 && event == HookEvent::Update) {
            auto setting = object.SetUpdateEnabled(false);
            auto peer = state.world.RequestDestroy(state.refs[1]);
            auto inspected = state.world.Inspect(state.refs[1]);
            auto self = object.RequestDestroy();
            state.flags[0] = setting && !peer &&
                             peer.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                             inspected && inspected.state == PlayReferenceState::Ready && self;
        }
        return Core::RuntimeResult::Success();
    };
    PlayLimits limits;
    limits.maxCommands = 1;
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s, limits));
    JET_CHECK(fixture.Host().Tick(0.1));
    JET_CHECK(s.flags[0] && s.counters[0].stops == 1 && s.counters[1].stops == 0 &&
              s.counters[1].updates == 1);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US5 scope capacity and saturated generations retire safely without rebinding old access") {
    using namespace GameFramework::Tests;
    {
        ScriptScenario s;
        PlayLimits limits;
        limits.maxScopeSlots = 1;
        GameFrameworkFixture fixture;
        auto result = OpenScript(fixture, s, limits);
        JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                  s.gameSetups == 0 && s.gameShutdowns == 1);
        JET_CHECK(fixture.Close());
    }
    {
        ScriptScenario s;
        PlayLimits limits;
        limits.maxScopeSlots = 2;
        limits.maxScopeGeneration = 1;
        GameFrameworkFixture fixture;
        JET_CHECK(OpenScript(fixture, s, limits));
        const auto old = s.world;
        auto reset = ResetScript(fixture, s);
        JET_CHECK(!reset && reset.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                  !old.IsOpen());
        auto expired = old.Inspect(s.refs[0]);
        JET_CHECK(!expired && expired.result.Code() == Core::RuntimeResultCode::Cancelled &&
                  s.gameSetups == 1);
        JET_CHECK(fixture.Close());
    }
}
JET_TEST(
    "US5 terminal epoch reserve completes startup cleanup when normal Start issuance exhausts") {
    using namespace GameFramework::Tests;
    ScriptScenario s;
    PlayLimits limits;
    limits.maxObjects = 2;
    limits.maxComponents = 2;
    limits.maxLevels = 0;
    limits.maxInvocationEpoch = 25;
    GameFrameworkFixture fixture; // Includes two root Prepare and first root Start.
    auto result = OpenScript(fixture, s, limits);
    JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(s.counters[0].starts == 1 && s.counters[0].stops == 1 && s.counters[1].starts == 0 &&
              s.counters[1].stops == 0);
    JET_CHECK(s.counters[0].releases == 1 && s.counters[1].releases == 1 && s.gameShutdowns == 1 &&
              !s.world.IsOpen());
    JET_CHECK(fixture.Close());
}
int wrongBorn = 0, wrongDied = 0, wrongPrepared = 0;
GameFramework::Tests::ScriptScenario* wrongScene = nullptr;
class WrongProduct final : public PlayObject {
    JET_OBJECT_BODY(WrongProduct, PlayObject)
public:
    WrongProduct() {
        ++wrongBorn;
    }
    ~WrongProduct() override {
        ++wrongDied;
        if (wrongScene) {
            auto denied = wrongScene->world.Inspect(wrongScene->refs[0]);
            wrongScene->flags[4] =
                !denied && denied.result.Code() == Core::RuntimeResultCode::InvalidTransition;
        }
    }

protected:
    Core::RuntimeResult OnPrepare() override {
        ++wrongPrepared;
        return Core::RuntimeResult::Success();
    }
};
JET_OBJECT_IMPL(WrongProduct, PlayObject)
class WrongNamedFactory final : public PlayObject {
    JET_OBJECT_BODY(WrongNamedFactory, PlayObject)
};
const ObjectRuntime::ClassInfo& WrongNamedFactory::StaticClass() noexcept {
    static const ObjectRuntime::ClassInfo info{
        "WrongNamedFactory", &PlayObject::StaticClass(), sizeof(WrongNamedFactory),
        +[]() -> ObjectRuntime::Object* { return new WrongProduct; }};
    return info;
}
JET_TEST(
    "US5 false private binding unwinds wrong named factory output without callbacks or lost capacity") {
    using namespace GameFramework::Tests;
    wrongBorn = wrongDied = wrongPrepared = 0;
    ScriptScenario s;
    wrongScene = &s;
    s.initial[1] = false;
    s.configure = +[](PlayTypeRegistry& types) {
        return types.Register<WrongNamedFactory>();
    };
    s.onFrame = +[](ScriptScenario& state, float) {
        if (state.frames == 1) {
            auto rejected = state.world.CreateByName("WrongNamedFactory", {});
            state.flags[0] = !rejected && !rejected.object.IsValid();
            auto restored = state.world.Inspect(state.refs[0]);
            state.flags[1] = restored && restored.state == PlayReferenceState::Ready;
            auto accepted = state.Spawn(1, {});
            state.flags[2] = accepted && state.refs[1].Object().generation >= 2;
        }
        return Core::RuntimeResult::Success();
    };
    PlayLimits limits;
    limits.maxObjects = 2;
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s, limits));
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && s.flags[1] && s.flags[2] && s.flags[4] && wrongBorn == 1 &&
              wrongDied == 1 && wrongPrepared == 0);
    JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == 4);
    JET_CHECK(fixture.Close());
    wrongScene = nullptr;
}
class OversizedObject final : public PlayObject {
    JET_OBJECT_BODY(OversizedObject, PlayObject)
public:
    explicit OversizedObject(GameFramework::Tests::ScriptScenario& s) {
        ++s.calls[7];
    }

private:
    std::array<char, 64 * 1024> data_{};
};
JET_OBJECT_IMPL_NO_FACTORY(OversizedObject, PlayObject)
JET_TEST("US5 maximum individual storage rejects a large declared type before its constructor") {
    using namespace GameFramework::Tests;
    ScriptScenario s;
    s.initial[1] = false;
    s.configure = +[](PlayTypeRegistry& types) {
        return types.Register<OversizedObject>();
    };
    s.onSetup = +[](PlayGame&, ScriptScenario& state, PlayWorld world) {
        auto large = world.Create<OversizedObject>({}, state);
        state.flags[0] = !large && large.result.Code() == Core::RuntimeResultCode::CapacityExceeded;
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    JET_CHECK(s.flags[0] && s.calls[7] == 0 && s.counters[0].starts == 1);
    JET_CHECK(fixture.Close());
}
JET_TEST(
    "US5 raw initialized and named publication cannot mint a Framework binding even inside gameplay") {
    using namespace GameFramework::Tests;
    ScriptScenario s;
    s.initial[1] = false;
    s.onFrame = +[](ScriptScenario& state, float) {
        auto access = state.runtime->Objects();
        auto out = state.refs[0].Object();
        const auto sentinel = out;
        auto result = access.CreateInitialized(
            +[](void* p) -> Core::Owned<ObjectRuntime::Object> {
                return Core::Owned<ObjectRuntime::Object>(
                    new CountedPlayObject(static_cast<HookCounters*>(p)));
            },
            &state.counters[3],
            +[](ObjectRuntime::Object&, ObjectRuntime::ObjectId, void*) noexcept { return true; },
            nullptr, out);
        auto named = access.CreateByName(state.runtime->Classes(), "CountedPlayObject");
        ObjectRuntime::ObjectTable foreign;
        auto* original = access.Resolve(sentinel);
        auto duplicate = foreign.Control().Register(*original);
        state.flags[0] = !result && out == sentinel && !named.IsValid() && !duplicate.IsValid() &&
                         original->Id() == sentinel;
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture fixture;
    JET_CHECK(OpenScript(fixture, s));
    s.runtime = &fixture.Host().Runtime();
    JET_CHECK(fixture.Host().Tick(0));
    JET_CHECK(s.flags[0] && s.counters[3].constructors == 1 && s.counters[3].destroyed == 1 &&
              s.counters[3].count == 0 && s.runtime->Objects().AliveCount() == 2);
    JET_CHECK(fixture.Close());
}
class SentinelSource final : public EngineRuntime::IGameInstanceSource {
public:
    Core::RuntimeResult Create(EngineRuntime::GameInstancePtr&) override {
        return Core::RuntimeResult::Success();
    }
};
int budgetBorn = 0, budgetMode = 0, budgetGames = 0;
std::uint32_t budgetAccepted = 0;
bool budgetRejected = false;
class BudgetSmall final : public PlayObject {
JET_OBJECT_BODY(BudgetSmall, PlayObject) public : BudgetSmall() {
        ++budgetBorn;
    }
};
JET_OBJECT_IMPL(BudgetSmall, PlayObject)
class BudgetPayload final : public PlayObject {
    JET_OBJECT_BODY(BudgetPayload, PlayObject)
public:
    BudgetPayload() {
        ++budgetBorn;
    }

private:
    std::array<char, 32 * 1024> payload_{};
};
JET_OBJECT_IMPL(BudgetPayload, PlayObject)
class BudgetGame final : public PlayGame {
protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto result = types.Register<BudgetSmall>();
        return result ? types.Register<BudgetPayload>() : result;
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld world) override {
        const std::uint32_t count =
            budgetMode ? static_cast<std::uint32_t>(
                             (8 * 1024 * 1024) / (sizeof(BudgetPayload) + sizeof(SceneComponent)))
                       : 2048;
        for (std::uint32_t i = 0; i < count; ++i) {
            auto made =
                budgetMode ? world.Create<BudgetPayload>({}) : world.Create<BudgetSmall>({});
            if (!made)
                return made.result;
            ++budgetAccepted;
        }
        const auto before = budgetBorn;
        auto denied = budgetMode ? world.Create<BudgetPayload>({}) : world.Create<BudgetSmall>({});
        budgetRejected = !denied &&
                         denied.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                         !denied.object.IsValid() && budgetBorn == before;
        return Core::RuntimeResult::Success();
    }
};
Core::Owned<PlayGame> MakeBudgetGame() {
    ++budgetGames;
    return std::make_unique<BudgetGame>();
}
JET_TEST(
    "Resources default object pending and native byte caps reject before the next constructor without per actor Asset scopes") {
    for (int mode = 0; mode < 2; ++mode) {
        budgetMode = mode;
        budgetBorn = budgetGames = 0;
        budgetAccepted = 0;
        budgetRejected = false;
        GameFramework::Tests::GameFrameworkFixture fixture;
        JET_CHECK(fixture.Open(&MakeBudgetGame));
        const auto expected =
            mode ? static_cast<std::uint32_t>((8 * 1024 * 1024) /
                                              (sizeof(BudgetPayload) + sizeof(SceneComponent)))
                 : 2048;
        JET_CHECK(budgetAccepted == expected && budgetBorn == static_cast<int>(expected) &&
                  budgetRejected);
        JET_CHECK(fixture.Host().Runtime().Objects().AliveCount() == 2 * expected &&
                  fixture.Host().Runtime().AssetStats().scopes == 2 &&
                  fixture.Host().Runtime().AssetStats().demands == 0);
        JET_CHECK(fixture.Close() && fixture.Host().Runtime().Objects().AliveCount() == 0);
        std::printf(
            "PlayBudget category=%s;accepted=%u;objectBytes=%llu;requestedNative=%llu;cap=%llu;constructorRejected=1;actorDemands=0;actorScopes=0\n",
            mode ? "nativeBytes" : "objectAndPending", expected,
            static_cast<unsigned long long>(mode ? sizeof(BudgetPayload) : sizeof(BudgetSmall)),
            static_cast<unsigned long long>(
                expected *
                ((mode ? sizeof(BudgetPayload) : sizeof(BudgetSmall)) + sizeof(SceneComponent))),
            static_cast<unsigned long long>(mode ? 8 * 1024 * 1024 : 2048));
    }
}
JET_TEST("Resources every root cap rejects oversized configuration while preserving output") {
    for (int cap = 0; cap < 13; ++cap) {
        PlayLimits limits;
        switch (cap) {
        case 0:
            limits.maxObjects = 2049;
            break;
        case 1:
            limits.maxPendingPreparations = 2049;
            break;
        case 2:
            limits.maxCommands = 4097;
            break;
        case 3:
            limits.maxTypes = 129;
            break;
        case 4:
            limits.maxVisualTuples = 65;
            break;
        case 5:
            limits.maxScopeSlots = 65;
            break;
        case 6:
            limits.maxScopeSlots = 0;
            break;
        case 7:
            limits.metadataBytes = 4 * 1024 * 1024 + 1;
            break;
        case 8:
            limits.nativeObjectBytes = 8 * 1024 * 1024 + 1;
            break;
        case 9:
            limits.maxObjectBytes = 64 * 1024 + 1;
            break;
        case 10:
            limits.maxScopeGeneration = 0;
            break;
        case 11:
            limits.maxInvocationEpoch = 2 * limits.maxObjects + 8;
            break;
        case 12:
            limits.maxInvocationEpoch = 0;
            break;
        }
        Core::Owned<EngineRuntime::IGameInstanceSource> out = std::make_unique<SentinelSource>();
        const auto* before = out.get();
        auto result = CreatePlayApplication(&MakeBudgetGame, limits, out);
        JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::InvalidArgument &&
                  out.get() == before);
    }
}
JET_TEST(
    "Resources metadata reservation boundary precedes game allocation and fixed arena is separate") {
    PlayLimits limits;
    const auto requested = GameFramework::Detail::PlaySessionAdapter::RequestedBytes(limits);
    JET_CHECK(requested <= limits.metadataBytes);
    budgetGames = 0;
    limits.metadataBytes = requested - 1;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(&MakeBudgetGame, limits, source));
    EngineRuntime::GameInstancePtr out;
    auto rejected = source->Create(out);
    JET_CHECK(!rejected && rejected.Code() == Core::RuntimeResultCode::CapacityExceeded && !out &&
              budgetGames == 0);
    limits.metadataBytes = requested;
    source.reset();
    JET_CHECK(CreatePlayApplication(&MakeBudgetGame, limits, source));
    JET_CHECK(source->Create(out) && out && budgetGames == 1);
    out.reset();
    JET_CHECK(sizeof(GameFramework::Detail::PlayApplication) <= 64 * 1024);
    std::printf(
        "PlayMetadata adapterAndArrays=%llu;fixedApplicationArena=%llu;metadataCap=%u;arenaCap=%u;gameAllocationsBeforeReservation=0;nestedGameAndAllocatorMemory=Separate\n",
        static_cast<unsigned long long>(requested),
        static_cast<unsigned long long>(sizeof(GameFramework::Detail::PlayApplication)),
        4 * 1024 * 1024, 64 * 1024);
}
JET_TEST("US5 invalid root limits and null factories preserve caller-owned output") {
    Core::Owned<EngineRuntime::IGameInstanceSource> out = std::make_unique<SentinelSource>();
    const auto* original = out.get();
    PlayLimits limits;
    JET_CHECK(!CreatePlayApplication(nullptr, limits, out) && out.get() == original);
    limits.maxObjects = 2049;
    JET_CHECK(!CreatePlayApplication(&GameFramework::Tests::CreateEmptyPlayGame, limits, out) &&
              out.get() == original);
    limits = {};
    limits.maxScopeSlots = 65;
    JET_CHECK(!CreatePlayApplication(&GameFramework::Tests::CreateEmptyPlayGame, limits, out) &&
              out.get() == original);
}
class RejectingSource final : public EngineRuntime::IGameInstanceSource {
public:
    RejectingSource(EngineRuntime::IGameInstanceSource& inner, bool throwing)
        : inner_(inner), throwing_(throwing) {
    }
    Core::RuntimeResult Create(EngineRuntime::GameInstancePtr& out) override {
        auto result = inner_.Create(out);
        if (!result)
            return result;
        if (throwing_)
            throw std::runtime_error("provisional output injection");
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Source.Provisional", "Reject provisional adapter.");
    }

private:
    EngineRuntime::IGameInstanceSource& inner_;
    bool throwing_;
};
JET_TEST("US5 provisional adapters discarded before OnInit return their application scope lease") {
    for (bool throwing : {false, true}) {
        PlayLimits limits;
        limits.maxScopeSlots = 1;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(
            CreatePlayApplication(&GameFramework::Tests::CreateEmptyPlayGame, limits, source));
        RejectingSource rejecting(*source, throwing);
        for (int attempt = 0; attempt < 3; ++attempt) {
            JetEngine::Tests::NullRenderBackend graphics;
            EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, rejecting, 1500 + attempt));
            auto result = runtime.Initialize({});
            JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::GameFailure);
            JET_CHECK(runtime.FinalizeShutdown());
        }
    }
}
JET_TEST("US5 null and throwing PlayGame factories release the unpublished session lease") {
    for (bool throwing : {false, true}) {
        PlayGameFactory factory = throwing ? +[]() -> Core::Owned<PlayGame> {
            throw std::runtime_error("game factory injection");
        }
        : +[]() -> Core::Owned<PlayGame> {
              return {};
          };
        PlayLimits limits;
        limits.maxScopeSlots = 1;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(CreatePlayApplication(factory, limits, source));
        for (int attempt = 0; attempt < 3; ++attempt) {
            JetEngine::Tests::NullRenderBackend graphics;
            EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 1600 + attempt));
            auto result = runtime.Initialize({});
            JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::GameFailure &&
                      runtime.Objects().AliveCount() == 0);
            JET_CHECK(runtime.FinalizeShutdown());
        }
    }
}
}
