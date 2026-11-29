#pragma once

#include "RenderBackendTypes.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::RenderBackend {

// Narrow ISP interface for per-frame high-level scene submission.
// Owner-thread-only. `items` and their nested material slices are borrowed for
// the duration of SubmitScene only.
class ISceneSubmitter {
public:
    virtual ~ISceneSubmitter() = default;

    // Returns Submitted (with monotonically increasing non-wrapping
    // outSubmissionSerial), Skipped (minimized, zero-extent, or temporarily
    // unavailable surface; outSubmissionSerial is set to 0), or Failed (with
    // typed RuntimeResult; outSubmissionSerial is set to 0).
    virtual SubmitResult SubmitScene(const RenderFrameView& view,
                                     const RenderDrawItem* items,
                                     std::size_t itemCount,
                                     std::uint64_t& outSubmissionSerial) = 0;

protected:
    ISceneSubmitter() = default;
    ISceneSubmitter(const ISceneSubmitter&) = default;
    ISceneSubmitter& operator=(const ISceneSubmitter&) = default;
};

} // namespace JetEngine::RenderBackend
