#include "RuntimeDiagnostic.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#if defined(_WIN32)
#define NOMINMAX
#include <Windows.h>
#include <Psapi.h>
#pragma comment(lib, "Psapi.lib")
#else
#include <sys/resource.h>
#endif
static std::size_t PeakRss() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters{};
    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))
               ? counters.PeakWorkingSetSize
               : 0;
#else
    rusage usage{};
    return getrusage(RUSAGE_SELF, &usage) == 0 ? static_cast<std::size_t>(usage.ru_maxrss) * 1024
                                               : 0;
#endif
}
int main(int argc, char** argv) {
    const int duration = argc > 1 ? std::atoi(argv[1]) : 0;
    if (duration < 0 || duration > 3600)
        return 1;
    JetEngine::Core::DiagnosticRecorder recorder;
    JetEngine::Core::DiagnosticExportQueue exports;
    recorder.Record("Session.Open");
    for (unsigned i = 0; i < 5000; ++i)
        recorder.Record("Frame", JetEngine::Core::DiagnosticOutcome::Success, 1, 1, "stable",
                        "Tick", 1);
    const auto storage = recorder.Events().capacity() * sizeof(JetEngine::Core::RuntimeDiagnostic) +
                         sizeof(recorder) + 2 * (256 * 1024 + sizeof(std::size_t));
    if (storage > 2 * 1024 * 1024)
        return 2;
    const auto start = std::chrono::steady_clock::now();
    double reportAt = 0, exportAt = 0, lifecycleAt = 15;
    std::uint64_t frames = 0, sinks = 0;
    for (;;) {
        const double elapsed =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if (elapsed >= reportAt) {
            const auto& stats = recorder.Retention();
            std::printf(
                "elapsed_s=%.3f frames=%llu records=%zu storage_bytes=%zu peak_rss_bytes=%zu ordinary_dropped=%llu critical_dropped=%llu export_sinks=%llu\n",
                elapsed, static_cast<unsigned long long>(frames), recorder.Events().size(), storage,
                PeakRss(), static_cast<unsigned long long>(stats.ordinaryDropped),
                static_cast<unsigned long long>(stats.criticalDropped),
                static_cast<unsigned long long>(sinks));
            std::fflush(stdout);
            reportAt += 10;
        }
        if (elapsed >= duration)
            break;
        recorder.SetFrame(frames++);
        recorder.Record("Frame", JetEngine::Core::DiagnosticOutcome::Success, 1, 1, "stable",
                        "Tick", 1);
        if (elapsed >= lifecycleAt) {
            recorder.Record("World.Close");
            recorder.Record("World.Open");
            lifecycleAt += 15;
        }
        if (elapsed >= exportAt) {
            if (!exports.Enqueue("stable", 6) ||
                !exports.DrainOne(
                    [](const char* data, std::size_t size, void* count) {
                        ++*static_cast<std::uint64_t*>(count);
                        return size == 6 && data[0] == 's';
                    },
                    &sinks))
                return 3;
            exportAt += 1;
        }
        if (recorder.Events().size() > 5120 || recorder.Retention().Inconclusive() ||
            exports.Inconclusive())
            return 4;
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    recorder.Record("Session.Close");
    if (recorder.Retention().Inconclusive() || exports.Inconclusive() ||
        recorder.Events().front().stage != "Session.Open")
        return 5;
    std::puts("soak_status=Passed; scope=Core-retention-and-export; physical_thermal_claim=false");
}
