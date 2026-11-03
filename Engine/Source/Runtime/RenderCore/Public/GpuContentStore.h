#pragma once
#include "RenderContent.h"
#include "AssetSessionService.h"
#include "IGraphicsDevice.h"
#include "RenderContentObservation.h"
#include <memory>
namespace JetEngine::RenderCore {
enum class GpuResidency:std::uint8_t{Loading,Resident};
struct GpuContentView final {
    GpuResidency state=GpuResidency::Loading;
    GraphicsRHI::BufferHandle vertices{},indices{};
    GraphicsRHI::IndexFormat indexFormat=GraphicsRHI::IndexFormat::UInt16;
    std::uint32_t indexCount=0,vertexStride=32;
    GraphicsRHI::TextureHandle texture{};GraphicsRHI::SamplerHandle sampler{};GraphicsRHI::BindingLayoutHandle layout{};
    GraphicsRHI::BindingLayoutDesc shaderInterface{};
    const char* vertexShader=nullptr;const char* fragmentShader=nullptr;
};
// Scoped GPU cache over Asset CPU requests. Owner thread, one active World scope
// for the same-frame renderer. Upload APIs copy CPU bytes before return; native
// allocations/tickets have independent device/fence lifetimes.
class GpuContentStore final {
public:
    explicit GpuContentStore(GraphicsRHI::IGraphicsDevice&);
    ~GpuContentStore();
    Core::RuntimeResult InitializeLifetime(Asset::AssetSessionService&);
    std::uint64_t DeviceEpoch()const noexcept;
    Core::RuntimeResult Ensure(RenderContent,Asset::AssetAccess,GpuContentView&);
    // Owner-thread read of normal Ensure progress only; admits no IO/uploads.
    Core::RuntimeResult Observe(RenderContent,RenderResidencyObservation&)const;
    void Close()noexcept;
    std::size_t MetadataBytes()const noexcept;
private:
    Core::RuntimeResult EnsureInternal(RenderContent,Asset::AssetAccess,GpuContentView&);
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
