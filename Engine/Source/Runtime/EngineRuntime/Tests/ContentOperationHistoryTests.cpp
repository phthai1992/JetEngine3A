#include "LevelTransitionQueue.h"
#include "TestFramework.h"
#include <cstdio>
#include <cstdlib>

using namespace JetEngine;
using namespace JetEngine::EngineRuntime;

JET_TEST("One content history rejects a 65th pending record without evicting or changing intent") {
    LevelTransitionQueue queue;
    InitialLevelSet set;
    set.count = 2;
    queue.Reset(400, 500, set, {});
    LevelRequestReceipt stream, last;
    JET_CHECK(queue.Request(1, LevelTarget::Loaded, stream));
    const auto desired = queue.slots[1].desired;
    for (unsigned i = 0; i < 63; ++i)
        JET_CHECK(queue.WorldRequest(last));
    auto unchanged = last;
    JET_CHECK(queue.WorldRequest(last).Code() == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(last.operation == unchanged.operation);
    JET_CHECK(queue.Request(1, LevelTarget::Unloaded, last).Code() ==
              Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(queue.slots[1].desired == desired && queue.Pending(desired));
    queue.WorldResult(unchanged.operation, ContentOperationState::Failed,
                      Core::RuntimeResultCode::DataInvalid);
    JET_CHECK(queue.WorldRequest(last));
    JET_CHECK(last.operation != unchanged.operation);
    LevelOperationStatus status;
    JET_CHECK(queue.Status(unchanged.operation, status).Code() ==
              Core::RuntimeResultCode::NotFound);
    JET_CHECK(queue.Status(stream.operation, status) &&
              status.state == ContentOperationState::Queued);
}

JET_TEST("Terminal history eviction never owns or releases a retained preparation token") {
    LevelTransitionQueue queue;
    InitialLevelSet set;
    set.count = 2;
    queue.Reset(401, 501, set, {});
    LevelRequestReceipt prepared, next;
    JET_CHECK(queue.Request(1, LevelTarget::Loaded, prepared));
    queue.slots[1].preparation = prepared.operation;
    queue.slots[1].actual = LevelActualState::Loaded;
    queue.Finish(queue.slots[1].desired, ContentOperationState::Succeeded);
    for (unsigned i = 0; i < 70; ++i) {
        JET_CHECK(queue.WorldRequest(next));
        queue.WorldResult(next.operation, ContentOperationState::Succeeded,
                          Core::RuntimeResultCode::Success);
    }
    LevelOperationStatus status;
    JET_CHECK(queue.Status(prepared.operation, status).Code() == Core::RuntimeResultCode::NotFound);
    JET_CHECK(queue.slots[1].preparation == prepared.operation &&
              queue.slots[1].actual == LevelActualState::Loaded);
}

static void VerifyWorldResetHistory() {
    LevelTransitionQueue queue;
    InitialLevelSet set;
    set.count = 2;
    queue.Reset(402, 502, set, {});
    LevelRequestReceipt request;
    JET_CHECK(queue.Request(1, LevelTarget::Active, request));
    queue.slots[1].actual = LevelActualState::Active;
    queue.Finish(queue.slots[1].desired, ContentOperationState::Succeeded);
    const auto old = request.operation;
    queue.Reset(402, 0, {}, {});
    queue.Reset(402, 503, set, {});
    LevelOperationStatus status;
    JET_CHECK(queue.Status(old, status));
    JET_CHECK(status.operation == old && status.state == ContentOperationState::Succeeded);
    JET_CHECK(queue.Request(1, LevelTarget::Active, request));
    JET_CHECK(request.operation != old);
    queue.Reset(403, 504, set, {});
    JET_CHECK(queue.Status(old, status).Code() == Core::RuntimeResultCode::NotFound);
}
JET_TEST(
    "Terminal content history survives World membership reset and expires only with its session or eviction") {
    VerifyWorldResetHistory();
}
// Same explicit probe as the recorded pre-implementation failure, now green.
JET_CHILD_PROBE("content-history-world-reset") {
    try {
        VerifyWorldResetHistory();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "[FAIL] %s\n", e.what());
        std::exit(1);
    }
}

JET_TEST(
    "Shared content records retain operation kind asset and cancellation through reset without rebinding") {
    LevelTransitionQueue queue;
    InitialLevelSet set;
    set.count = 2;
    set.levels[1].asset.bytes[0] = 7;
    queue.Reset(410, 510, set, {});
    LevelRequestReceipt stream, root;
    JET_CHECK(queue.Request(1, LevelTarget::Loaded, stream));
    Asset::AssetId main;
    main.bytes[0] = 8;
    JET_CHECK(queue.WorldRequest(root, ContentOperationKind::OpenLevel, main));
    queue.Reset(410, 0, {}, {});
    queue.Reset(410, 511, set, {});
    LevelOperationStatus status;
    JET_CHECK(queue.Status(stream.operation, status));
    JET_CHECK(status.kind == ContentOperationKind::PreloadStreamLevel &&
              status.asset == set.levels[1].asset &&
              status.state == ContentOperationState::Cancelled);
    auto terminal = status;
    queue.Finish(0, ContentOperationState::Succeeded);
    JET_CHECK(queue.Status(stream.operation, status));
    JET_CHECK(status.state == terminal.state);
    JET_CHECK(queue.Status(root.operation, status));
    JET_CHECK(status.kind == ContentOperationKind::OpenLevel && status.asset == main &&
              status.state == ContentOperationState::Queued);
    queue.WorldResult(root.operation, ContentOperationState::Succeeded,
                      Core::RuntimeResultCode::Success);
    queue.WorldResult(root.operation, ContentOperationState::Running,
                      Core::RuntimeResultCode::Success);
    JET_CHECK(queue.Status(root.operation, status) &&
              status.state == ContentOperationState::Succeeded);
}
