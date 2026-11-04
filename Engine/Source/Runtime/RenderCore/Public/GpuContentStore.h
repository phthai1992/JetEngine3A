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
    friend class GpuContentStorePool;
    GpuContentStore(GraphicsRHI::IGraphicsDevice&,std::size_t& aggregateTuples);
    Core::RuntimeResult EnsureInternal(RenderContent,Asset::AssetAccess,GpuContentView&);
    struct Impl;std::unique_ptr<Impl> impl_;
};
// Unique renderer-owned service. Four compatibility stores cover the three
// bounded packet slots plus current demand. Root claims and packet obligations
// are explicit; retirement never gives a packet ownership of this service.
class GpuContentStorePool final {
public:
    GpuContentStorePool(GraphicsRHI::IGraphicsDevice&,Asset::AssetSessionService&);
    ~GpuContentStorePool();
    Core::RuntimeResult Select(Asset::AssetScope,GpuContentStore*&);
    Core::RuntimeResult PinCurrent(ContentPin&);
    Core::RuntimeResult Retain(const ContentPin& from,ContentPin& out){return ledger_.Duplicate(from,out);}
    GpuContentStore* Resolve(const ContentPin&)const noexcept;
    void DropScope(Asset::AssetScope)noexcept;
    bool Shutdown()noexcept;
    bool HasPins()const noexcept{return ledger_.HasPins();}
    std::size_t MetadataBytes()const noexcept;
private:
    void Collect()noexcept;
    GraphicsRHI::IGraphicsDevice& device_;Asset::AssetSessionService& assets_;
    std::size_t aggregateTuples_=0;
    ContentPinLedger ledger_;std::array<std::unique_ptr<GpuContentStore>,4> stores_{};
    std::uint32_t current_=UINT32_MAX;Asset::AssetScope scope_{};ContentClaim root_{};bool collecting_=false;
};

}
