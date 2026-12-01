#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <exception>
#include <thread>
namespace JetEngine::EngineRuntime::Private {
// Session sequencer owns admission and Fence. Work sees captured private data;
// callers must keep it alive through Fence and apply results on the owner thread.
class BoundedWorkExecutor final {
public:
    struct Access {
        std::uintptr_t begin = 0;
        std::size_t size = 0;
        bool write = false;
    };
    struct Work {
        void (*prepare)(void*) = nullptr;
        void* context = nullptr;
        std::array<Access, 8> access{};
        const std::atomic<bool>* cancelled = nullptr;
    };
    explicit BoundedWorkExecutor(unsigned workers = 0) : workers_(workers <= 2 ? workers : 0) {
    }
    bool Admit(Work work) noexcept {
        if (!work.prepare || count_ == work_.size())
            return false;
        for (const auto& range : work.access)
            if (range.size > UINTPTR_MAX - range.begin)
                return false;
        work_[count_++] = work;
        return true;
    }
    // All prepared results remain caller-private. Fence never applies them.
    void Fence() {
        bool conflict = false;
        for (std::size_t i = 0; i < count_; ++i)
            for (std::size_t j = 0; j < i; ++j)
                for (const auto& a : work_[i].access)
                    for (const auto& b : work_[j].access)
                        if (a.size && b.size && (a.write || b.write) &&
                            a.begin < b.begin + b.size && b.begin < a.begin + a.size)
                            conflict = true;
        std::array<std::exception_ptr, 64> errors{};
        auto run = [&](std::size_t i) {
            const auto& item = work_[i];
            if (item.cancelled && item.cancelled->load(std::memory_order_acquire))
                return;
            try {
                item.prepare(item.context);
            } catch (...) {
                errors[i] = std::current_exception();
            }
        };
        if (!workers_ || conflict) {
            for (std::size_t i = 0; i < count_; ++i)
                run(i);
        } else {
            std::atomic<std::size_t> next{0};
            auto drain = [&] {
                for (;;) {
                    const auto i = next.fetch_add(1);
                    if (i >= count_)
                        break;
                    run(i);
                }
            };
            std::array<std::thread, 2> threads;
            unsigned started = 0;
            try {
                for (; started < workers_; ++started)
                    threads[started] = std::thread(drain);
            } catch (...) {
                for (unsigned i = 0; i < started; ++i)
                    threads[i].join();
                count_ = 0;
                throw;
            }
            for (unsigned i = 0; i < started; ++i)
                threads[i].join();
        }
        const auto count = count_;
        count_ = 0;
        for (std::size_t i = 0; i < count; ++i)
            if (errors[i])
                std::rethrow_exception(errors[i]);
    }
    std::size_t Pending() const noexcept {
        return count_;
    }

private:
    std::array<Work, 64> work_{};
    std::size_t count_ = 0;
    unsigned workers_ = 0;
};
}
