#include "TestFramework.h"

#include "PlatformPackagedBytes.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace JetEngine;
using Platform::CreatePlatformPackagedByteSource;
using Platform::PlatformByteReadCompletion;
using Platform::PlatformByteReadState;
using Platform::PlatformByteReadTicket;
using Platform::PlatformByteReadWorker;

PlatformByteReadCompletion AwaitWin32Completion(PlatformByteReadWorker& source,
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

struct TempCookedFixture final {
    std::filesystem::path root;
    std::filesystem::path cooked;

    TempCookedFixture() {
        const auto unique =
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        root = std::filesystem::temp_directory_path() / ("JetEngine_Win32PackagedTest_" + unique);
        cooked = root / "Cooked";
        std::filesystem::create_directories(cooked / "Sub");

        // Write a 160 KiB file (> 64 KiB chunk size) to test multi-chunk reads and ranges.
        std::vector<std::uint8_t> payload(160 * 1024);
        for (std::size_t i = 0; i < payload.size(); ++i) {
            payload[i] = static_cast<std::uint8_t>((i * 31 + 7) & 0xFF);
        }
        {
            std::ofstream out(cooked / "Sub" / "blob.bin", std::ios::binary);
            out.write(reinterpret_cast<const char*>(payload.data()),
                      static_cast<std::streamsize>(payload.size()));
        }
        // Write a file outside Cooked/ to prove traversal cannot read it.
        {
            std::ofstream out(root / "outside.txt", std::ios::binary);
            const char secret[] = "outside-cooked";
            out.write(secret, sizeof(secret) - 1);
        }
    }

    ~TempCookedFixture() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
};

JET_TEST("Win32PackagedByteSource reads exact byte ranges including multi-chunk transfers") {
    TempCookedFixture fixture;
    const std::string rootUtf8 = fixture.root.u8string();
    auto source = CreatePlatformPackagedByteSource({8, 256 * 1024, 1024 * 1024, 16 * 1024 * 1024},
                                                   rootUtf8.c_str());
    JET_CHECK(source != nullptr);

    // Sub-range near the middle crossing a 64 KiB boundary.
    constexpr std::uint64_t kOffset = 1000;
    constexpr std::uint32_t kCount = 140 * 1024;
    PlatformByteReadTicket ticket{};
    JET_CHECK(source->BeginRead({"Cooked/Sub/blob.bin", kOffset, kCount, 1}, ticket));
    const auto completion = AwaitWin32Completion(*source, ticket);
    JET_CHECK(completion.state == PlatformByteReadState::Ready);
    JET_CHECK(completion.bytes.size == kCount);
    bool contentMatches = true;
    for (std::size_t i = 0; i < kCount; ++i) {
        const auto expected = static_cast<std::uint8_t>(((kOffset + i) * 31 + 7) & 0xFF);
        if (completion.bytes.data[i] != expected) {
            contentMatches = false;
            break;
        }
    }
    JET_CHECK(contentMatches);
    JET_CHECK(source->Release(ticket));
}

JET_TEST(
    "Win32PackagedByteSource rejects traversal, missing files, out-of-range offsets, and handles cancel") {
    TempCookedFixture fixture;
    const std::string rootUtf8 = fixture.root.u8string();
    auto source = CreatePlatformPackagedByteSource({8, 256 * 1024, 1024 * 1024, 16 * 1024 * 1024},
                                                   rootUtf8.c_str());
    JET_CHECK(source != nullptr);

    // 1. Path traversal / drive / UNC prefixes rejected immediately at BeginRead.
    PlatformByteReadTicket badTicket{};
    JET_CHECK(source->BeginRead({"../outside.txt", 0, 8, 1}, badTicket).Code() ==
              Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(source->BeginRead({"Cooked/../outside.txt", 0, 8, 1}, badTicket).Code() ==
              Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(source->BeginRead({"C:/Windows/win.ini", 0, 8, 1}, badTicket).Code() ==
              Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(!badTicket.IsValid());

    // 2. Missing file returns NotFound.
    PlatformByteReadTicket missingTicket{};
    JET_CHECK(source->BeginRead({"Cooked/does-not-exist.bin", 0, 16, 1}, missingTicket));
    const auto missing = AwaitWin32Completion(*source, missingTicket);
    JET_CHECK(missing.state == PlatformByteReadState::Failed);
    JET_CHECK(missing.result.Code() == Core::RuntimeResultCode::NotFound);
    JET_CHECK(source->Release(missingTicket));

    // 3. Offset/count exceeding file size returns IoFailure.
    PlatformByteReadTicket overflowTicket{};
    JET_CHECK(source->BeginRead({"Cooked/Sub/blob.bin", 160 * 1024 - 8, 16, 1}, overflowTicket));
    const auto overflow = AwaitWin32Completion(*source, overflowTicket);
    JET_CHECK(overflow.state == PlatformByteReadState::Failed);
    JET_CHECK(overflow.result.Code() == Core::RuntimeResultCode::IoFailure);
    JET_CHECK(source->Release(overflowTicket));

    // 4. Cancel transitions cleanly and releases reservation.
    PlatformByteReadTicket cancelTicket{};
    JET_CHECK(source->BeginRead({"Cooked/Sub/blob.bin", 0, 160 * 1024, 1}, cancelTicket));
    JET_CHECK(source->Cancel(cancelTicket));
    const auto cancelled = AwaitWin32Completion(*source, cancelTicket);
    JET_CHECK(cancelled.state == PlatformByteReadState::Cancelled ||
              cancelled.state == PlatformByteReadState::Ready);
    JET_CHECK(source->Release(cancelTicket));
    JET_CHECK(source->Stats().outstanding == 0);
    JET_CHECK(source->Stats().reservedBytes == 0);
}

} // namespace
