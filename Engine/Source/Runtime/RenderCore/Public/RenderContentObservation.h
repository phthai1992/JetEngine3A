#pragma once
#include "RenderContent.h"
#include "AssetSessionService.h"
#include "RuntimeResult.h"
namespace JetEngine::RenderCore {
enum class RenderObservationStage : std::uint32_t {
    None,
    Admission,
    CpuRequest,
    CpuPoll,
    Decode,
    Upload,
    UploadCompletion,
    Pipeline,
    Bindings,
    Submission,
    Scope,
    Surface
};
enum class RenderResidencyState : std::uint8_t {
    NotRequested,
    Loading,
    Resident,
    Failed,
    Unavailable
};
struct RenderResidencyObservation final {
    RenderResidencyState state = RenderResidencyState::NotRequested;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    RenderObservationStage stage = RenderObservationStage::None;
    std::uint64_t deviceEpoch = 0, generation = 0;
    std::uint32_t failingSlot = 0xFFFFFFFFu;
    std::uint32_t failingSection = 0xFFFFFFFFu;
    Asset::AssetId failingMaterial{};
};
enum class RenderContentState : std::uint8_t { NotRequested, Loading, Ready, Failed, Unavailable };
struct RenderContentQuery final {
    Asset::AssetScope scope{};
    RenderContent content{};
};
// Technical values only. Cache residency and display eligibility are distinct.
// Renderer Ready additionally requires compatible pipeline/binding preparation.
struct RenderContentObservation final {
    Asset::AssetScope scope{};
    RenderContent content{};
    RenderContentState state = RenderContentState::NotRequested;
    Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
    RenderObservationStage stage = RenderObservationStage::None;
    std::uint64_t deviceEpoch = 0, surfaceGeneration = 0, frame = 0, generation = 0;
    std::uint32_t failingSlot = 0xFFFFFFFFu;
    std::uint32_t failingSection = 0xFFFFFFFFu;
    Asset::AssetId failingMaterial{};
};
}
