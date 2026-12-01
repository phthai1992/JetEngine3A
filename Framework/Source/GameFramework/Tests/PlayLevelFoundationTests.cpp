#include "../Private/PlayApplication.h"
#include "Host/PlayApplication.h"
#include "PlayObject.h"
#include "HeadlessHost.h"
#include "TestFramework.h"
using namespace JetEngine;
namespace {
struct Stats {
    unsigned created = 0, destroyed = 0, closed = 0;
    bool fail = false, null = false, throwing = false, hold = false;
};
struct Provider final : GameFramework::IPlayLevelContentSession {
    Stats& s;
    explicit Provider(Stats& stats) : s(stats) {
        ++s.created;
    }
    ~Provider() {
        ++s.destroyed;
    }
    EngineRuntime::GameCleanupResult CloseChecked() override {
        ++s.closed;
        return {Core::RuntimeResult::Success(), !s.hold};
    }
};
struct Factory final : GameFramework::IPlayLevelContentFactory {
    Stats& s;
    explicit Factory(Stats& stats) : s(stats) {
    }
    Core::RuntimeResult
    CreateSession(GameFramework::PlayPlanStorage pool,
                  Core::Owned<GameFramework::IPlayLevelContentSession>& out) override {
        if (pool.size != 4 * 1024 * 1024 || !pool.data)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Fixture",
                                                "Missing charged pool.");
        if (s.null)
            return Core::RuntimeResult::Success();
        out = std::make_unique<Provider>(s);
        if (s.throwing)
            throw 1;
        return s.fail ? Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                     "Fixture", "Provisional failure.")
                      : Core::RuntimeResult::Success();
    }
};
struct EmptyGame final : GameFramework::PlayGame {};
Core::Owned<GameFramework::PlayGame> Game() {
    return std::make_unique<EmptyGame>();
}
class RootActor final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(RootActor, GameFramework::PlayObject)
};
JET_OBJECT_IMPL(RootActor, GameFramework::PlayObject)
class LevelGame final : public GameFramework::PlayGame {
    Core::RuntimeResult OnConfigure(GameFramework::PlayTypeRegistry& types) override {
        return types.Register<RootActor>();
    }
    Core::RuntimeResult OnLevelSetup(GameFramework::PlayWorld world) override {
        auto level = world.PersistentLevel();
        if (!level.Reference().IsValid() || level.Reference().index != 0)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Fixture",
                                                "Missing root Level.");
        auto made = level.Create<RootActor>({});
        object = made.object;
        return made.result;
    }
    Core::RuntimeResult OnFrame(float) override {
        auto level = GetWorld().PersistentLevel();
        auto found = level.Find<RootActor>(object);
        if (!found)
            return found.result;
        if (found.borrow)
            return found.borrow.Use([](RootActor& actor) {
                return actor.GetLevel().Reference().IsValid()
                           ? Core::RuntimeResult::Success()
                           : Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                          "Fixture", "Missing member Level.");
            });
        return Core::RuntimeResult::Success();
    }
    GameFramework::PlayObjectRef object{};
};
Core::Owned<GameFramework::PlayGame> RootGame() {
    return std::make_unique<LevelGame>();
}
}
JET_TEST("Content providers are fresh uniquely owned and failed provisional outputs unwind") {
    Stats stats;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    EngineRuntime::SourceBootOptions boot;
    boot.world.bytes[0] = 1;
    JET_CHECK(GameFramework::CreatePlayApplication(&Game, {}, std::make_unique<Factory>(stats),
                                                   boot, source));
    JET_CHECK(source->ResourceRequirements().planBytes == 4 * 1024 * 1024);
    EngineRuntime::GameInstancePtr a, b;
    JET_CHECK(source->Create(a));
    JET_CHECK(!source->Create(b));
    JET_CHECK(stats.created == 1 && !b);
    stats.hold = true;
    JET_CHECK(!a->OnShutdownChecked().releaseReady);
    JET_CHECK(!source->Create(b) && stats.created == 1);
    stats.hold = false;
    JET_CHECK(a->OnShutdownChecked().releaseReady);
    a.reset();
    JET_CHECK(source->Create(b));
    JET_CHECK(stats.created == 2 && stats.destroyed == 1);
    JET_CHECK(b->OnShutdownChecked().releaseReady);
    b.reset();
    JET_CHECK(stats.closed == 3 && stats.destroyed == 2);
    stats.fail = true;
    JET_CHECK(!source->Create(a));
    JET_CHECK(!a && stats.created == 3 && stats.destroyed == 3);
    stats.fail = false;
    stats.throwing = true;
    JET_CHECK(!source->Create(a));
    JET_CHECK(!a && stats.destroyed == 4);
    stats.throwing = false;
    stats.null = true;
    JET_CHECK(!source->Create(a));
    JET_CHECK(!a);
}
JET_TEST(
    "Parent Level scopes expire independently and candidate cleanup cannot widen World access") {
    using namespace GameFramework::Detail;
    GameFramework::PlayLimits limits;
    PlayAccessArena arena(limits);
    AccessKey world, a, b;
    JET_CHECK(arena.Acquire(ScopeKind::World, 10, 20, 1, world));
    JET_CHECK(arena.AcquireLevel(world, 1, 1, a));
    JET_CHECK(arena.AcquireLevel(world, 2, 1, b));
    JET_CHECK(arena.Enter(a, Stage::Prepare, nullptr));
    JET_CHECK(arena.CheckCode(world, Operation::Create) ==
              Core::RuntimeResultCode::InvalidTransition);
    JET_CHECK(arena.CheckCode(a, Operation::Create) == Core::RuntimeResultCode::Success);
    arena.Leave(a);
    arena.Release(a);
    JET_CHECK(arena.CheckCode(a, Operation::Inspect) == Core::RuntimeResultCode::Cancelled);
    JET_CHECK(arena.IsOpen(b));
    arena.Release(world);
    JET_CHECK(!arena.IsOpen(b));
}
JET_TEST("Root PlayLevel creation and GetLevel use the existing managed World") {
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(GameFramework::CreatePlayApplication(&RootGame, {}, source));
    JET_CHECK(source->ResourceRequirements().planBytes == 0);
    Tests::HeadlessHost host(*source, 14001);
    JET_CHECK(host.Initialize({}));
    JET_CHECK(host.Tick(0.01));
    JET_CHECK(host.Shutdown());
}
