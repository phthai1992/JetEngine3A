#include "LevelTransitionQueue.h"
#include "TestFramework.h"
#include <string>
using namespace JetEngine;
using namespace EngineRuntime;
JET_TEST(
    "Level requests preserve independent slots fresh revisions terminal eviction and round robin") {
    LevelTransitionQueue q;
    InitialLevelSet set;
    set.count = 3;
    q.Reset(1, 2, set, {});
    LevelRequestReceipt a, b, again;
    JET_CHECK(q.Request(1, LevelTarget::Active, a));
    JET_CHECK(q.Request(1, LevelTarget::Active, again));
    JET_CHECK(again.operation == a.operation &&
              again.disposition == LevelRequestDisposition::Coalesced);
    JET_CHECK(q.Request(2, LevelTarget::Active, b));
    JET_CHECK(q.slots[1].desired != q.slots[2].desired);
    int running = q.slots[1].desired;
    q.slots[1].running = running;
    q.operations[running].state = ContentOperationState::Running;
    JET_CHECK(q.Request(1, LevelTarget::Unloaded, again));
    JET_CHECK(q.Pending(running));
    q.Finish(running, ContentOperationState::Cancelled, Core::RuntimeResultCode::Cancelled);
    q.slots[1].running = -1;
    auto cancelled = a.operation;
    q.Finish(q.slots[1].desired, ContentOperationState::Succeeded);
    for (int i = 0; i < 70; ++i) {
        JET_CHECK(q.Request(1, LevelTarget::Active, a));
        q.slots[1].actual = LevelActualState::Failed;
        q.Finish(q.slots[1].desired, ContentOperationState::Failed,
                 Core::RuntimeResultCode::GameFailure);
        JET_CHECK(a.operation != cancelled);
    }
    LevelOperationStatus status;
    JET_CHECK(q.Status(cancelled, status).Code() == Core::RuntimeResultCode::NotFound);
    JET_CHECK(q.Pending(q.slots[2].desired));
    for (unsigned i = 0; i < 12; ++i)
        JET_CHECK(q.Next() == i % 3);
    auto previous = q.slots[1].desired;
    q.slots[1].generation = UINT32_MAX;
    auto untouched = b;
    JET_CHECK(q.Request(1, LevelTarget::Active, b).Code() ==
              Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(q.slots[1].desired == previous && b.operation == untouched.operation);
}
JET_TEST(
    "World and Level operations share the same 64 record reservation and reject without changing intent") {
    LevelTransitionQueue q;
    InitialLevelSet set;
    set.count = 2;
    q.Reset(4, 5, set, {});
    LevelRequestReceipt first, receipt;
    JET_CHECK(q.Request(1, LevelTarget::Active, first));
    auto desired = q.slots[1].desired;
    for (int i = 0; i < 63; ++i)
        JET_CHECK(q.WorldRequest(receipt));
    auto previous = receipt;
    JET_CHECK(q.WorldRequest(receipt).Code() == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(receipt.operation == previous.operation);
    JET_CHECK(q.Request(1, LevelTarget::Unloaded, receipt).Code() ==
              Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(q.slots[1].desired == desired && q.Pending(desired));
    q.WorldResult(previous.operation, ContentOperationState::Failed,
                  Core::RuntimeResultCode::DataInvalid);
    JET_CHECK(q.Request(1, LevelTarget::Unloaded, receipt));
    JET_CHECK(receipt.operation != previous.operation);
}
JET_TEST(
    "Prepared timing checkpoints are generation qualified observations and never mutate intent") {
    struct Sink final : IGameDiagnosticSink {
        std::string last;
        unsigned count = 0;
        void Record(const char*, const char* text) noexcept override {
            last = text;
            ++count;
        }
    } sink;
    LevelTransitionQueue q;
    q.SetDiagnostics(&sink);
    InitialLevelSet set;
    set.count = 2;
    q.Reset(7, 8, set, {});
    LevelRequestReceipt receipt;
    JET_CHECK(q.Request(1, LevelTarget::Active, receipt));
    auto before = q.operations[q.slots[1].desired];
    q.Checkpoint(receipt.operation, "Level.Prepared");
    JET_CHECK(sink.last.find("event=Level.Prepared;") != std::string::npos);
    JET_CHECK(sink.last.find("elapsedUs=") != std::string::npos);
    auto count = sink.count;
    auto stale = receipt.operation;
    ++stale.generation;
    q.Checkpoint(stale, "Level.Prepared");
    JET_CHECK(sink.count == count);
    LevelOperationStatus after;
    JET_CHECK(q.Status(receipt.operation, after));
    JET_CHECK(after.state == before.state && after.operation == before.operation &&
              after.target == before.target);
}
