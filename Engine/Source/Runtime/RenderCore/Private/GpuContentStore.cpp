#include "GpuContentStore.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <thread>
namespace JetEngine::RenderCore {
namespace {
Core::RuntimeResult Fail(Core::RuntimeResultCode code){return GraphicsRHI::ContentFailure(code,"RenderCore.Residency");}
std::uint32_t U32(const std::uint8_t* bytes){return std::uint32_t(bytes[0])|(std::uint32_t(bytes[1])<<8)|(std::uint32_t(bytes[2])<<16)|(std::uint32_t(bytes[3])<<24);}
std::uint64_t U64(const std::uint8_t* bytes){return U32(bytes)|(std::uint64_t(U32(bytes+4))<<32);}
bool Same(Asset::AssetScope a,Asset::AssetScope b){return a.domain==b.domain&&a.index==b.index&&a.generation==b.generation;}
constexpr GraphicsRHI::BindingDesc ColorBindings[]={{1,0,1,GraphicsRHI::BindingKind::UniformBuffer,GraphicsRHI::ShaderStages::Vertex}};
constexpr GraphicsRHI::BindingDesc TexturedBindings[]={{0,0,1,GraphicsRHI::BindingKind::Sampler,GraphicsRHI::ShaderStages::Fragment},{1,0,1,GraphicsRHI::BindingKind::UniformBuffer,GraphicsRHI::ShaderStages::Vertex},{2,0,1,GraphicsRHI::BindingKind::SampledTexture2D,GraphicsRHI::ShaderStages::Fragment}};
}
struct GpuContentStore::Impl final {
    struct Entry final {
        bool active=false,started=false,cpuReleased=false,textured=false;
        RenderContent content{};Asset::AssetAccess access{};Asset::AssetDemand mesh{},material{},texture{};
        GraphicsRHI::UploadTicket vertexUpload{},indexUpload{},textureUpload{};
        GpuContentView view{};
        RenderResidencyObservation observation{};
    };
    std::size_t* aggregateTuples=nullptr;
    Asset::AssetSessionService* assets=nullptr;Asset::AssetScope ownedScope{};
    GraphicsRHI::IGraphicsDevice& device;std::array<Entry,64> entries{};Asset::AssetScope scope{};std::uint64_t epoch=0;
    const std::thread::id owner=std::this_thread::get_id();
    RenderObservationStage stage=RenderObservationStage::None;
    bool rejected=false;RenderContent rejectedContent{};RenderResidencyObservation rejection{};
    explicit Impl(GraphicsRHI::IGraphicsDevice& graphics):device(graphics),epoch(graphics.DeviceEpoch()){}
    void ReleaseCpu(Entry& entry){for(auto* demand:{&entry.mesh,&entry.material,&entry.texture})if(demand->IsValid()){(void)entry.access.Release(*demand);*demand={};}entry.cpuReleased=true;}
    void Drop(Entry& entry){
        ReleaseCpu(entry);
        for(auto* ticket:{&entry.vertexUpload,&entry.indexUpload,&entry.textureUpload})if(ticket->IsValid()){
            (void)device.CancelUpload(*ticket);(void)device.ReleaseUpload(*ticket);*ticket={};
        }
        device.DestroyBuffer(entry.view.vertices);device.DestroyBuffer(entry.view.indices);device.DestroyTexture(entry.view.texture);
        device.DestroySampler(entry.view.sampler);device.DestroyBindingLayout(entry.view.layout);if(entry.active&&aggregateTuples)--*aggregateTuples;entry={};
    }
    Core::RuntimeResult PollCpu(Asset::AssetAccess access,Asset::AssetDemand demand,Asset::AssetRequestStatus& status){
        auto result=access.Poll(demand,status);if(!result)return result;
        return status.state==Asset::AssetRequestState::Failed||status.state==Asset::AssetRequestState::Cancelled?status.result:Core::RuntimeResult::Success();
    }
    Core::RuntimeResult PollGpu(GraphicsRHI::UploadTicket& ticket,bool& pending){
        if(!ticket.IsValid())return Core::RuntimeResult::Success();GraphicsRHI::UploadStatus status;
        auto result=device.PollUpload(ticket,status);if(!result)return result;
        if(status.state==GraphicsRHI::UploadState::Pending){pending=true;return Core::RuntimeResult::Success();}
        if(status.state!=GraphicsRHI::UploadState::Completed)return status.result?
            Fail(status.state==GraphicsRHI::UploadState::Cancelled?Core::RuntimeResultCode::Cancelled:Core::RuntimeResultCode::GraphicsFailure):status.result;
        result=device.ReleaseUpload(ticket);if(result)ticket={};return result;
    }
};
GpuContentStore::GpuContentStore(GraphicsRHI::IGraphicsDevice& device):impl_(std::make_unique<Impl>(device)){static_assert(sizeof(Impl)<1024*1024,"Residency metadata must fit its reserved CPU allowance.");}
GpuContentStore::GpuContentStore(GraphicsRHI::IGraphicsDevice& device,std::size_t& aggregate):GpuContentStore(device){impl_->aggregateTuples=&aggregate;}
GpuContentStore::~GpuContentStore(){Close();}
std::size_t GpuContentStore::MetadataBytes()const noexcept{return sizeof(Impl);}
void GpuContentStore::Close()noexcept{
    for(auto& entry:impl_->entries)if(entry.active)impl_->Drop(entry);
    if(impl_->assets&&impl_->ownedScope.IsValid())(void)impl_->assets->CloseScope(impl_->ownedScope);
    impl_->ownedScope={};impl_->assets=nullptr;impl_->scope={};
    impl_->rejected=false;impl_->rejectedContent={};impl_->rejection={};
}
Core::RuntimeResult GpuContentStore::InitializeLifetime(Asset::AssetSessionService& assets){
    if(impl_->ownedScope.IsValid())return Fail(Core::RuntimeResultCode::InvalidTransition);
    Asset::AssetScope scope;auto result=assets.OpenScope(scope);if(!result)return result;
    impl_->assets=&assets;impl_->ownedScope=scope;impl_->scope=scope;return Core::RuntimeResult::Success();
}
std::uint64_t GpuContentStore::DeviceEpoch()const noexcept{return impl_->epoch;}
Core::RuntimeResult GpuContentStore::Observe(RenderContent content,RenderResidencyObservation& output)const{
    const auto& self=*impl_;
    if(self.owner!=std::this_thread::get_id())return Fail(Core::RuntimeResultCode::ThreadViolation);
    if(!content.IsValid())return Fail(Core::RuntimeResultCode::InvalidArgument);
    RenderResidencyObservation observed;observed.deviceEpoch=self.device.DeviceEpoch();
    if(self.epoch!=observed.deviceEpoch||!self.scope.IsValid()){observed.state=RenderResidencyState::Unavailable;output=observed;return Core::RuntimeResult::Success();}
    for(const auto& entry:self.entries)if(entry.active&&entry.content.mesh==content.mesh&&entry.content.material==content.material){output=entry.observation;return Core::RuntimeResult::Success();}
    if(self.rejected&&self.rejectedContent.mesh==content.mesh&&self.rejectedContent.material==content.material)observed=self.rejection;
    output=observed;return Core::RuntimeResult::Success();
}
Core::RuntimeResult GpuContentStore::Ensure(RenderContent content,Asset::AssetAccess access,GpuContentView& output){
    auto result=EnsureInternal(content,access,output);auto& self=*impl_;
    RenderResidencyObservation observed;observed.deviceEpoch=self.epoch;observed.stage=self.stage;
    observed.state=result?(output.state==GpuResidency::Resident?RenderResidencyState::Resident:RenderResidencyState::Loading):RenderResidencyState::Failed;
    observed.code=result.Code();
    for(auto& entry:self.entries)if(entry.active&&entry.content.mesh==content.mesh&&entry.content.material==content.material){entry.observation=observed;return result;}
    if(!result&&!self.rejected){self.rejected=true;self.rejectedContent=content;self.rejection=observed;}
    return result;
}
Core::RuntimeResult GpuContentStore::EnsureInternal(RenderContent content,Asset::AssetAccess access,GpuContentView& output){
    auto& self=*impl_;if(self.assets&&self.ownedScope.IsValid())access=self.assets->Access(self.ownedScope);
    self.stage=RenderObservationStage::Admission;
    if(!content.IsValid()||!access.IsValid())return Fail(Core::RuntimeResultCode::InvalidArgument);
    const auto capabilities=self.device.Capabilities();
    if(!capabilities.indexedDraws||!capabilities.texturesRGBA8||!capabilities.samplers||!capabilities.bindingSets||!capabilities.trackedUploads)return Fail(Core::RuntimeResultCode::Unsupported);
    if(self.epoch!=self.device.DeviceEpoch()){Close();self.epoch=self.device.DeviceEpoch();}
    if(!Same(self.scope,access.Scope())){Close();self.scope=access.Scope();}
    Impl::Entry* entry=nullptr;
    for(auto& candidate:self.entries)if(candidate.active&&candidate.content.mesh==content.mesh&&candidate.content.material==content.material){entry=&candidate;break;}
    if(!entry){
        if(self.aggregateTuples&&*self.aggregateTuples>=64)return Fail(Core::RuntimeResultCode::CapacityExceeded);
        for(auto& candidate:self.entries)if(!candidate.active){entry=&candidate;break;}if(!entry)return Fail(Core::RuntimeResultCode::CapacityExceeded);
        entry->active=true;if(self.aggregateTuples)++*self.aggregateTuples;entry->content=content;entry->access=access;
        self.stage=RenderObservationStage::CpuRequest;
        auto result=access.Request(content.mesh,entry->mesh);if(result)result=access.Request(content.material,entry->material);
        if(!result){self.Drop(*entry);return result;}
    }
    if(!entry->cpuReleased){
        self.stage=RenderObservationStage::CpuPoll;
        Asset::AssetRequestStatus mesh,material;auto result=self.PollCpu(access,entry->mesh,mesh);if(!result)return result;
        result=self.PollCpu(access,entry->material,material);if(!result)return result;
        if(mesh.state!=Asset::AssetRequestState::Ready||material.state!=Asset::AssetRequestState::Ready){output=entry->view;return Core::RuntimeResult::Success();}
        self.stage=RenderObservationStage::Decode;
        if(mesh.payload->descriptor.kind!=Asset::AssetKind::Mesh||material.payload->descriptor.kind!=Asset::AssetKind::Material)return Fail(Core::RuntimeResultCode::DataInvalid);
        const auto& materialChunk=material.payload->chunks[0];const auto* data=material.payload->bytes.data+materialChunk.offset;
        const auto key=U64(data);const auto variant=U32(data+8);entry->textured=variant==2;
        Asset::ContentKey shaderKey;std::copy_n(data+16,32,shaderKey.bytes.begin());Asset::CookedShaderVariant shader;
        auto selected=access.Shader(shaderKey,shader);
        if(!selected)return selected;
        if(shader.layoutKey!=key||shader.variant!=variant||shader.layoutVersion!=1||!shader.vertex||!shader.fragment)return Fail(Core::RuntimeResultCode::DataInvalid);
        if(!((key==1&&variant==1)||(key==2&&variant==2)))return Fail(Core::RuntimeResultCode::Unsupported);
        if(entry->textured&&!entry->texture.IsValid()){
            Asset::AssetId texture;std::copy_n(data+48,16,texture.bytes.begin());result=access.Request(texture,entry->texture);if(!result)return result;
        }
        Asset::AssetRequestStatus texture;
        if(entry->textured){result=self.PollCpu(access,entry->texture,texture);if(!result)return result;if(texture.state!=Asset::AssetRequestState::Ready){output=entry->view;return Core::RuntimeResult::Success();}}
        const auto& vertices=mesh.payload->chunks[0];const auto& indices=mesh.payload->chunks[1];
        self.stage=RenderObservationStage::Upload;
        // The v1 scalar wire encoding is little endian, as are both admitted
        // native platforms. No SIMD/struct bytes form a cooked representation.
        const std::uint16_t endian=1;if(*reinterpret_cast<const std::uint8_t*>(&endian)!=1)return Fail(Core::RuntimeResultCode::Unsupported);
        if(!entry->view.vertices.IsValid()){
            result=self.device.UploadBuffer({static_cast<std::size_t>(vertices.length),32,GraphicsRHI::BufferUsage::Vertex},mesh.payload->bytes.data+vertices.offset,static_cast<std::size_t>(vertices.length),entry->view.vertices,entry->vertexUpload);if(!result)return result;
        }
        if(!entry->view.indices.IsValid()){
            result=self.device.UploadBuffer({static_cast<std::size_t>(indices.length),indices.stride,GraphicsRHI::BufferUsage::Index},mesh.payload->bytes.data+indices.offset,static_cast<std::size_t>(indices.length),entry->view.indices,entry->indexUpload);if(!result)return result;
            entry->view.indexCount=indices.count;entry->view.indexFormat=indices.stride==2?GraphicsRHI::IndexFormat::UInt16:GraphicsRHI::IndexFormat::UInt32;
        }
        if(entry->textured&&!entry->view.texture.IsValid()){
            if(texture.payload->descriptor.kind!=Asset::AssetKind::Texture)return Fail(Core::RuntimeResultCode::DataInvalid);
            const auto* info=texture.payload->bytes.data+texture.payload->chunks[0].offset;
            GraphicsRHI::Texture2DDesc desc{U32(info),U32(info+4),U32(info+8),U32(info+16)?GraphicsRHI::GraphicsFormat::R8G8B8A8Srgb:GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm};
            std::array<GraphicsRHI::TextureMipData,16> mips{};if(desc.mipCount>mips.size())return Fail(Core::RuntimeResultCode::Unsupported);
            for(std::uint32_t mip=0;mip<desc.mipCount;++mip){const auto& chunk=texture.payload->chunks[mip+1];mips[mip]={texture.payload->bytes.data+chunk.offset,static_cast<std::size_t>(chunk.length),chunk.stride};}
            result=self.device.CreateTexture2D(desc,mips.data(),desc.mipCount,entry->view.texture,entry->textureUpload);if(!result)return result;
        }
        if(entry->textured&&!entry->view.sampler.IsValid()){result=self.device.CreateSampler({},entry->view.sampler);if(!result)return result;}
        entry->view.shaderInterface=entry->textured?GraphicsRHI::BindingLayoutDesc{2,1,TexturedBindings,3}:GraphicsRHI::BindingLayoutDesc{1,1,ColorBindings,1};
        if(!entry->view.layout.IsValid()){result=self.device.CreateBindingLayout(entry->view.shaderInterface,entry->view.layout);if(!result)return result;}
        entry->view.vertexShader=shader.vertex;
        entry->view.fragmentShader=shader.fragment;
        self.ReleaseCpu(*entry);entry->started=true;
    }
    self.stage=RenderObservationStage::UploadCompletion;
    bool pending=false;auto result=self.PollGpu(entry->vertexUpload,pending);if(!result)return result;
    result=self.PollGpu(entry->indexUpload,pending);if(!result)return result;result=self.PollGpu(entry->textureUpload,pending);if(!result)return result;
    if(!pending&&entry->started)entry->view.state=GpuResidency::Resident;output=entry->view;return Core::RuntimeResult::Success();
}
GpuContentStorePool::GpuContentStorePool(GraphicsRHI::IGraphicsDevice& d,Asset::AssetSessionService& a):device_(d),assets_(a){
    ledger_.SetReleaseObserver(+[](void* p)noexcept{static_cast<GpuContentStorePool*>(p)->Collect();},this);
}
GpuContentStorePool::~GpuContentStorePool(){if(!ledger_.OnOwner()||!Shutdown())std::terminate();}
void GpuContentStorePool::Collect()noexcept{
    if(collecting_)return;collecting_=true;
    for(std::uint32_t i=0;i<stores_.size();++i)if(ledger_.ReleaseEntry(i,0))stores_[i].reset();
    collecting_=false;
}
void GpuContentStorePool::DropScope(Asset::AssetScope scope)noexcept{
    if(current_==UINT32_MAX||!Same(scope,scope_))return;
    const auto index=current_;current_=UINT32_MAX;scope_={};(void)ledger_.ReleaseClaim(root_);ledger_.Retire(index);Collect();
}
bool GpuContentStorePool::Shutdown()noexcept{
    DropScope(scope_);for(std::uint32_t i=0;i<stores_.size();++i)if(stores_[i])ledger_.Retire(i);Collect();return !ledger_.HasPins();
}
Core::RuntimeResult GpuContentStorePool::Select(Asset::AssetScope scope,GpuContentStore*& out){
    if(!ledger_.OnOwner())return Fail(Core::RuntimeResultCode::ThreadViolation);
    if(!scope.IsValid())return Fail(Core::RuntimeResultCode::InvalidArgument);
    if(current_!=UINT32_MAX&&Same(scope,scope_)){out=stores_[current_].get();return Core::RuntimeResult::Success();}
    DropScope(scope_);Collect();
    for(std::uint32_t i=0;i<stores_.size();++i)if(!stores_[i]){
        ContentClaim claim;auto result=ledger_.Claim(i,scope,claim);if(!result)return result;
        try{auto store=std::unique_ptr<GpuContentStore>(new GpuContentStore(device_,aggregateTuples_));result=store->InitializeLifetime(assets_);
            if(!result){(void)ledger_.ReleaseClaim(claim);ledger_.Retire(i);return result;}
            stores_[i]=std::move(store);ledger_.SetResource(i,stores_[i].get());current_=i;scope_=scope;root_=claim;out=stores_[i].get();return Core::RuntimeResult::Success();
        }catch(...){(void)ledger_.ReleaseClaim(claim);ledger_.Retire(i);return Fail(Core::RuntimeResultCode::CapacityExceeded);}
    }return Fail(Core::RuntimeResultCode::CapacityExceeded);
}
Core::RuntimeResult GpuContentStorePool::PinCurrent(ContentPin& out){if(current_==UINT32_MAX)return Fail(Core::RuntimeResultCode::InvalidTransition);return ledger_.Pin(root_,out);}
GpuContentStore* GpuContentStorePool::Resolve(const ContentPin& pin)const noexcept{return ledger_.Valid(pin)?pin.operator->():nullptr;}
std::size_t GpuContentStorePool::MetadataBytes()const noexcept{std::size_t bytes=sizeof(*this);for(const auto& p:stores_)if(p)bytes+=p->MetadataBytes();return bytes;}

}
