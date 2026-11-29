#pragma once

#include "RenderBackendTypes.h"
#include "RuntimeResult.h"

#include <cstddef>
#include <cstdint>

namespace JetEngine::RenderBackend {

// Narrow ISP interface for GPU resource creation, async uploads, material
// templates/instances, and non-blocking completed GPU fence watermark queries.
// Owner-thread-only. Upload inputs are copied before creation calls return.
// CPU handle invalidation on Destroy* is immediate while native GPU destruction
// waits for real submission fence completion.
class IRenderResourceService {
public:
    virtual ~IRenderResourceService() = default;

    [[nodiscard]] virtual std::uint64_t DeviceEpoch() const noexcept = 0;
    [[nodiscard]] virtual RenderCapabilities Capabilities() const noexcept = 0;

    virtual Core::RuntimeResult CreateMeshAsync(const MeshUploadDesc& desc, MeshHandle& outMesh,
                                                UploadTicket& outTicket) = 0;
    virtual void DestroyMesh(MeshHandle mesh) noexcept = 0;

    virtual Core::RuntimeResult CreateTexture2DAsync(const Texture2DDesc& desc,
                                                     TextureHandle& outTexture,
                                                     UploadTicket& outTicket) = 0;
    virtual void DestroyTexture2D(TextureHandle texture) noexcept = 0;

    virtual Core::RuntimeResult CreateMaterialTemplate(const std::uint8_t* filamatBytes,
                                                       std::size_t byteSize,
                                                       MaterialTemplateHandle& outTemplate) = 0;
    virtual void DestroyMaterialTemplate(MaterialTemplateHandle matTemplate) noexcept = 0;

    virtual Core::RuntimeResult CreateMaterialInstance(MaterialTemplateHandle matTemplate,
                                                       const MaterialParamValue* params,
                                                       std::size_t paramCount,
                                                       MaterialInstanceHandle& outInstance) = 0;
    virtual void DestroyMaterialInstance(MaterialInstanceHandle instance) noexcept = 0;

    virtual Core::RuntimeResult PollUpload(UploadTicket ticket, UploadStatus& outStatus) = 0;
    virtual Core::RuntimeResult CancelUpload(UploadTicket ticket) = 0;
    virtual Core::RuntimeResult ReleaseUpload(UploadTicket ticket) = 0;

    [[nodiscard]] virtual std::uint64_t CompletedSubmissionSerial() const noexcept = 0;

protected:
    IRenderResourceService() = default;
    IRenderResourceService(const IRenderResourceService&) = default;
    IRenderResourceService& operator=(const IRenderResourceService&) = default;
};

} // namespace JetEngine::RenderBackend
