#include "GameFrameworkTestFixture.h"

namespace JetEngine::GameFramework::Tests {
void HookCounters::Record(HookEvent event) noexcept {
    if (count < order.size())
        order[count++] = event;
    else
        truncated = true;
    switch (event) {
    case HookEvent::Prepare:
        ++prepares;
        break;
    case HookEvent::Start:
        ++starts;
        break;
    case HookEvent::Update:
        ++updates;
        break;
    case HookEvent::Stop:
        ++stops;
        break;
    case HookEvent::Release:
        ++releases;
        break;
    }
}
JET_OBJECT_IMPL(CountedPlayObject, PlayObject)
Core::RuntimeResult CountedPlayObject::Invoke(HookEvent event, float delta) {
    if (counters_)
        counters_->Record(event);
    return action ? action(*this, event, delta, actionState) : Core::RuntimeResult::Success();
}
Core::RuntimeResult CountedPlayObject::OnPrepare() {
    return Invoke(HookEvent::Prepare);
}
Core::RuntimeResult CountedPlayObject::OnStart() {
    return Invoke(HookEvent::Start);
}
Core::RuntimeResult CountedPlayObject::OnUpdate(float delta) {
    if (counters_)
        counters_->elapsed += delta;
    return Invoke(HookEvent::Update, delta);
}
Core::RuntimeResult CountedPlayObject::OnStop(PlayEndReason reason) {
    if (counters_)
        counters_->reason = reason;
    return Invoke(HookEvent::Stop);
}
Core::RuntimeResult CountedPlayObject::OnRelease() {
    return Invoke(HookEvent::Release);
}
Core::Owned<PlayGame> CreateEmptyPlayGame() {
    return std::make_unique<EmptyPlayGame>();
}
namespace {
class ObservationAdapter final : public EngineRuntime::IGameInstance {
public:
    ObservationAdapter(EngineRuntime::GameInstancePtr inner, FakeVisualStatus* visual,
                       CleanupControls& cleanup, CapturedDiagnostics& diagnostics)
        : inner_(std::move(inner)), visual_(visual), cleanup_(cleanup), diagnostics_(diagnostics) {
    }
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override {
        auto copy = context;
        if (visual_)
            copy.visualStatus = visual_;
        copy.diagnostics = &diagnostics_;
        return inner_->OnInit(copy);
    }
    World::WorldDesc StartupWorld() const override {
        return inner_->StartupWorld();
    }
    Core::RuntimeResult OnWorldOpening(World::World& w, const World::WorldDesc& d,
                                       Asset::AssetAccess access) override {
        return inner_->OnWorldOpening(w, d, access);
    }
    Core::RuntimeResult OnWorldReady(World::World& w) override {
        return inner_->OnWorldReady(w);
    }
    EngineRuntime::GameCleanupResult
    OnWorldClosing(World::World& w, ObjectRuntime::ObjectCloseAccess a,
                   EngineRuntime::WorldCloseReason r) override {
        ++cleanup_.closeAttempts;
        auto result = inner_->OnWorldClosing(w, a, r);
        protectedWorld_ = cleanup_.retainWorld ? &w : nullptr;
        if (protectedWorld_)
            result.releaseReady = false;
        return result;
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
        ++cleanup_.shutdownAttempts;
        auto result = inner_->OnShutdown();
        if (cleanup_.retainSession)
            result.releaseReady = false;
        return result;
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& c) override {
        return inner_->OnTick(c);
    }
    EngineRuntime::ViewpointDesc CurrentViewpoint() const override {
        return inner_->CurrentViewpoint();
    }
    EngineRuntime::ILevelPreparationHost* QueryLevelPreparationHost() noexcept override {
        return inner_->QueryLevelPreparationHost();
    }
    EngineRuntime::IAdditiveLevelHost* QueryAdditiveLevelHost() noexcept override {
        return inner_->QueryAdditiveLevelHost();
    }

private:
    EngineRuntime::GameInstancePtr inner_;
    FakeVisualStatus* visual_;
    CleanupControls& cleanup_;
    CapturedDiagnostics& diagnostics_;
    World::World* protectedWorld_ = nullptr;
};
class ObservationSource final : public EngineRuntime::IGameInstanceSource {
public:
    ObservationSource(Core::Owned<EngineRuntime::IGameInstanceSource> source,
                      FakeVisualStatus* visual, CleanupControls& cleanup,
                      CapturedDiagnostics& diagnostics)
        : source_(std::move(source)), visual_(visual), cleanup_(cleanup),
          diagnostics_(diagnostics) {
    }
    Core::RuntimeResult Create(EngineRuntime::GameInstancePtr& out) override {
        EngineRuntime::GameInstancePtr inner;
        auto result = source_->Create(inner);
        if (!result)
            return result;
        if (!inner)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Fixture.Source", "Null adapter.");
        out =
            std::make_unique<ObservationAdapter>(std::move(inner), visual_, cleanup_, diagnostics_);
        return Core::RuntimeResult::Success();
    }

private:
    Core::Owned<EngineRuntime::IGameInstanceSource> source_;
    FakeVisualStatus* visual_;
    CleanupControls& cleanup_;
    CapturedDiagnostics& diagnostics_;
};
}
GameFrameworkFixture::~GameFrameworkFixture() {
    cleanup.retainWorld = false;
    cleanup.retainSession = false;
    (void)Close();
}
Core::RuntimeResult GameFrameworkFixture::Open(PlayGameFactory factory, const PlayLimits& limits,
                                               bool fakeVisuals, Asset::IAssetByteSource* bytes,
                                               const Asset::ProjectContentDesc* content) {
    if (source_)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Fixture.Open", "Already owns an application root.");
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    auto result = CreatePlayApplication(factory, limits, source);
    if (!result)
        return result;
    bytes_ = bytes;
    content_ = content;
    source_ = std::make_unique<ObservationSource>(
        std::move(source), fakeVisuals ? &visuals : nullptr, cleanup, diagnostics);
    host_ =
        std::make_unique<JetEngine::Tests::HeadlessHost>(*source_, session_++, bytes_, content_);
    return host_->Initialize({});
}
Core::RuntimeResult GameFrameworkFixture::Reset() {
    if (!source_)
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                            "Fixture.Reset", "No application root.");
    auto result = Close();
    if (!result)
        return result;
    host_ =
        std::make_unique<JetEngine::Tests::HeadlessHost>(*source_, session_++, bytes_, content_);
    return host_->Initialize({});
}
Core::RuntimeResult GameFrameworkFixture::Close() {
    return host_ ? host_->Shutdown() : Core::RuntimeResult::Success();
}
namespace {
ScriptScenario* scriptSeed =
    nullptr; // call-scoped captureless factory seed, never a provider resolver
Core::RuntimeResult Route(CountedPlayObject& object, HookEvent hook, float delta, void* state) {
    auto& actor = *static_cast<ScriptActor*>(state);
    auto& scenario = *actor.scenario;
    struct Depth final {
        ScriptScenario& s;
        Depth(ScriptScenario& value) : s(value) {
            ++s.depth;
            if (s.depth > s.maxDepth)
                s.maxDepth = s.depth;
        }
        ~Depth() {
            --s.depth;
        }
    } depth(scenario);
    if (scenario.eventCount < scenario.events.size())
        scenario.events[scenario.eventCount++] = {hook, actor.index};
    return scenario.onHook ? scenario.onHook(object, hook, delta, actor)
                           : Core::RuntimeResult::Success();
}
class ScriptGame final : public PlayGame {
public:
    explicit ScriptGame(ScriptScenario& scenario) : s_(scenario) {
    }

protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto result = types.Register<CountedPlayObject>();
        if (!result)
            return result;
        return s_.configure ? s_.configure(types) : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld world) override {
        ++s_.gameSetups;
        s_.world = world;
        for (std::uint32_t i = 0; i < s_.initial.size(); ++i)
            if (s_.initial[i]) {
                auto result = s_.Spawn(i, s_.desc[i]);
                if (!result)
                    return result;
            }
        return s_.onSetup ? s_.onSetup(*this, s_, world) : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnFrame(float delta) override {
        ++s_.frames;
        auto result = s_.onFrame ? s_.onFrame(s_, delta) : Core::RuntimeResult::Success();
        if (!result)
            return result;
        return s_.onGameFrame ? s_.onGameFrame(*this, s_, delta) : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnLevelClosing(PlayEndReason reason) override {
        ++s_.gameClosings;
        return s_.onClosing ? s_.onClosing(*this, s_, reason) : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnShutdown() override {
        ++s_.gameShutdowns;
        return s_.onShutdown ? s_.onShutdown(*this, s_) : Core::RuntimeResult::Success();
    }

private:
    ScriptScenario& s_;
};
Core::Owned<PlayGame> MakeScriptGame() {
    return std::make_unique<ScriptGame>(*scriptSeed);
}
struct Seed final {
    ScriptScenario* previous;
    explicit Seed(ScriptScenario& s) : previous(scriptSeed) {
        scriptSeed = &s;
    }
    ~Seed() {
        scriptSeed = previous;
    }
};
}
Core::RuntimeResult ScriptScenario::Spawn(std::uint32_t index, const PlaySpawnDesc& spawn) {
    if (index >= refs.size())
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                            "Fixture.Spawn", "Invalid slot.");
    actors[index] = {this, index};
    auto made = world.Create<CountedPlayObject>(spawn, &counters[index], &Route, &actors[index]);
    if (made)
        refs[index] = made.object;
    return made.result;
}
Core::RuntimeResult OpenScript(GameFrameworkFixture& fixture, ScriptScenario& scenario,
                               const PlayLimits& limits, bool fakeVisuals,
                               Asset::IAssetByteSource* bytes,
                               const Asset::ProjectContentDesc* content) {
    Seed seed(scenario);
    return fixture.Open(&MakeScriptGame, limits, fakeVisuals, bytes, content);
}
Core::RuntimeResult ResetScript(GameFrameworkFixture& fixture, ScriptScenario& scenario) {
    Seed seed(scenario);
    return fixture.Reset();
}
}
