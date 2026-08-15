#include "RenderSceneBuilder.h"

namespace JetEngine::RenderCore {

void RenderSceneBuilder::Begin() noexcept {
    // clear() keeps the vector's capacity, so a steady-state frame refills
    // storage that already exists and allocates nothing (research R6).
    target_.items.clear();
    target_.view = RenderView{};
    droppedCount_ = 0;
}

void RenderSceneBuilder::SetView(const RenderView& view) noexcept { target_.view = view; }

bool RenderSceneBuilder::AddItem(std::uint64_t objectId, const Math::Mat4& world) {
    if (target_.items.size() >= kMaxItems) {
        ++droppedCount_;
        return false;
    }
    RenderItem item{};
    item.objectId = objectId;
    item.world = world;
    target_.items.push_back(item);
    return true;
}

std::size_t RenderSceneBuilder::ItemCount() const noexcept { return target_.items.size(); }

std::size_t RenderSceneBuilder::DroppedCount() const noexcept { return droppedCount_; }

} // namespace JetEngine::RenderCore
