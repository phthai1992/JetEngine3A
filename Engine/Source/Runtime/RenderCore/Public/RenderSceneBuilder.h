#pragma once

#include "RenderScene.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::RenderCore {

// The only writer of a RenderScene. Constructed on the stack for one Extract
// phase over a scene it does not own; the reference must outlive it, which the
// engine guarantees by constructing it inside the phase. Never stored, never
// returned, never copied.
class RenderSceneBuilder final {
public:
    explicit RenderSceneBuilder(RenderScene& target) noexcept : target_(target) {}

    RenderSceneBuilder(const RenderSceneBuilder&) = delete;
    RenderSceneBuilder& operator=(const RenderSceneBuilder&) = delete;

    // Clears items without releasing capacity and resets the view to identity.
    // Called by the engine before the game is asked; a game never calls it.
    void Begin() noexcept;

    // Last call wins. A frame in which this is never called draws nothing,
    // which is the correct outcome when a viewpoint cannot be resolved.
    void SetView(const RenderView& view) noexcept;

    // Appends a copy. Returns false once kMaxItems is reached; the excess is
    // dropped and counted rather than truncated silently. Never throws and
    // never fails the frame -- the target's capacity is reserved to the cap
    // by its session-lived owner.
    bool AddItem(std::uint64_t objectId, const Math::Mat4& world);

    [[nodiscard]] std::size_t ItemCount() const noexcept;
    [[nodiscard]] std::size_t DroppedCount() const noexcept;

private:
    RenderScene& target_;
    std::size_t droppedCount_ = 0;
};

} // namespace JetEngine::RenderCore
