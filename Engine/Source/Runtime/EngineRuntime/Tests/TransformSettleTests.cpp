#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "EntityTransform.h"
#include "InputSnapshot.h"

#include <cmath>
#include <memory>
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

// US2: a placement changed during a gameplay update is what the world reports
// after that same frame. Everything here reads through World::GetWorldMatrix
// and no snapshot at all -- the settle step must hold even with no render path
// present.

namespace {

using namespace JetEngine;

constexpr float kEpsilon = 1e-5f;

void CheckScalar(float actual, float expected) {
    JET_CHECK(std::fabs(actual - expected) <= kEpsilon);
}

void CheckWorldTranslation(const Math::Mat4& world, float x, float y, float z) {
    CheckScalar(world.Elem(3, 0), x);
    CheckScalar(world.Elem(3, 1), y);
    CheckScalar(world.Elem(3, 2), z);
}

// Every math value is built explicitly from identity: the SIMD-aligned types
// default-construct to garbage on purpose.
Math::Transform MakeTranslation(float x, float y, float z) {
    Math::Transform value = Math::Transform::Identity();
    value.translation = Math::Vec3(x, y, z);
    return value;
}

// Actions the game performs from inside OnTick -- the only vantage point that
// exercises the mid-frame write path the settle step exists for. Each flag is
// consumed by the next OnTick.
struct SettleScript final {
    World::EntityId parent{};
    World::EntityId childA{};
    World::EntityId childB{};
    bool moveChildA = false;
    bool moveParent = false;
    bool destroyParent = false;
    bool reparent = false;
};

SettleScript& Script() {
    static SettleScript script;
    return script;
}

// Opens a world holding a parent with two children: parent at (10, 0, 0),
// childA local (1, 2, 3), childB local (-2, 0, 5).
class SettleGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext&) override {
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "TransformSettle";
        return desc;
    }
    Core::RuntimeResult OnWorldOpening(World::World& world, const World::WorldDesc&,
                                       Asset::AssetAccess) override {
        Script().parent = world.CreateEntity();
        Script().childA = world.CreateEntity();
        Script().childB = world.CreateEntity();
        JET_CHECK(world.SetLocalTransform(Script().parent, MakeTranslation(10.0f, 0.0f, 0.0f)));
        JET_CHECK(world.SetLocalTransform(Script().childA, MakeTranslation(1.0f, 2.0f, 3.0f)));
        JET_CHECK(world.SetLocalTransform(Script().childB, MakeTranslation(-2.0f, 0.0f, 5.0f)));
        JET_CHECK(world.SetParent(Script().childA, Script().parent));
        JET_CHECK(world.SetParent(Script().childB, Script().parent));
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&,
                                                    ObjectRuntime::ObjectCloseAccess,
                                                    EngineRuntime::WorldCloseReason) override {
        return {};
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override {
        World::World* world = context.world;
        JET_CHECK(world != nullptr);
        if (Script().moveChildA) {
            Script().moveChildA = false;
            JET_CHECK(world->SetLocalTransform(Script().childA, MakeTranslation(4.0f, 5.0f, 6.0f)));
        }
        if (Script().moveParent) {
            Script().moveParent = false;
            JET_CHECK(
                world->SetLocalTransform(Script().parent, MakeTranslation(20.0f, -1.0f, 2.0f)));
        }
        if (Script().destroyParent) {
            Script().destroyParent = false;
            JET_CHECK(world->DestroyEntity(Script().parent));
        }
        if (Script().reparent) {
            Script().reparent = false;
            // PrepareWorld's previous frame capture must have been fenced and
            // applied before reentering gameplay. Read the just-written poses.
            JET_CHECK(world->TryReparent(Script().childB, Script().childA,
                                         World::ReparentRule::KeepWorld));
            JET_CHECK(world->SetLocalTransform(Script().childA, MakeTranslation(7, 0, 0)));
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnShutdown() override {
        return {};
    }
};

EngineRuntime::GameInstancePtr CreateSettleGameInstance() {
    return std::make_unique<SettleGameInstance>();
}

// The settle step needs no GPU: this device only has to initialize.
using HeadlessGraphics = Tests::NullRenderBackend;

Math::Mat4 WorldMatrixOf(EngineRuntime::EngineRuntime& runtime, World::EntityId entity) {
    Math::Mat4 world = Math::Mat4::Identity();
    JET_CHECK(runtime.CurrentWorld() != nullptr);
    JET_CHECK(runtime.CurrentWorld()->GetWorldMatrix(entity, world));
    return world;
}

} // namespace

JET_TEST("A world opens with its placements already settled") {
    Script() = SettleScript{};
    HeadlessGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateSettleGameInstance, 1));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    // Before any Tick: the placements populated at world-open are current.
    // The one-shot settle games used to make is the engine's job now.
    CheckWorldTranslation(WorldMatrixOf(runtime, Script().parent), 10.0f, 0.0f, 0.0f);
    CheckWorldTranslation(WorldMatrixOf(runtime, Script().childA), 11.0f, 2.0f, 3.0f);
    CheckWorldTranslation(WorldMatrixOf(runtime, Script().childB), 8.0f, 0.0f, 5.0f);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("An entity moved during OnTick carries its new placement after that same frame") {
    Script() = SettleScript{};
    HeadlessGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateSettleGameInstance, 2));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    Script().moveChildA = true;
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    // The move was made mid-Tick; the settle at the end of this frame's
    // DeferredRelease phase is what makes it observable here.
    CheckWorldTranslation(WorldMatrixOf(runtime, Script().childA), 14.0f, 5.0f, 6.0f);
    // Untouched entities keep their placements.
    CheckWorldTranslation(WorldMatrixOf(runtime, Script().childB), 8.0f, 0.0f, 5.0f);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A parent moved during OnTick updates every descendant that same frame") {
    Script() = SettleScript{};
    HeadlessGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateSettleGameInstance, 3));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    Script().moveParent = true;
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    CheckWorldTranslation(WorldMatrixOf(runtime, Script().parent), 20.0f, -1.0f, 2.0f);
    CheckWorldTranslation(WorldMatrixOf(runtime, Script().childA), 21.0f, 1.0f, 5.0f);
    CheckWorldTranslation(WorldMatrixOf(runtime, Script().childB), 18.0f, -1.0f, 7.0f);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("A parent destroyed during OnTick leaves surviving children as settled roots") {
    Script() = SettleScript{};
    HeadlessGraphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateSettleGameInstance, 4));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    Script().destroyParent = true;
    JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));

    // The release applied in this frame's DeferredRelease phase, then the
    // settle ran after the flush -- so the detached children already carry
    // their root placements: local alone.
    JET_CHECK(!runtime.CurrentWorld()->IsAlive(Script().parent));
    CheckWorldTranslation(WorldMatrixOf(runtime, Script().childA), 1.0f, 2.0f, 3.0f);
    CheckWorldTranslation(WorldMatrixOf(runtime, Script().childB), -2.0f, 0.0f, 5.0f);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Checked KeepWorld inside OnTick uses current poses with fenced preparation workers") {
    for (std::uint32_t workers : {0u, 1u, 2u}) {
        Script() = SettleScript{};
        HeadlessGraphics graphics;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, &CreateSettleGameInstance, 10 + workers,
                                             EngineRuntime::RuntimeFailureInjection{}, nullptr,
                                             nullptr, Asset::ProjectContentLimits{}, nullptr,
                                             workers));
        JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
        JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
        Script().moveParent = Script().moveChildA = Script().reparent = true;
        JET_CHECK(runtime.Tick(1.0 / 60.0, Application::InputSnapshot{}));
        // At apply: A world=(24,4,8), B=(18,-1,7), so B local=(-6,-5,-1).
        // Moving A local to (7,0,0) then places B at (21,-6,1).
        CheckWorldTranslation(WorldMatrixOf(runtime, Script().childB), 21, -6, 1);
        JET_CHECK(runtime.Tick(0, Application::InputSnapshot{}));
        CheckWorldTranslation(WorldMatrixOf(runtime, Script().childB), 21, -6, 1);
        JET_CHECK(runtime.FinalizeShutdown());
    }
}
