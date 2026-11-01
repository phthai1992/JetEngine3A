#pragma once
#include "ForgeResourceRegistry.h"
#include "GraphicsContent.h"
#include "Common_3/Graphics/Interfaces/IGraphics.h"
#include <array>
#include <memory>
namespace JetEngine::ForgeBackend::Private {
struct NativeBindingLayout final {
    bool allocated=false;GpuUseId use{};std::uint64_t key=0;std::uint32_t version=0,count=0;
    std::array<GraphicsRHI::BindingDesc,32> bindings{};
    std::array<Descriptor,32> descriptors{};
    std::array<std::uint32_t,4> offsets{},counts{};
#if defined(VULKAN)
    std::array<DescriptorSetLayoutDesc,4> layouts{};
#endif
    GraphicsRHI::BindingLayoutDesc Description()const noexcept{return {key,version,bindings.data(),count};}
};
struct NativeBindingSet final {
    bool allocated=false;GpuUseId use{};NativeBindingLayout* layout=nullptr;std::uint32_t count=0,ownerCount=0;
    std::array<GraphicsRHI::BindingValue,32> values{};
    std::array<GpuUseId,33> owners{};
    std::array<DescriptorSet*,4> groups{};
};
// Fixed metadata arenas. Immutable native descriptors retain their referenced
// allocations; CPU handle invalidation still prevents new resource recording.
class ForgeBindingRegistry final {
public:
    ForgeBindingRegistry(Renderer*,ForgeResourceRegistry&);
    ~ForgeBindingRegistry();
    Core::RuntimeResult CreateLayout(const GraphicsRHI::BindingLayoutDesc&,GraphicsRHI::BindingLayoutHandle&);
    Core::RuntimeResult CreateSet(const GraphicsRHI::BindingSetDesc&,GraphicsRHI::BindingSetHandle&);
    Core::RuntimeResult CreateSampler(const GraphicsRHI::SamplerDesc&,GraphicsRHI::SamplerHandle&);
    Core::RuntimeResult Bind(Cmd*,std::uint32_t,GpuUseId,GraphicsRHI::BindingSetHandle);
    void Release(NativeBindingSet*) noexcept;
    void Release(NativeBindingLayout*) noexcept;
    static std::size_t MetadataBytes() noexcept;
private:
    struct Storage;std::unique_ptr<Storage> storage_;
    Renderer* renderer_;ForgeResourceRegistry& resources_;
};
}
