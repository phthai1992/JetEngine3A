#include "TestFramework.h"

#include "PlatformPackagedBytes.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace {

using namespace JetEngine;
using Platform::IsPortablePackagedPath;
using Platform::PlatformByteReadCompletion;
using Platform::PlatformByteReadState;
using Platform::PlatformByteReadTicket;
using Platform::PlatformByteReadWorker;

struct MockReader final {
    std::mutex mutex;
    std::condition_variable changed;
    bool hold = false;
    bool entered = false;
    bool unblock = false;
    int calls = 0;
    std::thread::id readerThread;
};

struct UnblockOnExit final {
    MockReader& reader;
    ~UnblockOnExit() {
        std::lock_guard<std::mutex> lock(reader.mutex);
        reader.unblock = true;
        reader.changed.notify_all();
    }
};

Core::RuntimeResult ReadMock(void* context,
                             const char*,
                             std::uint64_t offset,
                             std::uint8_t* bytes,
                             std::size_t count,
                             const std::atomic_bool&) {
    auto& reader = *static_cast<MockReader*>(context);
    {
        std::unique_lock<std::mutex> lock(reader.mutex);
        reader.entered = true;
        reader.readerThread = std::this_thread::get_id();
        ++reader.calls;
        reader.changed.notify_all();
        reader.changed.wait(lock, [&] { return !reader.hold || reader.unblock; });
    }
    for (std::size_t index = 0; index < count; ++index) {
        bytes[index] = static_cast<std::uint8_t>(offset + index);
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ReadMockFailure(void*,
                                    const char*,
                                    std::uint64_t,
                                    std::uint8_t*,
                                    std::size_t,
                                    const std::atomic_bool&) {
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::IoFailure,
                                        "Fault",
                                        "Short read.",
                                        Core::RuntimeResultSeverity::Recoverable);
}

PlatformByteReadCompletion AwaitCompletion(PlatformByteReadWorker& source,
                                           PlatformByteReadTicket ticket) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    PlatformByteReadCompletion result{};
    do {
        JET_CHECK(source.Poll(ticket, result));
        if (result.state != PlatformByteReadState::Pending) {
            return result;
        }
        std::this_thread::yield();
    } while (std::chrono::steady_clock::now() < deadline);
    JET_CHECK(false);
    return result;
}

JET_TEST("PlatformByteReadWorker validates portable packaged paths strictly") {
    JET_CHECK(IsPortablePackagedPath("Cooked/manifest.json"));
    JET_CHECK(IsPortablePackagedPath("Cooked/Meshes/cube_01-a.jec"));
    JET_CHECK(!IsPortablePackagedPath(nullptr));
    JET_CHECK(!IsPortablePackagedPath(""));
    JET_CHECK(!IsPortablePackagedPath("/Cooked/a.jec"));
    JET_CHECK(!IsPortablePackagedPath("Cooked/"));
    JET_CHECK(!IsPortablePackagedPath("Cooked//a.jec"));
    JET_CHECK(!IsPortablePackagedPath("../secret.txt"));
    JET_CHECK(!IsPortablePackagedPath("Cooked/../secret.txt"));
    JET_CHECK(!IsPortablePackagedPath("Cooked/./a.jec"));
    JET_CHECK(!IsPortablePackagedPath("C:/Cooked/a.jec"));
    JET_CHECK(!IsPortablePackagedPath("\\\\server\\share\\a.jec"));
    JET_CHECK(!IsPortablePackagedPath("Cooked\\a.jec"));
}

JET_TEST("PlatformByteReadWorker delivers aligned ranges from worker and releases reservations") {
    MockReader reader;
    PlatformByteReadWorker source({2, 64, 128, 4096}, &ReadMock, &reader);
    PlatformByteReadTicket ticket{};
    JET_CHECK(source.BeginRead({"Cooked/a.jec", 4, 16, 1}, ticket));
    const auto result = AwaitCompletion(source, ticket);
    JET_CHECK(result.state == PlatformByteReadState::Ready);
    JET_CHECK(result.bytes.size == 16);
    JET_CHECK((reinterpret_cast<std::uintptr_t>(result.bytes.data) % 64) == 0);
    JET_CHECK(result.bytes.data[0] == 4 && result.bytes.data[15] == 19);
    JET_CHECK(reader.readerThread != std::this_thread::get_id());
    JET_CHECK(source.Stats().reservedBytes == 64);
    JET_CHECK(source.Release(ticket));
    JET_CHECK(source.Stats().reservedBytes == 0);
    JET_CHECK(source.Stats().outstanding == 0);
    PlatformByteReadCompletion after{};
    JET_CHECK(!source.Poll(ticket, after));
}

JET_TEST("PlatformByteReadWorker enforces request, chunk, and byte caps without partial admission") {
    MockReader reader;
    PlatformByteReadWorker source({1, 64, 64, 4096}, &ReadMock, &reader);
    PlatformByteReadTicket first{};
    PlatformByteReadTicket extra{};
    JET_CHECK(source.BeginRead({"Cooked/a.jec", 0, 1, 1}, first));
    JET_CHECK(source.BeginRead({"Cooked/b.jec", 0, 1, 1}, extra).Code() ==
              Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(!extra.IsValid());
    JET_CHECK(source.Stats().outstanding == 1);
    JET_CHECK(source.Stats().reservedBytes == 64);
    JET_CHECK(AwaitCompletion(source, first).state == PlatformByteReadState::Ready);
    JET_CHECK(source.Release(first));

    JET_CHECK(source.BeginRead({"Cooked/a.jec", 0, 65, 1}, extra).Code() ==
              Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(source.Stats().reservedBytes == 0);

    JET_CHECK(source.BeginRead({"Cooked/a.jec", 0, 1, 2}, extra));
    JET_CHECK(source.Cancel(extra));
    JET_CHECK(AwaitCompletion(source, extra).state == PlatformByteReadState::Cancelled);
    JET_CHECK(source.Release(extra));
}

JET_TEST("PlatformByteReadWorker retains in-flight storage on cancel until worker finishes") {
    MockReader reader;
    reader.hold = true;
    PlatformByteReadWorker source({2, 64, 64, 4096}, &ReadMock, &reader);
    UnblockOnExit cleanup{reader};

    PlatformByteReadTicket ticket{};
    JET_CHECK(source.BeginRead({"Cooked/a.jec", 0, 16, 1}, ticket));
    {
        std::unique_lock<std::mutex> lock(reader.mutex);
        JET_CHECK(reader.changed.wait_for(lock, std::chrono::seconds(5), [&] {
            return reader.entered;
        }));
    }
    JET_CHECK(source.Cancel(ticket));
    PlatformByteReadCompletion pending{};
    JET_CHECK(source.Poll(ticket, pending));
    const bool retained =
        pending.state == PlatformByteReadState::Pending && source.Stats().reservedBytes == 64;
    const bool rejected = !source.Release(ticket);
    {
        std::lock_guard<std::mutex> lock(reader.mutex);
        reader.unblock = true;
        reader.changed.notify_all();
    }
    const auto result = AwaitCompletion(source, ticket);
    JET_CHECK(retained);
    JET_CHECK(rejected);
    JET_CHECK(result.state == PlatformByteReadState::Cancelled);
    JET_CHECK(result.result.Code() == Core::RuntimeResultCode::Cancelled);
    JET_CHECK(source.Release(ticket));
    JET_CHECK(source.Stats().reservedBytes == 0);
}

JET_TEST("PlatformByteReadWorker reports terminal failure and rejects bad paths/overflow/foreign tickets") {
    PlatformByteReadWorker failing({2, 64, 128, 4096}, &ReadMockFailure);
    PlatformByteReadTicket ticket{};
    JET_CHECK(failing.BeginRead({"Cooked/a.jec", 0, 16, 1}, ticket));
    const auto failed = AwaitCompletion(failing, ticket);
    JET_CHECK(failed.state == PlatformByteReadState::Failed);
    JET_CHECK(failed.result.Code() == Core::RuntimeResultCode::IoFailure);
    JET_CHECK(failed.bytes.data == nullptr && failed.bytes.size == 0);
    JET_CHECK(failing.Release(ticket));

    MockReader reader;
    PlatformByteReadWorker source({2, 64, 128, 4096}, &ReadMock, &reader);
    PlatformByteReadWorker other({2, 64, 128, 4096}, &ReadMock, &reader);
    PlatformByteReadTicket bad{};
    JET_CHECK(!source.BeginRead({"../bad", 0, 16, 1}, bad));
    JET_CHECK(!source.BeginRead({"Cooked/a.jec", UINT64_MAX - 8, 16, 1}, bad));
    JET_CHECK(!bad.IsValid());

    JET_CHECK(source.BeginRead({"Cooked/a.jec", 0, 16, 1}, ticket));
    PlatformByteReadCompletion ignored{};
    JET_CHECK(!other.Poll(ticket, ignored));
    JET_CHECK(!other.Cancel(ticket));
    JET_CHECK(!other.Release(ticket));

    // Wrong-thread check.
    Core::RuntimeResult threadResult = Core::RuntimeResult::Success();
    std::thread foreign([&] {
        PlatformByteReadCompletion comp{};
        threadResult = source.Poll(ticket, comp);
    });
    foreign.join();
    JET_CHECK(threadResult.Code() == Core::RuntimeResultCode::ThreadViolation);

    JET_CHECK(AwaitCompletion(source, ticket).state == PlatformByteReadState::Ready);
    JET_CHECK(source.Release(ticket));

    source.StopAndJoin();
    source.StopAndJoin(); // Idempotent double stop must be safe.
    JET_CHECK(!source.BeginRead({"Cooked/a.jec", 0, 16, 1}, bad));
    JET_CHECK(source.Restart());
    JET_CHECK(source.BeginRead({"Cooked/a.jec", 0, 16, 1}, ticket));
    JET_CHECK(AwaitCompletion(source, ticket).state == PlatformByteReadState::Ready);
    JET_CHECK(source.Release(ticket));
    source.StopAndJoin();
    source.StopAndJoin();
}

} // namespace
