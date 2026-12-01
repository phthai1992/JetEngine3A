#pragma once
#include "Host/PlayLevelContent.h"
#include <cstddef>
#include <new>
#include <utility>
namespace JetEngine::SceneFramework {
class PlanDecodeContext;
// Unique source-pool bookkeeping; storage is borrowed from the application.
// Owner-thread only, no allocations outside storage, no ref-counted owners.
class PlanPool final {
public:
    explicit PlanPool(GameFramework::PlayPlanStorage) noexcept;
    PlanPool(const PlanPool&) = delete;
    PlanPool& operator=(const PlanPool&) = delete;
    std::size_t UsedBytes() const noexcept {
        return used_;
    }
    std::size_t PeakBytes() const noexcept {
        return peak_;
    }

private:
    friend class PlanDecodeContext;
    struct alignas(std::max_align_t) Block {
        std::size_t bytes = 0;
        Block* next = nullptr;
        Block* ownedNext = nullptr;
        void* data = nullptr;
        void (*destroy)(void*) noexcept = nullptr;
        bool free = true;
    };
    Block* Allocate(std::size_t, std::size_t) noexcept;
    void Release(Block*) noexcept;
    Block* first_ = nullptr;
    std::size_t used_ = 0, peak_ = 0;
};
// One decoder/PreparedLevel uniquely owns its block chain. Config destructors
// run once, before block reuse, including partial/throwing decode. Config/input
// borrows must never escape into gameplay objects. Scratch uses the same charge.
class PlanDecodeContext final {
public:
    explicit PlanDecodeContext(PlanPool& pool) noexcept : pool_(pool) {
    }
    ~PlanDecodeContext() {
        Reset();
    }
    PlanDecodeContext(const PlanDecodeContext&) = delete;
    PlanDecodeContext& operator=(const PlanDecodeContext&) = delete;
    Core::RuntimeResult Allocate(std::size_t bytes, std::size_t alignment, void*& out);
    template <class T, class... Args> Core::RuntimeResult Create(T*& out, Args&&... args) {
        static_assert(std::is_nothrow_destructible<T>::value,
                      "Plan configuration cleanup must be noexcept.");
        void* storage = nullptr;
        auto result = Allocate(sizeof(T), alignof(T), storage);
        if (!result)
            return result;
        T* value = new (storage) T{std::forward<Args>(args)...};
        RegisterDestructor(value, +[](void* p) noexcept { static_cast<T*>(p)->~T(); });
        out = value;
        return Core::RuntimeResult::Success();
    }
    void Reset() noexcept;

private:
    void RegisterDestructor(void*, void (*)(void*) noexcept) noexcept;
    PlanPool& pool_;
    PlanPool::Block* owned_ = nullptr;
};
}
