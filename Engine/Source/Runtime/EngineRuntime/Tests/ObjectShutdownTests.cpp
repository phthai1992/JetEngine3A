// The engine session's teardown paths, seen from the object table.
//
// ADR-0011 says object destruction is applied only at a safe point, and names
// the two frame phases that are ones. Both of those are reached from Tick. The
// session also closes a World from two places that are *not* in a frame --
// BeginShutdown and the startup-failure rollback -- and a World close is a World
// close: the game gets OnWorldClosing there exactly as it does at a switch, and
// whatever it asks for there has to be honoured the same way.
//
// These cases pin that. They are deliberately driven through a real session
// rather than by calling the callbacks by hand, because what is under test is
// where the session opens a scope and where it flushes, which is invisible from
// the callbacks' own side.
#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "IGameInstance.h"
#include "InputSnapshot.h"
#include "NullRenderBackend.h"
#include "Object.h"
#include "ObjectId.h"
#include "ObjectTable.h"
#include "World.h"
#include "WorldDesc.h"

#include <memory>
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

namespace {

using namespace JetEngine;

// Behaviour-free: what is under test is when the session releases it, not what
// it does.
class TrackedObject final : public ObjectRuntime::Object {
    JET_OBJECT_BODY(TrackedObject, ObjectRuntime::Object)
public:
    TrackedObject() = default;
};

// What the game did, and what the table said while it was doing it. Kept
// outside the instance because the session owns and destroys the instance, and
// a test has to read this after that has happened.
struct ShutdownObservation final {
    ObjectRuntime::ObjectId immediate{};
    ObjectRuntime::ObjectId deferred{};
    int closings = 0;
    // Read inside OnWorldClosing, which is the only place that can see them.
    bool safePointOpenAtClose = false;
    bool immediateSucceeded = false;
    bool failNextOpening = false;
    ObjectRuntime::ObjectCloseAccess retainedClose;
    bool wrongThreadRejected = false;
    bool creationRejected = false;
};

ShutdownObservation* gObservation = nullptr;

// Owns two objects per World: one it releases immediately on close, one it
// releases deferred. Between them they cover both halves of contract C4 on a
// path the frame loop never runs.
class ObjectOwningGame final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override {
        engine_ = &context.engine;
        return Core::RuntimeResult::Success();
    }

    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "Startup";
        return desc;
    }

    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&,
                                       Asset::AssetAccess) override {
        auto objects = engine_->Objects();
        gObservation->immediate = objects.Create<TrackedObject>();
        gObservation->deferred = objects.Create<TrackedObject>();
        if (gObservation->failNextOpening) {
            gObservation->failNextOpening = false;
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Populate",
                                                "Injected populate failure.");
        }
        return Core::RuntimeResult::Success();
    }

    EngineRuntime::GameCleanupResult
    OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess closeAccess,
                   EngineRuntime::WorldCloseReason) override {
        ++gObservation->closings;
        auto objects = engine_->Objects();
        gObservation->retainedClose = closeAccess;
        gObservation->creationRejected = !objects.Create<TrackedObject>().IsValid();
        bool rejected = false;
        std::thread worker(
            [&] { rejected = !closeAccess.DestroyImmediate(gObservation->immediate); });
        worker.join();
        gObservation->wrongThreadRejected = rejected;
        // ADR-0011 names the world-closing path as DestroyImmediate's one
        // anticipated caller, so this is that caller, asking the question the
        // contract says it may ask.
        gObservation->safePointOpenAtClose = closeAccess.IsActive();
        gObservation->immediateSucceeded = closeAccess.DestroyImmediate(gObservation->immediate);
        (void)objects.Destroy(gObservation->deferred);
        gObservation->immediate = ObjectRuntime::ObjectId{};
        gObservation->deferred = ObjectRuntime::ObjectId{};
        return {};
    }

    EngineRuntime::GameCleanupResult OnShutdown() override {
        return {};
    }

private:
    EngineRuntime::EngineRuntime* engine_ = nullptr;
};

EngineRuntime::GameInstancePtr CreateObjectOwningGame() {
    return std::make_unique<ObjectOwningGame>();
}

} // namespace

JET_TEST("Copied closing access expires after transition failed open and shutdown in every build") {
    for (int mode = 0; mode < 3; ++mode) {
        ShutdownObservation observation;
        gObservation = &observation;
        Tests::NullRenderBackend graphics;
        EngineRuntime::EngineRuntime engine(MakeTestRuntimeConfig(graphics, &CreateObjectOwningGame, 201 + mode));
        if (mode == 1) {
            observation.failNextOpening = true;
            JET_CHECK(!engine.Initialize(Application::ApplicationLaunchDesc{}));
        } else {
            JET_CHECK(engine.Initialize(Application::ApplicationLaunchDesc{}));
            if (mode == 0) {
                World::WorldDesc next;
                next.name = "Replacement";
                JET_CHECK(engine.RequestOpenWorld(next));
                JET_CHECK(engine.Tick(0.01, Application::InputSnapshot{}));
                JET_CHECK(!observation.retainedClose.DestroyImmediate(observation.immediate));
                JET_CHECK(engine.Objects().AliveCount() == 2);
            } else {
                JET_CHECK(engine.BeginShutdown());
            }
        }
        JET_CHECK(observation.closings > 0);
        JET_CHECK(observation.wrongThreadRejected);
        JET_CHECK(observation.creationRejected);
        JET_CHECK(!observation.retainedClose.IsActive());
        JET_CHECK(engine.FinalizeShutdown());
        JET_CHECK(!observation.retainedClose.IsActive());
    }
}

JET_OBJECT_IMPL(TrackedObject, ObjectRuntime::Object)

JET_TEST("A world switch closes the old World inside a safe point and applies both releases") {
    // The baseline the shutdown cases below are measured against: this is the
    // path that already works, and stating it here is what makes the difference
    // a difference rather than an assumption.
    ShutdownObservation observation;
    gObservation = &observation;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engine(MakeTestRuntimeConfig(graphics, &CreateObjectOwningGame, 1));

    JET_CHECK(engine.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(engine.Objects().AliveCount() == 2);

    World::WorldDesc next;
    next.name = "Second";
    JET_CHECK(engine.RequestOpenWorld(next));
    JET_CHECK(engine.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    JET_CHECK(observation.closings == 1);
    JET_CHECK(observation.safePointOpenAtClose);
    JET_CHECK(observation.immediateSucceeded);
    // The second World's own two, and nothing left of the first's: the
    // immediate release happened during WorldTransition and the deferred one
    // during that same frame's DeferredRelease.
    JET_CHECK(engine.Objects().AliveCount() == 2);
    JET_CHECK(engine.Objects().PendingDestroyCount() == 0);

    JET_CHECK(engine.FinalizeShutdown());
    gObservation = nullptr;
}

JET_TEST("Shutdown closes the last World inside a safe point, so DestroyImmediate works there "
         "exactly as it does at a switch") {
    // ADR-0011 documents DestroyImmediate for the world-closing path. A game
    // that uses it there gets a release at a switch and a silent `false` at
    // shutdown unless the session declares the safe point on both paths -- and
    // the objects it meant to release are then still alive when the World it
    // meant to release them ahead of is already gone.
    ShutdownObservation observation;
    gObservation = &observation;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engine(MakeTestRuntimeConfig(graphics, &CreateObjectOwningGame, 1));

    JET_CHECK(engine.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(engine.Objects().AliveCount() == 2);

    JET_CHECK(engine.BeginShutdown());

    JET_CHECK(observation.closings == 1);
    JET_CHECK(observation.safePointOpenAtClose);
    JET_CHECK(observation.immediateSucceeded);

    JET_CHECK(engine.FinalizeShutdown());
    gObservation = nullptr;
}

JET_TEST("Shutdown applies what the game asked for on the way out, so the table's live count "
         "reaches zero while the session can still be asked") {
    // The leak guard is only a guard if a clean run trips it never. No frame
    // follows shutdown, so the request the game records in OnWorldClosing has
    // exactly one moment left in which it can be applied, and that moment is
    // inside BeginShutdown.
    ShutdownObservation observation;
    gObservation = &observation;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engine(MakeTestRuntimeConfig(graphics, &CreateObjectOwningGame, 1));

    JET_CHECK(engine.Initialize(Application::ApplicationLaunchDesc{}));
    for (int frame = 0; frame < 3; ++frame) {
        JET_CHECK(engine.Tick(1.0 / 60.0, Application::InputSnapshot{}));
    }
    JET_CHECK(engine.Objects().AliveCount() == 2);

    JET_CHECK(engine.BeginShutdown());
    JET_CHECK(engine.Objects().AliveCount() == 0);
    JET_CHECK(engine.Objects().PendingDestroyCount() == 0);

    // Idempotent: a second BeginShutdown is a no-op and does not close a World
    // a second time or flush anything that is no longer there.
    JET_CHECK(engine.BeginShutdown());
    JET_CHECK(observation.closings == 1);
    JET_CHECK(engine.Objects().AliveCount() == 0);

    JET_CHECK(engine.FinalizeShutdown());
    JET_CHECK(engine.Objects().AliveCount() == 0);
    gObservation = nullptr;
}

JET_TEST("A startup that fails after the game has created objects releases them in its rollback") {
    // The other teardown path out of the frame loop. The world never installs,
    // so the rollback's world close is a no-op -- but the game was still given
    // OnWorldClosing by the transition that failed, and what it recorded there
    // has the same one moment left to be applied.
    ShutdownObservation observation;
    observation.failNextOpening = true;
    gObservation = &observation;
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engine(MakeTestRuntimeConfig(graphics, &CreateObjectOwningGame, 1));

    JET_CHECK(!engine.Initialize(Application::ApplicationLaunchDesc{}));

    JET_CHECK(observation.closings == 1);
    JET_CHECK(observation.safePointOpenAtClose);
    JET_CHECK(observation.immediateSucceeded);
    JET_CHECK(engine.Objects().AliveCount() == 0);
    JET_CHECK(engine.Objects().PendingDestroyCount() == 0);
    gObservation = nullptr;
}
