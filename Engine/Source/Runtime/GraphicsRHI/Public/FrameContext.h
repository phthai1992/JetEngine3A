#pragma once

#include "GraphicsTypes.h"
#include "RuntimeResult.h"

#include <cstdint>

namespace JetEngine::GraphicsRHI {

class ICommandList;

// A FrameContext is a non-owning recording lease. GraphicsRHI owns the command
// list and render target. Both, and this context itself, become invalid when the
// frame is submitted/discarded or its surface generation is unloaded.
struct FrameContext final {
    std::uint64_t surfaceGeneration = 0;
    std::uint64_t frameNumber = 0;
    ICommandList* commandList = nullptr;
    RenderTargetHandle renderTarget{};

    [[nodiscard]] bool IsValid() const noexcept {
        return surfaceGeneration > 0 && commandList != nullptr && renderTarget.IsValid();
    }

    void Invalidate() noexcept {
        surfaceGeneration = 0;
        frameNumber = 0;
        commandList = nullptr;
        renderTarget = {};
    }
};

enum class FrameAcquireStatus : std::uint8_t {
    Ready,
    Skipped,
    Failed,
};

// Skipped is a normal outcome for a minimized, zero-sized, or temporarily
// unavailable surface. Failed indicates a diagnostic RuntimeResult was returned.
struct FrameAcquireResult final {
    FrameAcquireStatus status = FrameAcquireStatus::Failed;
    Core::RuntimeResult result = Core::RuntimeResult::Success();

    [[nodiscard]] bool IsReady() const noexcept { return status == FrameAcquireStatus::Ready; }
    [[nodiscard]] bool WasSkipped() const noexcept { return status == FrameAcquireStatus::Skipped; }
    [[nodiscard]] bool Failed() const noexcept { return status == FrameAcquireStatus::Failed; }
};

} // namespace JetEngine::GraphicsRHI
