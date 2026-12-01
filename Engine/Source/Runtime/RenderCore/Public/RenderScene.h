#pragma once

#include "Core/Public/Math.h"
#include "RenderContent.h"
#include "AssetSessionService.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace JetEngine::RenderCore {

// The frame's viewpoint, as matrices only. Which entity supplied it, and the
// field of view that shaped it, are game-side facts that never cross here.
//
// WARNING (ADR-0006): the math value types are SIMD-aligned and their default
// constructors deliberately leave garbage. Every Math::Mat4 in this module --
// storage, locals, and test fixtures alike -- is explicitly initialized.
struct RenderView final {
    Math::Mat4 view = Math::Mat4::Identity();
    Math::Mat4 projection = Math::Mat4::Identity();
};

// One thing to draw. objectId is opaque: it orders and names the item for
// diagnostics and must never be resolved back against a World.
struct RenderItem final {
    std::uint64_t objectId = 0;
    Math::Mat4 world = Math::Mat4::Identity();
    RenderContent content{};
    Asset::AssetScope scope{}; // exact lower-service content demand; no native Level identity
};

// Immutable per-frame snapshot. Owned by EngineRuntime for the whole session
// and refilled every frame. Valid from the start of the Extract phase until
// the end of the Render phase of the same frame; reading it outside that
// window is a contract violation. It holds no pointer, no EntityId, and
// nothing requiring a World to interpret -- that rule is what lets Render move
// to another thread later without a contract change (ADR-0009).
struct RenderScene final {
    RenderView view{};
    std::vector<RenderItem> items{};
    Asset::AssetScope scope{};
};

// Upload batch size, never a scene population cap. The renderer splits a full
// snapshot into independent constants/bindings within common uniform limits.
inline constexpr std::size_t kUploadBatchItems = 128;
inline constexpr std::size_t kMaxItems = kUploadBatchItems; // predecessor source spelling

} // namespace JetEngine::RenderCore
