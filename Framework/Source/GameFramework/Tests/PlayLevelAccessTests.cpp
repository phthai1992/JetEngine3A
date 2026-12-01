#include "../Private/PlayApplication.h"
#include "TestFramework.h"
#include <thread>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Detail;
JET_TEST(
    "Level arena validates parent thread phase cleanup epoch and generation before provider use") {
    PlayLimits limits;
    limits.maxObjects = 2;
    limits.maxComponents = 0;
    limits.maxLevels = 2;
    limits.maxScopeGeneration = 2;
    limits.maxInvocationEpoch = 80;
    PlayAccessArena arena(limits);
    AccessKey world, a, b;
    JET_CHECK(arena.Acquire(ScopeKind::World, 10, 20, 1, world));
    JET_CHECK(arena.AcquireLevel(world, 0, 1, a));
    JET_CHECK(arena.AcquireLevel(world, 1, 1, b));
    using C = Core::RuntimeResultCode;
    JET_CHECK(arena.CheckCode({}, Operation::Inspect) == C::InvalidArgument);
    C thread = C::Success;
    std::thread worker([&] { thread = arena.CheckCode(a, Operation::Inspect); });
    worker.join();
    JET_CHECK(thread == C::ThreadViolation);
    JET_CHECK(arena.CheckCode(a, Operation::Inspect) == C::InvalidTransition);
    {
        Invocation call(arena, world, Stage::Start);
        LevelCeiling ceiling(arena, world, a, true);
        JET_CHECK(call.Result());
        JET_CHECK(arena.CheckCode(a, Operation::Inspect) == C::Success);
        JET_CHECK(arena.CheckCode(b, Operation::Mutate) == C::InvalidTransition);
        AccessKey borrow = a;
        borrow.epoch = arena.CurrentEpoch(a);
        JET_CHECK(arena.CheckCode(borrow, Operation::Borrow) == C::Success);
        {
            StageOverride outer(arena, world, Stage::Visitor);
            StageOverride inner(arena, world, Stage::Visitor);
            JET_CHECK(arena.CurrentEpoch(a) == borrow.epoch);
            JET_CHECK(arena.OwnedSlot(world)->visitorDepth == 2);
        }
        JET_CHECK(arena.OwnedSlot(world)->visitorDepth == 0);
        {
            StageOverride construct(arena, world, Stage::NativeConstruction);
            JET_CHECK(arena.CheckCode(a, Operation::Create) == C::InvalidTransition);
        }
    }
    auto stale = a;
    arena.OwnedSlot(a)->state = ScopeState::Closing;
    {
        Invocation close(arena, world, Stage::Stop, nullptr, true);
        JET_CHECK(close.Result());
        JET_CHECK(arena.CheckCode(stale, Operation::Inspect) == C::Cancelled);
        AccessKey cleanup = a;
        cleanup.cleanup = true;
        cleanup.epoch = arena.CurrentEpoch(a);
        JET_CHECK(arena.CheckCode(cleanup, Operation::Inspect) == C::Success);
        JET_CHECK(arena.CheckCode(cleanup, Operation::Create) == C::InvalidTransition);
    }
    arena.Release(a);
    JET_CHECK(arena.AcquireLevel(world, 0, 2, a));
    JET_CHECK(arena.CheckCode(stale, Operation::Inspect) == C::Cancelled);
    arena.Release(world);
    JET_CHECK(!arena.OwnedSlot(a) && !arena.OwnedSlot(b));
}
JET_TEST(
    "Level terminal reserve admits finite cleanup after normal invocation saturation and retires slots") {
    PlayLimits limits;
    limits.maxObjects = 1;
    limits.maxComponents = 0;
    limits.maxLevels = 1;
    limits.maxScopeSlots = 2;
    limits.maxScopeGeneration = 1;
    limits.maxInvocationEpoch = 24;
    PlayAccessArena arena(limits);
    AccessKey w, l;
    JET_CHECK(arena.Acquire(ScopeKind::World, 1, 1, 1, w));
    JET_CHECK(arena.AcquireLevel(w, 0, 1, l));
    for (int i = 0; i < 11; ++i) {
        Invocation call(arena, w, Stage::GameFrame);
        JET_CHECK(call.Result());
    }
    {
        Invocation rejected(arena, w, Stage::GameFrame);
        JET_CHECK(!rejected.Result());
    }
    for (int i = 0; i < 13; ++i) {
        Invocation cleanup(arena, w, Stage::Stop, nullptr, true);
        JET_CHECK(cleanup.Result());
    }
    {
        Invocation rejected(arena, w, Stage::Stop, nullptr, true);
        JET_CHECK(!rejected.Result());
    }
    arena.Release(w);
    JET_CHECK(!arena.OwnedSlot(l));
    JET_CHECK(!arena.Acquire(ScopeKind::World, 2, 2, 1, w));
}
