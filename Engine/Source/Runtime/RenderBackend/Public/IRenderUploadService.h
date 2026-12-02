#pragma once

#include "RenderBackendTypes.h"
#include "RuntimeResult.h"

#include <cstdint>

namespace JetEngine::RenderBackend {

// Narrow ISP interface for asynchronous GPU upload polling/cancellation/release,
// completed GPU fence watermark queries, and render quality profile selection.
// Owner-thread-only.
class IRenderUploadService {
public:
    virtual ~IRenderUploadService() = default;

    virtual Core::RuntimeResult PollUpload(UploadTicket ticket, UploadStatus& outStatus) = 0;
    virtual Core::RuntimeResult CancelUpload(UploadTicket ticket) = 0;
    virtual Core::RuntimeResult ReleaseUpload(UploadTicket ticket) = 0;

    [[nodiscard]] virtual std::uint64_t CompletedSubmissionSerial() const noexcept = 0;

    virtual void SetQualityProfile(RenderQualityProfile profile) noexcept {
        (void)profile;
    }
    [[nodiscard]] virtual RenderQualityProfile QualityProfile() const noexcept {
        return RenderQualityProfile::DesktopDefault;
    }

protected:
    IRenderUploadService() = default;
    IRenderUploadService(const IRenderUploadService&) = default;
    IRenderUploadService& operator=(const IRenderUploadService&) = default;
};

} // namespace JetEngine::RenderBackend
