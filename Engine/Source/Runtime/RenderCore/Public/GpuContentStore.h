#pragma once
#include "RenderContent.h"
#include "ContentPin.h"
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
struct GpuContentStats {std::uint32_t tuples=0,meshes=0,materials=0,textures=0,claims=0,heldUnclaimed=0,fencedUnclaimed=0;std::uint64_t peakTuples=0;};
// Scoped GPU residency over Asset CPU requests. Owner-thread typed resources
// are shared by qualified Level claims and exact packet pins. Upload APIs copy CPU bytes before return; native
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
    Core::RuntimeResult Observe(RenderContent,Asset::AssetScope,RenderResidencyObservation&)const;
    Core::RuntimeResult Pin(const RenderContent*,const Asset::AssetScope*,std::size_t,Asset::AssetScope,ContentPin&);
    Core::RuntimeResult EnsurePinned(RenderContent,const ContentPin&,GpuContentView&);
    Core::RuntimeResult Submitted(const ContentPin&,std::uint64_t);
    Core::RuntimeResult Retain(const ContentPin&,ContentPin&);
    void DropScope(Asset::AssetScope)noexcept;
    void Collect()noexcept;
    void Trim()noexcept;
    void Reconcile(const RenderContent*,const Asset::AssetScope*,std::size_t)noexcept;
    bool HasPins()const noexcept;
    bool IsClosed()const noexcept;
    GpuContentStats Stats()const noexcept;
    void Close()noexcept;
    std::size_t MetadataBytes()const noexcept;
private:
    friend class GpuContentStorePool;
    GpuContentStore(GraphicsRHI::IGraphicsDevice&,std::size_t& aggregateTuples);
    Core::RuntimeResult EnsureInternal(RenderContent,Asset::AssetAccess,GpuContentView&);
    struct Impl;std::unique_ptr<Impl> impl_;
};
// One unique renderer-owned service shared across live scopes and packets.
// Claims and packet obligations are explicit; pins never own this service.
class GpuContentStorePool final {
public:
    GpuContentStorePool(GraphicsRHI::IGraphicsDevice&,Asset::AssetSessionService&);
    ~GpuContentStorePool();
    Core::RuntimeResult Select(Asset::AssetScope,GpuContentStore*&);
    Core::RuntimeResult PinCurrent(ContentPin&);
    Core::RuntimeResult Retain(const ContentPin& from,ContentPin& out){return store_?store_->Retain(from,out):GraphicsRHI::ContentFailure(Core::RuntimeResultCode::Cancelled,"RenderCore.Pin");}
    GpuContentStore* Resolve(const ContentPin&)const noexcept;
    void DropScope(Asset::AssetScope)noexcept;
    bool Shutdown()noexcept;
    bool HasPins()const noexcept{return store_&&store_->HasPins();}
    std::size_t MetadataBytes()const noexcept;
private:
    GraphicsRHI::IGraphicsDevice& device_;Asset::AssetSessionService& assets_;
    std::unique_ptr<GpuContentStore> store_;
    Asset::AssetScope scope_{};
};

}
