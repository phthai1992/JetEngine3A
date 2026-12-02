#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "ClassInfo.h"
#include "EngineRuntime.h"
#include "RuntimeDiagnostic.h"
#include "NullRenderBackend.h"
#include "InputSnapshot.h"
#include "Object.h"
#include "ObjectTable.h"
#include "World.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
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
namespace {

using namespace JetEngine;

// Lets a test observe an entity's liveness from inside the game update itself,
// which is the only vantage point that can prove destruction is not applied
// during the Tick phase that requested it.
struct EntityLivenessWatch final {
    World::EntityId entity{};
    bool watching = false;
    bool aliveDuringTick = false;
    int observations = 0;
};

EntityLivenessWatch& Watch() {
    static EntityLivenessWatch watch;
    return watch;
}

class MinimalGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "PhaseOrder";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        world_ = &world;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                        ObjectRuntime::ObjectCloseAccess closeAccess, EngineRuntime::WorldCloseReason) override {
        world_ = nullptr;
    
        return {};
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override {
        if (Watch().watching && world_ != nullptr) {
            Watch().aliveDuringTick = world_->IsAlive(Watch().entity);
            ++Watch().observations;
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
    
        return {};
    }

private:
    World::World* world_ = nullptr;
};

EngineRuntime::GameInstancePtr CreateMinimalGameInstance() {
    return std::make_unique<MinimalGameInstance>();
}

struct ReadyGraphics final {
    Tests::NullRenderBackend inner;
    ReadyGraphics() {
        inner.submitStatus = RenderBackend::SubmitStatus::Submitted;
    }
    operator RenderBackend::IRenderBackend&() noexcept {
        return inner;
    }
};

RenderBackend::RenderSurfaceDesc Surface(std::uint64_t generation) {
    return {640, 480, RenderBackend::SurfaceFormat::Unknown, 0, generation};
}

// An object that releases the entity it owns from its own destructor. This is
// the shape ADR-0011's ordering decision exists for: the object flush is step 1
// of the release phase and the World release flush is step 2, so the entity
// this destructor asks to destroy is released in the same frame rather than
// surviving a frame past its owner.
class EntityOwningObject final : public ObjectRuntime::Object {
    JET_OBJECT_BODY(EntityOwningObject, ObjectRuntime::Object)

public:
    EntityOwningObject() = default;

    ~EntityOwningObject() override {
        if (world_ != nullptr && entity_.IsValid()) {
            (void)world_->DestroyEntity(entity_);
        }
    }

    // Both borrowed for this object's life. Its lifetime is bounded by the
    // frame that destroys it, well inside the World's.
    void Own(World::World& world, World::EntityId entity) noexcept {
        world_ = &world;
        entity_ = entity;
    }

private:
    World::World* world_ = nullptr;
    World::EntityId entity_{};
};

JET_OBJECT_IMPL(EntityOwningObject, ObjectRuntime::Object)

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
// The canonical nine-phase order. Events not attributed to a frame phase
// (empty phaseName -- lifecycle events like Initialize/Shutdown) are ignored.
const std::vector<std::string> kCanonicalOrder = {
    "BeginFrame", "Input",  "WorldTransition", "Tick",     "DeferredRelease",
    "Extract",    "Render", "Present",         "EndFrame",
};

// The distinct phase-name sequence observed in the diagnostics, starting
// after `fromIndex`, collapsing consecutive repeats of the same phase.
std::vector<std::string> PhaseSequenceAfter(const Core::DiagnosticRecorder& diagnostics,
                                            std::size_t fromIndex) {
    std::vector<std::string> sequence;
    const auto& events = diagnostics.Events();
    for (std::size_t index = fromIndex; index < events.size(); ++index) {
        const std::string phase = events[index].phaseName;
        if (phase.empty()) {
            continue;
        }
        if (sequence.empty() || sequence.back() != phase) {
            sequence.push_back(phase);
        }
    }
    return sequence;
}
#endif

} // namespace

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS

JET_TEST("A normal frame's phases occur in the documented order with none skipped") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMinimalGameInstance, 1));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    const std::size_t markBeforeFrame = runtime.Diagnostics().Events().size();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());

    const auto sequence = PhaseSequenceAfter(runtime.Diagnostics(), markBeforeFrame);
    JET_CHECK(sequence == kCanonicalOrder);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST(
    "Only presentation is skipped when the surface is unusable; every other phase is reached") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMinimalGameInstance, 2));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    // No surface loaded: RenderFrame skips, but BeginFrame..DeferredRelease
    // (driven by Tick) must still all be reached.
    const std::size_t markBeforeFrame = runtime.Diagnostics().Events().size();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());

    const auto sequence = PhaseSequenceAfter(runtime.Diagnostics(), markBeforeFrame);
    const std::vector<std::string> expected = {"BeginFrame", "Input",           "WorldTransition",
                                               "Tick",       "DeferredRelease", "Present"};
    JET_CHECK(sequence == expected);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("No World is created or destroyed outside the transition phase, and no release occurs "
         "outside the release phase") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMinimalGameInstance, 3));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.CurrentWorld() != nullptr);
    const auto startupWorldId = runtime.CurrentWorld()->Id();

    // An entity destroyed ahead of a Tick call is not released at request
    // time -- it is still alive and pending until that frame's DeferredRelease
    // phase, the safe point's only producer.
    const World::EntityId entity = runtime.CurrentWorld()->CreateEntity();
    JET_CHECK(entity.IsValid());
    JET_CHECK(runtime.CurrentWorld()->DestroyEntity(entity));
    JET_CHECK(runtime.CurrentWorld()->PendingDestroyCount() == 1);
    JET_CHECK(runtime.CurrentWorld()->IsAlive(entity));

    Watch() = EntityLivenessWatch{};
    Watch().entity = entity;
    Watch().watching = true;

    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    // Observed from inside the game update: the entity was still alive while
    // gameplay executed, so nothing was released during the Tick phase.
    JET_CHECK(Watch().observations == 1);
    JET_CHECK(Watch().aliveDuringTick);
    Watch().watching = false;
    // The world identity did not change: no world was created or destroyed
    // by a Tick call carrying no pending transition request.
    JET_CHECK(runtime.CurrentWorld()->Id() == startupWorldId);
    // The release applied during this Tick's DeferredRelease phase.
    JET_CHECK(!runtime.CurrentWorld()->IsAlive(entity));
    JET_CHECK(runtime.CurrentWorld()->PendingDestroyCount() == 0);
    JET_CHECK(runtime.CurrentWorld()->AliveEntityCount() == 0);

    // A World transition is requested but, like the release above, is only
    // applied in the next Tick's WorldTransition phase -- never immediately.
    World::WorldDesc next;
    next.name = "Next";
    JET_CHECK(runtime.RequestOpenWorld(next));
    JET_CHECK(runtime.CurrentWorld()->Id() == startupWorldId);
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.CurrentWorld()->Id() != startupWorldId);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("The reserved Extract and Render phases modify no engine, world, or game state") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMinimalGameInstance, 4));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    const auto worldIdBefore = runtime.CurrentWorld()->Id();
    const auto worldGenerationBefore = runtime.CurrentWorld()->Generation();
    const auto worldPhaseBefore = runtime.CurrentWorld()->Phase();
    const auto worldTimeBefore = runtime.CurrentWorld()->TimeSeconds();
    const auto sessionBefore = runtime.Session();
    const auto surfaceGenerationBefore = runtime.SurfaceGeneration();

    JET_CHECK(runtime.RenderFrame());

    JET_CHECK(runtime.CurrentWorld()->Id() == worldIdBefore);
    JET_CHECK(runtime.CurrentWorld()->Generation() == worldGenerationBefore);
    JET_CHECK(runtime.CurrentWorld()->Phase() == worldPhaseBefore);
    JET_CHECK(runtime.CurrentWorld()->TimeSeconds() == worldTimeBefore);
    JET_CHECK(runtime.Session() == sessionBefore);
    JET_CHECK(runtime.SurfaceGeneration() == surfaceGenerationBefore);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("The transform settle runs inside DeferredRelease after the release flush, before "
         "Extract, and Render never runs before Extract in the same frame") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMinimalGameInstance, 6));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    const std::size_t markBeforeFrame = runtime.Diagnostics().Events().size();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    JET_CHECK(runtime.RenderFrame());

    // FR-005's snapshot validity window rests on this ordering: the world is
    // fully settled when DeferredRelease ends, Extract reads it, Render only
    // ever consumes what Extract produced.
    const auto& events = runtime.Diagnostics().Events();
    std::size_t flushIndex = 0;
    std::size_t settleIndex = 0;
    std::size_t firstExtractIndex = 0;
    std::size_t firstRenderIndex = 0;
    bool sawFlush = false;
    bool sawSettle = false;
    bool sawExtract = false;
    bool sawRender = false;
    for (std::size_t index = markBeforeFrame; index < events.size(); ++index) {
        const auto& event = events[index];
        const std::string phase = event.phaseName;
        if (!sawFlush && event.stage == "DeferredRelease") {
            JET_CHECK(phase == "DeferredRelease");
            flushIndex = index;
            sawFlush = true;
        }
        if (!sawSettle && event.stage == "World.TransformSettle") {
            JET_CHECK(phase == "DeferredRelease");
            settleIndex = index;
            sawSettle = true;
        }
        if (!sawExtract && phase == "Extract") {
            firstExtractIndex = index;
            sawExtract = true;
        }
        if (!sawRender && phase == "Render") {
            firstRenderIndex = index;
            sawRender = true;
        }
    }
    JET_CHECK(sawFlush);
    JET_CHECK(sawSettle);
    JET_CHECK(sawExtract);
    JET_CHECK(sawRender);
    JET_CHECK(flushIndex < settleIndex);
    JET_CHECK(settleIndex < firstExtractIndex);
    JET_CHECK(firstExtractIndex < firstRenderIndex);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("DeferredRelease performs its three steps in the pinned order: object flush, World "
         "release flush, transform settle") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMinimalGameInstance, 7));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    // Two frames, because SC-008 says "in 100% of observed frames" -- an order
    // that held once and not again would be an accident, not an invariant.
    for (int frame = 0; frame < 2; ++frame) {
        const std::size_t markBeforeFrame = runtime.Diagnostics().Events().size();
        JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

        const auto& events = runtime.Diagnostics().Events();
        std::size_t objectFlushIndex = 0;
        std::size_t worldFlushIndex = 0;
        std::size_t settleIndex = 0;
        bool sawObjectFlush = false;
        bool sawWorldFlush = false;
        bool sawSettle = false;
        for (std::size_t index = markBeforeFrame; index < events.size(); ++index) {
            const auto& event = events[index];
            if (!sawObjectFlush && event.stage == "ObjectRelease") {
                // Each step is attributed to the release phase, so the order is
                // observable in the diagnostic trace rather than only by
                // reading the engine source.
                JET_CHECK(std::string(event.phaseName) == "DeferredRelease");
                objectFlushIndex = index;
                sawObjectFlush = true;
            }
            if (!sawWorldFlush && event.stage == "DeferredRelease") {
                JET_CHECK(std::string(event.phaseName) == "DeferredRelease");
                worldFlushIndex = index;
                sawWorldFlush = true;
            }
            if (!sawSettle && event.stage == "World.TransformSettle") {
                JET_CHECK(std::string(event.phaseName) == "DeferredRelease");
                settleIndex = index;
                sawSettle = true;
            }
        }
        JET_CHECK(sawObjectFlush);
        JET_CHECK(sawWorldFlush);
        JET_CHECK(sawSettle);
        JET_CHECK(objectFlushIndex < worldFlushIndex);
        JET_CHECK(worldFlushIndex < settleIndex);
    }

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A recorded diagnostic event's world generation matches the World current at that time") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMinimalGameInstance, 5));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    const auto firstGeneration = runtime.CurrentWorld()->Generation();

    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    World::WorldDesc next;
    next.name = "Next";
    JET_CHECK(runtime.RequestOpenWorld(next));
    const std::size_t markBeforeTransition = runtime.Diagnostics().Events().size();
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    const auto secondGeneration = runtime.CurrentWorld()->Generation();
    JET_CHECK(secondGeneration != firstGeneration);

    // Every event recorded from this Tick call onward (i.e. after the
    // transition applied) carries the new World's generation, not the old
    // one -- the diagnostic's worldGeneration field tracks the actual
    // current World, not a value frozen at some earlier call site.
    const auto& events = runtime.Diagnostics().Events();
    bool sawDeferredRelease = false;
    for (std::size_t index = markBeforeTransition; index < events.size(); ++index) {
        if (events[index].phaseName == std::string("DeferredRelease")) {
            JET_CHECK(events[index].worldGeneration == secondGeneration);
            sawDeferredRelease = true;
        }
    }
    JET_CHECK(sawDeferredRelease);

    JET_CHECK(runtime.FinalizeShutdown());
}

#endif // JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS

// Deliberately outside the diagnostics gate: this is a behaviour, not a trace,
// and it must hold in a configuration built without runtime diagnostics too.
JET_TEST("An object destroyed in the release flush has the entity its destructor releases gone "
         "in the same frame (contract C7)") {
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateMinimalGameInstance, 8));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    World::World* world = runtime.CurrentWorld();
    JET_CHECK(world != nullptr);

    const World::EntityId entity = world->CreateEntity();
    JET_CHECK(entity.IsValid());

    const ObjectRuntime::ObjectId owner = runtime.Objects().Create<EntityOwningObject>();
    JET_CHECK(owner.IsValid());
    auto* ownerObject = ObjectRuntime::Cast<EntityOwningObject>(runtime.Objects().Resolve(owner));
    JET_CHECK(ownerObject != nullptr);
    ownerObject->Own(*world, entity);

    JET_CHECK(runtime.Objects().Destroy(owner));
    // Still there: destruction is a request, and nothing has reached the
    // release phase yet.
    JET_CHECK(runtime.Objects().Resolve(owner) != nullptr);
    JET_CHECK(world->IsAlive(entity));

    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    // One frame. Step 1 destroyed the object, its destructor asked the World to
    // destroy the entity, and step 2 applied that request -- which is exactly
    // why the object flush is ahead of the World release flush. Reversed, the
    // entity would have outlived its owner by a frame.
    JET_CHECK(runtime.Objects().Resolve(owner) == nullptr);
    JET_CHECK(runtime.Objects().AliveCount() == 0);
    JET_CHECK(!world->IsAlive(entity));
    JET_CHECK(world->PendingDestroyCount() == 0);

    JET_CHECK(runtime.FinalizeShutdown());
}

// ---------------------------------------------------------------------------
// T037 -- the input commitment happens in FramePhase::Input, before the game
// update of the same frame (FR-008, contract C10)
// ---------------------------------------------------------------------------

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS

namespace {

// A game that answers one question: what did the session's committed input
// say while my update was running? Recorded through the session accessor
// rather than through the update context, because the context's reference is
// the thing under test.
struct CommitWatch final {
    std::uint64_t sequenceDuringUpdate = 0;
    int updates = 0;
};

CommitWatch& Commit() {
    static CommitWatch watch;
    return watch;
}

class CommitObservingGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override {
        engine_ = &context.engine;
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "CommitOrder";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                        ObjectRuntime::ObjectCloseAccess closeAccess, EngineRuntime::WorldCloseReason) override {
    
        return {};
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override {
        if (engine_ != nullptr) {
            Commit().sequenceDuringUpdate = EngineRuntime::SessionInput(*engine_).sampleSequence;
        }
        ++Commit().updates;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
    
        return {};
    }

private:
    EngineRuntime::EngineRuntime* engine_ = nullptr;
};

EngineRuntime::GameInstancePtr CreateCommitObservingGameInstance() {
    return std::make_unique<CommitObservingGameInstance>();
}

} // namespace

JET_TEST("The frame's input is committed during the Input phase, before the game update") {
    Commit() = CommitWatch{};
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateCommitObservingGameInstance, 9));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    Application::InputSnapshot supplied{};
    supplied.sampleSequence = 77;
    supplied.down = Application::ToInputButtonMask(Application::InputButton::Space);

    const std::size_t markBeforeFrame = runtime.Diagnostics().Events().size();
    JET_CHECK(runtime.Tick(1.0 / 60.0, supplied));

    // The behavioural half: by the time the game update ran, the session's own
    // committed sample already carried this frame's values. A commitment made
    // later -- or not made at all -- leaves the previous frame's sequence here.
    JET_CHECK(Commit().updates == 1);
    JET_CHECK(Commit().sequenceDuringUpdate == 77);

    // The traced half: the commitment event is attributed to the Input phase
    // and precedes the game update event of the same frame. The message
    // carries the committed sequence, so this asserts the commitment rather
    // than merely a label printed in the right place.
    const auto& events = runtime.Diagnostics().Events();
    std::size_t commitIndex = 0;
    std::size_t gameTickIndex = 0;
    bool sawCommit = false;
    bool sawGameTick = false;
    for (std::size_t index = markBeforeFrame; index < events.size(); ++index) {
        const auto& event = events[index];
        if (!sawCommit && event.stage == "InputSnapshot") {
            JET_CHECK(std::string(event.phaseName) == "Input");
            JET_CHECK(std::string(event.message) == "sampleSequence=77");
            commitIndex = index;
            sawCommit = true;
        }
        if (!sawGameTick && event.stage == "Game.Tick") {
            JET_CHECK(std::string(event.phaseName) == "Tick");
            gameTickIndex = index;
            sawGameTick = true;
        }
    }
    JET_CHECK(sawCommit);
    JET_CHECK(sawGameTick);
    JET_CHECK(commitIndex < gameTickIndex);

    JET_CHECK(runtime.FinalizeShutdown());
}

#endif // JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
JET_TEST("Bounded diagnostics preserve critical records and count ordinary eviction") {
    JetEngine::Core::DiagnosticRecorder recorder;
    recorder.Record("Session.Open");
    for (unsigned i = 0; i < 5000; ++i)
        recorder.Record("Frame", JetEngine::Core::DiagnosticOutcome::Success, 1, 1, "value",
                        "Tick");
    JET_CHECK(recorder.Events().size() == 4097);
    JET_CHECK(recorder.Events().front().stage == "Session.Open");
    JET_CHECK(recorder.Retention().ordinaryDropped == 904);
    JET_CHECK(!recorder.Retention().Inconclusive());
    for (unsigned i = 0; i < 1100; ++i)
        recorder.Record("Session.Close");
    JET_CHECK(recorder.Events().size() == 5120);
    JET_CHECK(recorder.Retention().criticalDropped == 77);
    JET_CHECK(recorder.Retention().Inconclusive());
}
JET_TEST("Diagnostic values own bounded phase and message text") {
    JetEngine::Core::DiagnosticRecorder recorder;
    char phase[] = "Tick";
    const std::string longMessage(128, 'x');
    recorder.Record("Frame", JetEngine::Core::DiagnosticOutcome::Success, 1, 1, longMessage.c_str(),
                    phase);
    phase[0] = 'X';
    JET_CHECK(recorder.Events()[0].phaseName == "Tick");
    JET_CHECK(recorder.Events()[0].message.size() == 95);
    JET_CHECK(recorder.Retention().truncated == 1);
}

#include "../Private/BoundedWorkExecutor.h"
JET_TEST("Bounded executor fences zero one and two workers and rejects saturation") {
    using Executor = JetEngine::EngineRuntime::Private::BoundedWorkExecutor;
    for (unsigned workers = 0; workers < 3; ++workers) {
        Executor executor(workers);
        std::array<unsigned, 64> values{};
        for (auto& value : values) {
            Executor::Work work;
            work.context = &value;
            work.prepare = [](void* context) {
                ++*static_cast<unsigned*>(context);
            };
            work.access[0] = {reinterpret_cast<std::uintptr_t>(&value), sizeof(value), true};
            JET_CHECK(executor.Admit(work));
        }
        Executor::Work extra;
        extra.prepare = [](void*) {
        };
        JET_CHECK(!executor.Admit(extra));
        executor.Fence();
        for (auto value : values)
            JET_CHECK(value == 1);
        JET_CHECK(executor.Pending() == 0);
    }
}
JET_TEST("Bounded executor observes cancellation before preparation") {
    using Executor = JetEngine::EngineRuntime::Private::BoundedWorkExecutor;
    Executor executor(2);
    std::atomic<bool> cancelled{true};
    unsigned value = 0;
    Executor::Work work;
    work.context = &value;
    work.cancelled = &cancelled;
    work.prepare = [](void* context) {
        ++*static_cast<unsigned*>(context);
    };
    JET_CHECK(executor.Admit(work));
    executor.Fence();
    JET_CHECK(value == 0);
}

JET_TEST("Cancellation during a fence acknowledges running work and skips queued records") {
    using Executor = JetEngine::EngineRuntime::Private::BoundedWorkExecutor;
    for (unsigned workers = 0; workers < 3; ++workers) {
        Executor executor(workers);
        std::atomic<unsigned> entered{0};
        std::atomic<bool> cancelled{false}, release{false};
        struct Context {
            std::atomic<unsigned>* entered;
            std::atomic<bool>* release;
            unsigned value = 0;
        };
        std::array<Context, 64> contexts{};
        for (auto& context : contexts) {
            context.entered = &entered;
            context.release = &release;
            Executor::Work work;
            work.context = &context;
            work.cancelled = &cancelled;
            work.prepare = [](void* pointer) {
                auto& value = *static_cast<Context*>(pointer);
                ++*value.entered;
                while (!value.release->load(std::memory_order_acquire))
                    std::this_thread::yield();
                ++value.value;
            };
            work.access[0] = {reinterpret_cast<std::uintptr_t>(&context.value),
                              sizeof(context.value), true};
            JET_CHECK(executor.Admit(work));
        }
        const unsigned running = workers ? workers : 1;
        std::thread controller([&] {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (entered.load() < running && std::chrono::steady_clock::now() < deadline)
                std::this_thread::yield();
            cancelled.store(true, std::memory_order_release);
            release.store(true, std::memory_order_release);
        });
        executor.Fence();
        controller.join();
        unsigned applied = 0;
        for (const auto& context : contexts)
            applied += context.value;
        JET_CHECK(applied == running && entered.load() == running && executor.Pending() == 0);
    }
}

JET_TEST("Shipping diagnostics sample ordinary frames and never sample failures") {
    JetEngine::Core::DiagnosticRecorder recorder;
    recorder.SetFrame(1);
    recorder.Record("Frame", JetEngine::Core::DiagnosticOutcome::Success, 1, 1, "value", "Tick");
    const auto expected = JetEngine::BuildConfig::RuntimeDiagnostics ? 1u : 0u;
    JET_CHECK(recorder.Events().size() == expected);
    recorder.Record("Failure", JetEngine::Core::DiagnosticOutcome::Failure, 1, 1, "value", "Tick");
    JET_CHECK(recorder.Events().size() == expected + 1);
    recorder.SetFrame(120);
    recorder.Record("Frame", JetEngine::Core::DiagnosticOutcome::Success, 1, 1, "value", "Tick");
    JET_CHECK(recorder.Events().size() == expected + 2);
}

JET_TEST("Diagnostic export bounds its queue and preserves failed export evidence") {
    JetEngine::Core::DiagnosticExportQueue queue;
    JET_CHECK(queue.Enqueue("one", 3));
    JET_CHECK(queue.Enqueue("two", 3));
    JET_CHECK(!queue.Enqueue("three", 5));
    JET_CHECK(queue.Dropped() == 1);
    unsigned calls = 0;
    JET_CHECK(queue.DrainOne(
        [](const char* bytes, std::size_t size, void* value) {
            ++*static_cast<unsigned*>(value);
            return size == 3 && bytes[0] == 'o';
        },
        &calls));
    JET_CHECK(!queue.DrainOne([](const char*, std::size_t, void*) { return false; }, nullptr));
    JET_CHECK(queue.Failed() == 1 && queue.Inconclusive() && calls == 1);
}

JET_TEST("Captured World settlement has identical owner apply with zero one or two workers") {
    using Executor = JetEngine::EngineRuntime::Private::BoundedWorkExecutor;
    for (unsigned workers = 0; workers < 3; ++workers) {
        World::World world(World::WorldId{301}, 1);
        std::vector<World::EntityId> ids;
        for (unsigned i = 0; i < 256; ++i) {
            ids.push_back(world.CreateEntity());
            auto local = Math::Transform::Identity();
            local.translation = Math::Vec3(1, 0, 0);
            JET_CHECK(world.SetLocalTransform(ids.back(), local));
            if (i)
                JET_CHECK(world.SetParent(ids.back(), ids[i - 1]));
        }
        World::World::SettlementWork captured;
        JET_CHECK(world.CaptureSettlement(captured));
        Executor executor(workers);
        Executor::Work work;
        work.context = &captured;
        work.prepare = [](void* value) {
            World::World::Prepare(*static_cast<World::World::SettlementWork*>(value));
        };
        const auto ranges = captured.Access();
        for (unsigned i = 0; i < ranges.size(); ++i)
            work.access[i] = {ranges[i].begin, ranges[i].size, ranges[i].write};
        JET_CHECK(executor.Admit(work));
        executor.Fence();
        JET_CHECK(world.ApplySettlement(captured));
        auto matrix = Math::Mat4::Identity();
        JET_CHECK(world.GetWorldMatrix(ids.back(), matrix));
        JET_CHECK(float(matrix.Col(3).x) == 256.f);
        JET_CHECK(world.CaptureSettlement(captured));
        JET_CHECK(world.SetParent(ids.back(), ids.front()));
        World::World::Prepare(captured);
        JET_CHECK(world.ApplySettlement(captured).Code() == Core::RuntimeResultCode::Cancelled);
    }
}

JET_TEST("Overlapping preparation writes serialize in stable admission order") {
    using Executor = JetEngine::EngineRuntime::Private::BoundedWorkExecutor;
    struct Context {
        unsigned* value;
        unsigned expected;
        bool* correct;
    };
    Executor executor(2);
    unsigned value = 0;
    bool correct = true;
    std::array<Context, 64> contexts{};
    for (unsigned i = 0; i < contexts.size(); ++i) {
        contexts[i] = {&value, i, &correct};
        Executor::Work work;
        work.context = &contexts[i];
        work.prepare = [](void* pointer) {
            auto& context = *static_cast<Context*>(pointer);
            if (*context.value != context.expected)
                *context.correct = false;
            ++*context.value;
        };
        work.access[0] = {reinterpret_cast<std::uintptr_t>(&value), sizeof(value), true};
        JET_CHECK(executor.Admit(work));
    }
    executor.Fence();
    JET_CHECK(correct && value == 64);
}

JET_TEST("Diagnostic rotation requires a complete export acknowledgement and a fresh interval") {
    Core::DiagnosticRecorder recorder;
    recorder.Record("Session.Open");
    recorder.Clear();
    JET_CHECK(recorder.Events().size() == 1 && recorder.Retention().interval == 1);
    JET_CHECK(!recorder.AcknowledgeExport(0));
    const auto sequence = recorder.Events().back().sequence;
    JET_CHECK(recorder.AcknowledgeExport(sequence));
    recorder.Clear();
    JET_CHECK(recorder.Events().empty() && recorder.Retention().interval == 2);
    recorder.Record("Session.Close");
    JET_CHECK(recorder.Events().back().sequence > sequence);
}

JET_TEST("Compact settlement preserves reverse-slot rotation and scale") {
    World::World world(World::WorldId{302}, 1);
    const auto child = world.CreateEntity(), parent = world.CreateEntity();
    auto local = Math::Transform::Identity();
    local.translation = Math::Vec3(1, 0, 0);
    JET_CHECK(world.SetLocalTransform(child, local));
    local.translation = Math::Vec3(5, 0, 0);
    local.scale = Math::Vec3(2, 3, 4);
    local.rotation = Math::Quaternion(0, 0, 0.70710678f, 0.70710678f);
    JET_CHECK(world.SetLocalTransform(parent, local));
    JET_CHECK(world.SetParent(child, parent));
    World::World::SettlementWork captured;
    JET_CHECK(world.CaptureSettlement(captured));
    World::World::Prepare(captured);
    JET_CHECK(world.ApplySettlement(captured));
    auto matrix = Math::Mat4::Identity();
    JET_CHECK(world.GetWorldMatrix(child, matrix));
    JET_CHECK(std::abs(float(matrix.Col(3).x) - 5.f) < 0.001f &&
              std::abs(float(matrix.Col(3).y) - 2.f) < 0.001f);
}

namespace JetEngine::Core {
struct DiagnosticRecorderTestAccess {
    static DiagnosticRetentionStats& Stats(DiagnosticRecorder& recorder) {
        return recorder.retention_;
    }
    static void Sequence(DiagnosticRecorder& recorder, std::uint64_t value) {
        recorder.nextSequence_ = value;
    }
};
struct DiagnosticExportQueueTestAccess {
    static void NearSaturation(DiagnosticExportQueue& queue) {
        queue.dropped_ = UINT64_MAX - 1;
        queue.failed_ = UINT64_MAX - 1;
    }
};
}
JET_TEST("Diagnostic counters saturate and exhausted sequences never alias earlier records") {
    Core::DiagnosticRecorder recorder;
    auto& counters = Core::DiagnosticRecorderTestAccess::Stats(recorder);
    counters.ordinaryAccepted = UINT64_MAX - 1;
    counters.truncated = UINT64_MAX - 1;
    const std::string message(128, 'x');
    for (unsigned i = 0; i < 2; ++i)
        recorder.Record("Frame", Core::DiagnosticOutcome::Success, 1, 1, message.c_str(), "Tick");
    JET_CHECK(counters.ordinaryAccepted == UINT64_MAX && counters.truncated == UINT64_MAX);
    counters.criticalDropped = UINT64_MAX - 1;
    Core::DiagnosticRecorderTestAccess::Sequence(recorder, UINT64_MAX);
    recorder.Record("Session.Close");
    recorder.Record("Session.Close");
    JET_CHECK(counters.criticalDropped == UINT64_MAX && recorder.Events().size() == 2 &&
              counters.Inconclusive());
}
JET_TEST("Diagnostic export drop and failure counters saturate without hiding loss") {
    Core::DiagnosticExportQueue queue;
    Core::DiagnosticExportQueueTestAccess::NearSaturation(queue);
    JET_CHECK(queue.Enqueue("one", 3) && queue.Enqueue("two", 3));
    JET_CHECK(!queue.Enqueue("overflow", 8) && !queue.Enqueue("overflow", 8));
    JET_CHECK(queue.Dropped() == UINT64_MAX);
    const auto fail = [](const char*, std::size_t, void*) -> bool {
        throw 1;
    };
    JET_CHECK(!queue.DrainOne(fail, nullptr) && !queue.DrainOne(fail, nullptr));
    JET_CHECK(queue.Failed() == UINT64_MAX && queue.Inconclusive());
}
