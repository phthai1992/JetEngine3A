#include "PlanDecodeContext.h"
#include "WorldValue.h"
#include <algorithm>
#include <cstdint>
namespace JetEngine::SceneFramework {
namespace {
std::size_t Align(std::size_t n, std::size_t a) noexcept {
    return (n + a - 1) & ~(a - 1);
}
}
PlanPool::PlanPool(GameFramework::PlayPlanStorage storage) noexcept {
    if (!storage.data || storage.size > 4 * 1024 * 1024)
        return;
    auto address = reinterpret_cast<std::uintptr_t>(storage.data);
    auto aligned = Align(address, alignof(Block));
    auto prefix = aligned - address;
    if (prefix > storage.size || storage.size - prefix < sizeof(Block))
        return;
    first_ = new (reinterpret_cast<void*>(aligned)) Block{};
    first_->bytes = storage.size - prefix;
}
PlanPool::Block* PlanPool::Allocate(std::size_t size, std::size_t alignment) noexcept {
    if (!size || !alignment || (alignment & (alignment - 1)) || alignment > 65536 ||
        size > 4 * 1024 * 1024)
        return nullptr;
    for (auto* block = first_; block; block = block->next) {
        if (!block->free)
            continue;
        const auto start = reinterpret_cast<std::uintptr_t>(block),
                   data = Align(start + sizeof(Block), alignment);
        auto needed = Align(data - start + size, alignof(Block));
        if (needed > block->bytes)
            continue;
        if (block->bytes - needed >= sizeof(Block) + alignof(Block)) {
            auto* tail = new (reinterpret_cast<void*>(start + needed)) Block{};
            tail->bytes = block->bytes - needed;
            tail->next = block->next;
            block->bytes = needed;
            block->next = tail;
        }
        block->free = false;
        block->data = reinterpret_cast<void*>(data);
        used_ += block->bytes;
        peak_ = std::max(peak_, used_);
        return block;
    }
    return nullptr;
}
void PlanPool::Release(Block* block) noexcept {
    used_ -= block->bytes;
    block->free = true;
    block->destroy = nullptr;
    block->data = nullptr;
    block->ownedNext = nullptr;
    for (auto* current = first_; current && current->next;) {
        if (current->free && current->next->free) {
            current->bytes += current->next->bytes;
            current->next = current->next->next;
        } else
            current = current->next;
    }
}
Core::RuntimeResult PlanDecodeContext::Allocate(std::size_t bytes, std::size_t alignment,
                                                void*& out) {
    if (!bytes || !alignment || (alignment & (alignment - 1)) || alignment > 65536)
        return DocumentError("Plan allocation size/alignment",
                             Core::RuntimeResultCode::InvalidArgument);
    auto* block = pool_.Allocate(bytes, alignment);
    if (!block)
        return DocumentError("Plan/config/scratch native reservation exceeded",
                             Core::RuntimeResultCode::CapacityExceeded);
    block->ownedNext = owned_;
    owned_ = block;
    out = block->data;
    return Core::RuntimeResult::Success();
}
void PlanDecodeContext::RegisterDestructor(void* data, void (*destroy)(void*) noexcept) noexcept {
    for (auto* block = owned_; block; block = block->ownedNext)
        if (block->data == data) {
            block->destroy = destroy;
            return;
        }
}
void PlanDecodeContext::Reset() noexcept {
    for (auto* block = owned_; block; block = block->ownedNext)
        if (block->destroy) {
            block->destroy(block->data);
            block->destroy = nullptr;
        }
    while (owned_) {
        auto* block = owned_;
        owned_ = block->ownedNext;
        if (block->destroy)
            block->destroy(block->data);
        pool_.Release(block);
    }
}
}
