#pragma once
#include "Host/PlayApplication.h"
#include "PlayObject.h"
#include "HeadlessHost.h"
#include "GameContentStatus.h"
#include <array>
#include <cstring>

namespace JetEngine::GameFramework::Tests {
enum class HookEvent { Prepare, Start, Update, Stop, Release };
struct HookCounters final {
    std::uint64_t constructors = 0, destroyed = 0;
    std::uint64_t prepares = 0, starts = 0, updates = 0, stops = 0, releases = 0;
    double elapsed = 0;
    PlayEndReason reason = PlayEndReason::None;
    std::array<HookEvent, 128> order{};
    std::size_t count = 0;
    bool truncated = false, constructorHadIdentity = false;
    void Record(HookEvent event) noexcept;
};
class CountedPlayObject : public PlayObject {
    JET_OBJECT_BODY(CountedPlayObject, PlayObject)
public:
    using Action = Core::RuntimeResult (*)(CountedPlayObject&, HookEvent, float, void*);
    explicit CountedPlayObject(HookCounters* counters = nullptr, Action callback = nullptr,
                               void* state = nullptr)
        : action(callback), actionState(state), counters_(counters) {
        if (counters_) {
            ++counters_->constructors;
            counters_->constructorHadIdentity = Id().IsValid();
        }
    }
    ~CountedPlayObject() override {
        if (counters_)
            ++counters_->destroyed;
    }
    Action action = nullptr;
    void* actionState = nullptr;

protected:
    Core::RuntimeResult OnPrepare() override;
    Core::RuntimeResult OnStart() override;
    Core::RuntimeResult OnUpdate(float) override;
    Core::RuntimeResult OnStop(PlayEndReason) override;
    Core::RuntimeResult OnRelease() override;

private:
    Core::RuntimeResult Invoke(HookEvent, float = 0);
    HookCounters* counters_;
};
class EmptyPlayGame : public PlayGame {};
Core::Owned<PlayGame> CreateEmptyPlayGame();

// Synthetic observations prove only query mapping/order, never GPU readiness.
class FakeVisualStatus final : public EngineRuntime::IGameVisualStatus {
public:
    std::uint32_t calls = 0;
    EngineRuntime::GameVisualQuery lastQuery{};
    EngineRuntime::GameVisualObservation observation{};
    bool stampIdentity = true;
    Core::RuntimeResult Query(const EngineRuntime::GameVisualQuery& query,
                              EngineRuntime::GameVisualObservation& out) override {
        ++calls;
        lastQuery = query;
        out = observation;
        if (stampIdentity) {
            out.sessionGeneration = query.sessionGeneration;
            out.world = query.world;
            out.worldGeneration = query.worldGeneration;
            out.sceneScope = query.sceneScope;
        }
        return Core::RuntimeResult::Success();
    }
};
struct CleanupControls final {
    bool retainWorld = false, retainSession = false;
    std::uint32_t closeAttempts = 0, shutdownAttempts = 0;
};
class CapturedDiagnostics final : public EngineRuntime::IGameDiagnosticSink {
public:
    struct Entry {
        std::array<char, 49> stage{};
        std::array<char, 513> message{};
    };
    std::array<Entry, 64> entries{};
    std::uint32_t count = 0;
    std::uint64_t dropped = 0;
    void Record(const char* stage, const char* message) noexcept override {
        if (count == entries.size()) {
            ++dropped;
            return;
        }
        auto& entry = entries[count++];
        if (stage)
            std::strncpy(entry.stage.data(), stage, entry.stage.size() - 1);
        if (message)
            std::strncpy(entry.message.data(), message, entry.message.size() - 1);
    }
    bool Contains(const char* text) const noexcept {
        for (std::uint32_t i = 0; i < count; ++i)
            if (std::strstr(entries[i].message.data(), text))
                return true;
        return false;
    }
};
// Root precedes host in ownership order and survives Reset. No test support
// enters production, and no Engine-owned helper includes a Framework header.
class GameFrameworkFixture final {
public:
    ~GameFrameworkFixture();
    Core::RuntimeResult Open(PlayGameFactory, const PlayLimits& limits = {},
                             bool fakeVisuals = false, Asset::IAssetByteSource* bytes = nullptr,
                             const Asset::ProjectContentDesc* content = nullptr);
    Core::RuntimeResult Reset();
    Core::RuntimeResult Close();
    JetEngine::Tests::HeadlessHost& Host() {
        return *host_;
    }
    FakeVisualStatus visuals;
    CleanupControls cleanup;
    CapturedDiagnostics diagnostics;

private:
    Core::Owned<EngineRuntime::IGameInstanceSource> source_;
    Core::Owned<JetEngine::Tests::HeadlessHost> host_;
    std::uint64_t session_ = 1100;
    Asset::IAssetByteSource* bytes_ = nullptr;
    const Asset::ProjectContentDesc* content_ = nullptr;
};
struct ScriptScenario;
struct ScriptActor final {
    ScriptScenario* scenario = nullptr;
    std::uint32_t index = 0;
};
struct ScriptEvent final {
    HookEvent hook = HookEvent::Prepare;
    std::uint32_t actor = 0;
};
struct ScriptScenario final {
    std::array<HookCounters, 4> counters{};
    std::array<PlayObjectRef, 4> refs{};
    std::array<ScriptActor, 4> actors{};
    std::array<bool, 4> initial = {true, true, false, false};
    std::array<PlaySpawnDesc, 4> desc{};
    PlayWorld world, savedWorld;
    PlayObjectRef foreign{};
    PlayInputView retainedInput;
    Application::InputSnapshot copiedInput{};
    PlayObjectBorrow<CountedPlayObject> retainedBorrow;
    PlayVisual visual{};
    std::array<PlayVisualStatus, 4> visualStatus{};
    std::array<float, 4> positions{};
    Core::RuntimeResult (*onHook)(CountedPlayObject&, HookEvent, float, ScriptActor&) = nullptr;
    Core::RuntimeResult (*onFrame)(ScriptScenario&, float) = nullptr;
    Core::RuntimeResult (*configure)(PlayTypeRegistry&) = nullptr;
    Core::RuntimeResult (*onSetup)(PlayGame&, ScriptScenario&, PlayWorld) = nullptr;
    Core::RuntimeResult (*onGameFrame)(PlayGame&, ScriptScenario&, float) = nullptr;
    Core::RuntimeResult (*onClosing)(PlayGame&, ScriptScenario&, PlayEndReason) = nullptr;
    Core::RuntimeResult (*onShutdown)(PlayGame&, ScriptScenario&) = nullptr;
    // Native edge tests use a session borrow only to resolve a temporary
    // receiver; ordinary game examples continue to use the gameplay API.
    EngineRuntime::EngineRuntime* runtime = nullptr;
    std::array<ScriptEvent, 128> events{};
    std::size_t eventCount = 0;
    std::uint32_t depth = 0, maxDepth = 0, frames = 0;
    std::uint32_t gameSetups = 0, gameClosings = 0, gameShutdowns = 0;
    std::array<bool, 16> flags{};
    std::array<int, 16> calls{};
    Core::RuntimeResult Spawn(std::uint32_t, const PlaySpawnDesc&);
};
Core::RuntimeResult OpenScript(GameFrameworkFixture&, ScriptScenario&,
                               const PlayLimits& limits = {}, bool fakeVisuals = false,
                               Asset::IAssetByteSource* bytes = nullptr,
                               const Asset::ProjectContentDesc* content = nullptr);
Core::RuntimeResult ResetScript(GameFrameworkFixture&, ScriptScenario&);
}
