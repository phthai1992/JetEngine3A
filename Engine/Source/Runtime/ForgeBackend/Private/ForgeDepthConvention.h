#pragma once

#include "GraphicsTypes.h"

#include "Common_3/Graphics/Interfaces/IGraphics.h"

#include <cstdint>

namespace JetEngine::ForgeBackend::Private {

// The comparison half of the engine's one depth convention (ADR-0010). The
// projection half lives in RenderCore and maps the near plane to 1 and the far
// plane to 0; here a fragment therefore wins when its depth is GREATER, and a
// cleared buffer starts at the far value, 0. Neither value is public: no
// consumer can select or observe the convention, so no consumer can disagree
// with it. Both are pinned by ForgeBackend's own tests -- the one place
// allowed to see them -- so the two halves cannot flip apart.

// 32-bit float depth, chosen privately. It pairs with reverse-Z deliberately:
// a unorm buffer quantizes uniformly and wastes exactly the precision
// reverse-Z redistributes toward the far plane (research R3).
inline constexpr TinyImageFormat kDepthFormat = TinyImageFormat_D32_SFLOAT;

// The far-plane value under reverse-Z. Clearing to it means "nothing has been
// drawn here yet", and every fragment compares greater.
inline constexpr float kDepthClearValue = 0.0F;

// GreaterEqual rather than Greater: redrawing identical geometry in place --
// the equal case -- stays stable instead of z-fighting with itself.
inline constexpr CompareMode kDepthCompare = CMP_GEQUAL;

// The depth handle's index. Colour handles carry the swapchain image index, so
// depth takes an index no image count can ever reach: the two are distinct
// namespaces in one handle type, and a colour handle can never be mistaken for
// the depth one.
inline constexpr std::uint32_t kDepthTargetIndex = 0x8000'0000U;

// The depth target created beside a swapchain: surface extent, private depth
// format, and RESOURCE_STATE_DEPTH_WRITE for its whole life. Nothing presents
// or samples it, so it never needs a per-frame barrier (research R2).
[[nodiscard]] inline RenderTargetDesc MakeDepthTargetDesc(std::uint32_t width,
                                                          std::uint32_t height) noexcept {
    RenderTargetDesc desc = {};
    desc.mWidth = width;
    desc.mHeight = height;
    desc.mDepth = 1;
    desc.mArraySize = 1;
    desc.mMipLevels = 1;
    desc.mSampleCount = SAMPLE_COUNT_1;
    desc.mSampleQuality = 0;
    desc.mFormat = kDepthFormat;
    desc.mStartState = RESOURCE_STATE_DEPTH_WRITE;
    desc.mClearValue.depth = kDepthClearValue;
    desc.mClearValue.stencil = 0;
    desc.pName = "JetEngineSurfaceDepth";
    return desc;
}

// Applies the convention to a Forge graphics pipeline description. `storage`
// is the caller's DepthStateDesc and must outlive the description it is
// attached to. A description that opted into neither test nor write leaves the
// pipeline exactly as it is today: null depth state, unset depth format,
// nothing borrowed (research R3).
inline void ApplyDepthConvention(const GraphicsRHI::GraphicsPipelineDesc& desc,
                                 GraphicsPipelineDesc& graphics,
                                 DepthStateDesc& storage) noexcept {
    if (!desc.depthTest && !desc.depthWrite) {
        graphics.pDepthState = nullptr;
        graphics.mDepthStencilFormat = TinyImageFormat_UNDEFINED;
        return;
    }
    storage = {};
    storage.mDepthTest = desc.depthTest;
    storage.mDepthWrite = desc.depthWrite;
    storage.mDepthFunc = kDepthCompare;
    graphics.pDepthState = &storage;
    graphics.mDepthStencilFormat = kDepthFormat;
}

// Attaches the frame's depth target to a render-target binding. `loadAction`
// is LOAD for a bind and CLEAR for a clear; the clear value is the
// convention's, never a caller's. A frame with no depth target leaves the
// binding's depth half untouched -- exactly today's colour-only bind.
inline void ApplyDepthBinding(BindRenderTargetsDesc& binding, RenderTarget* depthTarget,
                              LoadActionType loadAction) noexcept {
    if (depthTarget == nullptr) { return; }
    binding.mDepthStencil.pDepthStencil = depthTarget;
    binding.mDepthStencil.mLoadAction = loadAction;
    binding.mDepthStencil.mOverrideClearValue = 1;
    binding.mDepthStencil.mClearValue.depth = kDepthClearValue;
    binding.mDepthStencil.mClearValue.stencil = 0;
}

// The depth target's per-generation bookkeeping. It lives in its own object,
// not in a loose device member, so the property the reload gate's accounting
// rests on -- a generation's depth target is created with that generation and
// destroyed with it, and two generations' resources are never live at once --
// is something one type can be asked about, and asked without a live renderer
// (research risk 1).
class ForgeSurfaceDepthTargets final {
public:
    // Records the target created for `generation`. Refuses a second record
    // while one is live: that is precisely the leak across surface
    // recreation the 20-cycle assertion exists to catch.
    bool Track(std::uint64_t generation, RenderTarget* target) noexcept {
        if (target == nullptr || generation == 0 || target_ != nullptr) { return false; }
        target_ = target;
        generation_ = generation;
        return true;
    }

    // Hands the native back for destruction and forgets it. Null when nothing
    // is live or when `generation` is not the live one -- a stale unload must
    // never destroy the current generation's target.
    RenderTarget* Untrack(std::uint64_t generation) noexcept {
        if (target_ == nullptr || generation != generation_) { return nullptr; }
        return ReleaseAny();
    }

    // The teardown path, where the generation is no longer interesting and
    // nothing may be left behind.
    RenderTarget* ReleaseAny() noexcept {
        RenderTarget* released = target_;
        target_ = nullptr;
        generation_ = 0;
        return released;
    }

    [[nodiscard]] RenderTarget* Target() const noexcept { return target_; }
    [[nodiscard]] std::uint64_t Generation() const noexcept { return generation_; }
    // 0 or 1, never more: the count the accounting asserts.
    [[nodiscard]] std::uint32_t LiveCount() const noexcept { return target_ != nullptr ? 1U : 0U; }

    [[nodiscard]] GraphicsRHI::RenderTargetHandle Handle() const noexcept {
        if (target_ == nullptr) { return {}; }
        return GraphicsRHI::RenderTargetHandle{kDepthTargetIndex,
                                               static_cast<std::uint32_t>(generation_)};
    }

private:
    RenderTarget* target_ = nullptr;
    std::uint64_t generation_ = 0;
};

} // namespace JetEngine::ForgeBackend::Private
