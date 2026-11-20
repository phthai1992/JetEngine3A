#include "AssetSessionService.h"
#include "MeshSections.h"
#include "PayloadPages.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <exception>
#include <new>
#include <thread>

namespace JetEngine::Asset {
namespace {
Core::RuntimeResult Fail(Core::RuntimeResultCode code){return Core::RuntimeResult::Failure(code,"Asset.Session","Asset operation rejected.",Core::RuntimeResultSeverity::Recoverable);}
std::uint64_t Domain(){static std::atomic<std::uint64_t> next{1};auto value=next.load();for(;;){if(!value||value==UINT64_MAX)return 0;if(next.compare_exchange_weak(value,value+1))return value;}}
bool DefinitionDependencies(const CookedPayloadView& view,const CookedPayloadDesc* entries,std::size_t count){
    if(view.descriptor.kind==AssetKind::Mesh){
        if(view.chunkCount!=5||view.chunks[4].tag!=kChunkTagDeps)return view.chunkCount==2;
        const auto& deps=view.chunks[4];
        if(deps.stride!=48||deps.length!=std::uint64_t(deps.count)*48)return false;
        for(std::uint32_t i=0;i<deps.count;++i){
            const auto* row=view.bytes.data+deps.offset+std::uint64_t(i)*48;
            AssetId id{};ContentKey key{};
            std::copy_n(row,16,id.bytes.begin());
            std::copy_n(row+16,32,key.bytes.begin());
            bool matched=false;
            for(std::size_t e=0;e<count;++e){
                if(entries[e].id==id&&entries[e].key==key&&entries[e].kind==AssetKind::Material){matched=true;break;}
            }
            if(!matched)return false;
        }
        return true;
    }
    if(view.descriptor.kind!=AssetKind::WorldDocument&&view.descriptor.kind!=AssetKind::LevelDocument&&view.descriptor.kind!=AssetKind::ModelDocument)return true;
    const auto& deps=view.chunks[1];for(std::uint32_t i=0;i<deps.count;++i){const auto* row=view.bytes.data+deps.offset+48*i;bool found=false;
        for(std::size_t j=0;j<count;++j)if(std::equal(entries[j].id.bytes.begin(),entries[j].id.bytes.end(),row)&&std::equal(entries[j].key.bytes.begin(),entries[j].key.bytes.end(),row+16)){
            const auto kind=static_cast<std::uint32_t>(entries[j].kind);
            if(view.descriptor.kind==AssetKind::WorldDocument)found=kind==5;
            else if(view.descriptor.kind==AssetKind::LevelDocument)found=(kind>=1&&kind<=3)||kind==5||kind==6;
            else found=kind==1||kind==3;
            break;}
        if(!found)return false;
    }return true;
}
bool Same(AssetScope a,AssetScope b){return a.domain==b.domain&&a.index==b.index&&a.generation==b.generation;}
}
struct AssetSessionService::Impl final {
    enum class ScopeState:std::uint8_t{Free,Open,Closing};
    enum class NodeState:std::uint8_t{Free,Queued,Reading,Cancelling,AwaitingPreparation,Preparing,Ready,Failed};
    struct Scope final{std::uint32_t generation=1;ScopeState state=ScopeState::Free;};
    struct Demand final{std::uint32_t generation=1,node=0;AssetScope scope{};bool active=false;};
    struct Entry final{std::array<char,256> path{};CookedPayloadDesc descriptor;};
    struct Node final{
        Private::PayloadPages bytes;CookedPayloadView view{};ByteReadTicket io{};
        std::uint64_t offset=0,generation=0;std::uint32_t entry=0,references=0,readSize=0;
        std::atomic<bool> cancelPreparation{false},preparationDone{false};
        std::uint64_t preparationToken=0,preparationBytes=0;
        NodeState state=NodeState::Free;Core::RuntimeResultCode error=Core::RuntimeResultCode::Success;
    };
    struct Storage final{std::array<Scope,32> scopes{};std::array<Demand,1024> demands{};std::array<Entry,64> entries{};std::array<Node,64> nodes{};};
    IAssetByteSource* source;std::uint64_t session,domain=Domain();const ProjectContentDesc* selected;AssetServiceLimits limits;
    Private::PayloadPages metadata;Storage* data=nullptr;std::uint32_t entryCount=0;
    std::uint64_t nextPreparation=1,nextNodeGeneration=1;
    AssetServiceStats stats{};std::thread::id owner=std::this_thread::get_id();bool initialized=false,stopping=false;
    Impl(IAssetByteSource* bytes,std::uint64_t generation,const ProjectContentDesc* content,AssetServiceLimits cfg):source(bytes),session(generation),selected(content),limits(cfg){}
    ~Impl(){if(data)data->~Storage();}
    Core::RuntimeResult Thread()const{return owner==std::this_thread::get_id()?Core::RuntimeResult::Success():Fail(Core::RuntimeResultCode::ThreadViolation);}
    Scope* Find(AssetScope scope){if(!data||scope.domain!=domain||!scope.IsValid()||scope.index>=limits.scopes)return nullptr;auto& item=data->scopes[scope.index];return item.state!=ScopeState::Free&&item.generation==scope.generation?&item:nullptr;}
    Demand* Find(AssetDemand demand,AssetScope scope){if(!data||demand.domain!=domain||!demand.IsValid()||demand.index>=limits.demands)return nullptr;auto& item=data->demands[demand.index];return item.active&&item.generation==demand.generation&&Same(item.scope,scope)?&item:nullptr;}
    void FreeBytes(Node& node){const auto bytes=node.bytes.Bytes();node.bytes.Reset();node.view={};stats.allocatedBytes-=bytes;}
    void FreeNode(Node& node){FreeBytes(node);node.state=NodeState::Free;node.io={};node.references=0;node.offset=0;node.generation=0;node.error=Core::RuntimeResultCode::Success;--stats.requests;}
    bool Evict(std::uint64_t wanted,Node* except=nullptr){
        for(auto& node:data->nodes){if(wanted<=limits.content.maxCpuBytes-stats.allocatedBytes)return true;
            if(&node!=except&&!node.references&&(node.state==NodeState::Ready||node.state==NodeState::Failed)&&!node.io.IsValid())FreeNode(node);
        }
        return wanted<=limits.content.maxCpuBytes-stats.allocatedBytes;
    }
    void Drop(Demand& demand){
        auto& node=data->nodes[demand.node];--node.references;demand.active=false;--stats.demands;
        demand.generation=demand.generation>=limits.maxGeneration?0:demand.generation+1;
        if(!node.references && node.state==NodeState::Preparing)node.cancelPreparation.store(true,std::memory_order_release);
        if(!node.references&&(node.state==NodeState::Queued||node.state==NodeState::Reading||node.state==NodeState::AwaitingPreparation)){
            if(node.io.IsValid()){(void)source->Cancel(node.io);node.state=NodeState::Cancelling;node.error=Core::RuntimeResultCode::Cancelled;}
            else{--stats.pending;FreeNode(node);}
        }
    }
    void FinishFailure(Node& node,Core::RuntimeResultCode code){node.state=NodeState::Failed;node.error=code;FreeBytes(node);--stats.pending;}
    bool MaterialDependencies(const CookedPayloadView& view)const{
        if(view.descriptor.kind!=AssetKind::Material)return true;
        const auto& chunk=view.chunks[0];if(chunk.length==48)return true;
        AssetId texture;std::copy_n(view.bytes.data+chunk.offset+48,16,texture.bytes.begin());
        for(std::uint32_t i=0;i<entryCount;++i)if(data->entries[i].descriptor.kind==AssetKind::Texture&&data->entries[i].descriptor.id==texture)return true;
        return false;
    }
    // Private sequential preparation consumer. Reads immutable admitted bytes;
    // publishes no service state. Pump alone applies the prepared value.
    Core::RuntimeResult Prepare(const Node& node, CookedPayloadView& prepared) const {
        const auto& entry = data->entries[node.entry];
        auto result = ValidateCookedPayload(
            {node.bytes.Data(), static_cast<std::size_t>(entry.descriptor.byteSize)},
            entry.descriptor, limits.content.validation, prepared);
        if (!result) return result;
        std::array<CookedPayloadDesc,64> catalog{};for(std::uint32_t i=0;i<entryCount;++i)catalog[i]=data->entries[i].descriptor;
        return MaterialDependencies(prepared)&&DefinitionDependencies(prepared,catalog.data(),entryCount) ? Core::RuntimeResult::Success()
            : Fail(Core::RuntimeResultCode::DataInvalid);
    }
    void Start(Node& node){
        const auto& entry=data->entries[node.entry];node.readSize=static_cast<std::uint32_t>(std::min<std::uint64_t>(entry.descriptor.byteSize-node.offset,limits.content.readChunkBytes));
        const auto started=source->BeginRead({entry.path.data(),node.offset,node.readSize,session},node.io);
        if(started)node.state=NodeState::Reading;
        else if(started.Code()!=Core::RuntimeResultCode::CapacityExceeded)FinishFailure(node,started.Code());
    }
};

struct AssetSessionService::PreparationWork::Data final {
    Private::PayloadPages allocation;
    CookedPayloadDesc descriptor{};CookedValidationLimits limits{};CookedPayloadView prepared{};
    std::array<CookedPayloadDesc,64> catalog{};std::uint32_t catalogCount=0;
    std::array<AssetId,64> textures{};std::uint32_t textureCount=0,index=0;
    std::uint64_t domain=0,session=0,token=0,charge=0;
    std::uint8_t* bytes=nullptr;
    std::atomic<bool>* cancelled=nullptr;std::atomic<bool>* done=nullptr;
    Core::RuntimeResultCode result=Core::RuntimeResultCode::Success;
};
std::array<AssetSessionService::PreparationWork::MemoryRange,8> AssetSessionService::PreparationWork::Access()const noexcept {
    std::array<MemoryRange,8> ranges{};if(!data_)return ranges;
    ranges[0]={reinterpret_cast<std::uintptr_t>(data_->allocation.Data()),static_cast<std::size_t>(data_->charge),true};
    ranges[1]={reinterpret_cast<std::uintptr_t>(data_->cancelled),sizeof(std::atomic<bool>),false};
    ranges[2]={reinterpret_cast<std::uintptr_t>(data_->done),sizeof(std::atomic<bool>),true};return ranges;
}
void AssetSessionService::PreparationWork::Reset()noexcept {
    if(!data_)return;auto allocation=std::move(data_->allocation);data_->~Data();data_=nullptr;
}
AssetSessionService::PreparationWork::~PreparationWork(){Reset();}
AssetSessionService::PreparationWork::PreparationWork(PreparationWork&& other)noexcept:data_(std::exchange(other.data_,nullptr)){}
AssetSessionService::PreparationWork& AssetSessionService::PreparationWork::operator=(PreparationWork&& other)noexcept {if(this!=&other){Reset();data_=std::exchange(other.data_,nullptr);}return *this;}
Core::RuntimeResult AssetSessionService::CapturePreparation(PreparationWork& output) {
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;
    if(output.data_ || !self.initialized || self.stopping)return Fail(Core::RuntimeResultCode::InvalidTransition);
    for(std::uint32_t i=0;i<self.limits.requests;++i){auto& node=self.data->nodes[i];
        if(node.state!=Impl::NodeState::AwaitingPreparation)continue;
        const auto& desc=self.data->entries[node.entry].descriptor;
        if(self.nextPreparation==UINT64_MAX || desc.byteSize>SIZE_MAX-sizeof(PreparationWork::Data))return Fail(Core::RuntimeResultCode::CapacityExceeded);
        const auto charge=Private::PayloadPages::Reservation(sizeof(PreparationWork::Data)+desc.byteSize);
        if(!charge || !self.Evict(charge,&node))return Fail(Core::RuntimeResultCode::CapacityExceeded);
        Private::PayloadPages storage;if(!storage.Allocate(charge))return Fail(Core::RuntimeResultCode::CapacityExceeded);
        auto* data=new(storage.Data())PreparationWork::Data{};
        data->allocation=std::move(storage);data->charge=charge;data->descriptor=desc;data->limits=self.limits.content.validation;
        data->bytes=data->allocation.Data()+sizeof(PreparationWork::Data);
        std::memcpy(data->bytes,node.bytes.Data(),static_cast<std::size_t>(desc.byteSize));
        for(std::uint32_t entry=0;entry<self.entryCount;++entry)if(self.data->entries[entry].descriptor.kind==AssetKind::Texture)data->textures[data->textureCount++]=self.data->entries[entry].descriptor.id;
        data->catalogCount=self.entryCount;for(std::uint32_t entry=0;entry<self.entryCount;++entry)data->catalog[entry]=self.data->entries[entry].descriptor;
        data->index=i;data->domain=self.domain;data->session=self.session;data->token=self.nextPreparation++;
        node.preparationToken=data->token;node.preparationBytes=charge;
        node.cancelPreparation.store(false);node.preparationDone.store(false);
        data->cancelled=&node.cancelPreparation;data->done=&node.preparationDone;
        self.stats.allocatedBytes+=charge;self.stats.peakBytes=std::max(self.stats.peakBytes,self.stats.allocatedBytes);
        node.state=Impl::NodeState::Preparing;output.data_=data;return Core::RuntimeResult::Success();
    }
    return Fail(Core::RuntimeResultCode::NotFound);
}
void AssetSessionService::Prepare(PreparationWork& work) {
    if(!work.data_)return;auto& data=*work.data_;
    if(data.done->load(std::memory_order_acquire))return;
    try {
    if(data.cancelled->load(std::memory_order_acquire))data.result=Core::RuntimeResultCode::Cancelled;
    else {
        const auto validated=ValidateCookedPayload({data.bytes,static_cast<std::size_t>(data.descriptor.byteSize)},data.descriptor,data.limits,data.prepared);
        data.result=validated.Code();
        if(validated&&!DefinitionDependencies(data.prepared,data.catalog.data(),data.catalogCount))data.result=Core::RuntimeResultCode::DataInvalid;
        if(validated && data.descriptor.kind==AssetKind::Material && data.prepared.chunks[0].length!=48){
            AssetId texture{};std::copy_n(data.bytes+data.prepared.chunks[0].offset+48,16,texture.bytes.begin());
            if(std::find(data.textures.begin(),data.textures.begin()+data.textureCount,texture)==data.textures.begin()+data.textureCount)data.result=Core::RuntimeResultCode::DataInvalid;
        }
    }
    }catch(...){data.result=Core::RuntimeResultCode::CapacityExceeded;}
    data.done->store(true,std::memory_order_release);
}
Core::RuntimeResult AssetSessionService::ApplyPreparation(PreparationWork& work) {
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;
    if(!work.data_)return Fail(Core::RuntimeResultCode::InvalidArgument);
    auto& data=*work.data_;
    if(data.domain!=self.domain || data.session!=self.session || data.index>=self.limits.requests)return Fail(Core::RuntimeResultCode::InvalidArgument);
    auto& node=self.data->nodes[data.index];
    if(node.state!=Impl::NodeState::Preparing || node.preparationToken!=data.token || !node.preparationDone.load(std::memory_order_acquire))return Fail(Core::RuntimeResultCode::InvalidTransition);
    self.stats.allocatedBytes-=node.preparationBytes;node.preparationBytes=0;
    if(!node.references){--self.stats.pending;self.FreeNode(node);work.Reset();return Core::RuntimeResult::Success();}
    if(node.cancelPreparation.load(std::memory_order_acquire)){
        // A newly admitted scope may share the asset after the old scope closed.
        // Discard the old result, then prepare again only after this acknowledgement.
        node.state=Impl::NodeState::AwaitingPreparation;node.cancelPreparation.store(false);
        work.Reset();return Core::RuntimeResult::Success();
    }
    if(data.result!=Core::RuntimeResultCode::Success){self.FinishFailure(node,data.result);work.Reset();return Core::RuntimeResult::Success();}
    node.view=data.prepared;node.view.bytes={node.bytes.Data(),static_cast<std::size_t>(data.descriptor.byteSize)};
    node.state=Impl::NodeState::Ready;--self.stats.pending;work.Reset();return Core::RuntimeResult::Success();
}
AssetSessionService::AssetSessionService(IAssetByteSource* source,std::uint64_t session,const ProjectContentDesc* selected,AssetServiceLimits limits):impl_(std::make_unique<Impl>(source,session,selected,limits)){}
AssetSessionService::~AssetSessionService(){if(impl_->initialized&&!Shutdown())std::terminate();}
Core::RuntimeResult AssetSessionService::Initialize(){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;
    if(self.initialized||self.data)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(!self.session||!self.domain||!self.limits.demands||self.limits.demands>1024||!self.limits.requests||self.limits.requests>64||!self.limits.scopes||self.limits.scopes>32||!self.limits.maxGeneration||!self.limits.content.readChunkBytes)return Fail(Core::RuntimeResultCode::InvalidArgument);
    const auto metadata=Private::PayloadPages::Reservation(sizeof(Impl::Storage));
    if(!metadata||metadata>self.limits.content.maxCpuBytes)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    if(!self.metadata.Allocate(metadata))return Fail(Core::RuntimeResultCode::CapacityExceeded);
    self.data=new(self.metadata.Data())Impl::Storage;self.stats.metadataBytes=metadata;self.stats.allocatedBytes=self.stats.peakBytes=metadata;
    if(self.selected){
        if(!self.source)return Fail(Core::RuntimeResultCode::InvalidArgument);
        if(!self.selected->ValidCatalog())return Fail(Core::RuntimeResultCode::DataInvalid);
        for(std::uint32_t i=0;i<self.selected->Shaders().size();++i){const auto& shader=self.selected->Shaders()[i];
            if(!shader.key.IsValid()||!shader.layoutKey||!shader.layoutVersion||!shader.variant||!IsPortableCookedPath(shader.vertex)||!IsPortableCookedPath(shader.fragment))return Fail(Core::RuntimeResultCode::DataInvalid);
            for(std::uint32_t previous=0;previous<i;++previous)if(self.selected->Shaders()[previous].key==shader.key)return Fail(Core::RuntimeResultCode::DataInvalid);
        }
        for(const auto& file:self.selected->Files()){
            if(!IsPortableCookedPath(file.path)||std::strlen(file.path)>=256||!file.payload.id.IsValid()||!file.payload.key.IsValid()||file.payload.byteSize<96)return Fail(Core::RuntimeResultCode::DataInvalid);
            for(std::uint32_t i=0;i<self.entryCount;++i)if(self.data->entries[i].descriptor.id==file.payload.id)return Fail(Core::RuntimeResultCode::DataInvalid);
            auto& entry=self.data->entries[self.entryCount++];std::strcpy(entry.path.data(),file.path);entry.descriptor=file.payload;
        }
    }
    self.initialized=true;return Core::RuntimeResult::Success();
}
Core::RuntimeResult AssetSessionService::Shader(AssetScope scope,ContentKey key,CookedShaderVariant& output){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;const auto* found=self.Find(scope);
    if(!found||found->state!=Impl::ScopeState::Open)return Fail(Core::RuntimeResultCode::InvalidTransition);
    if(!self.selected)return Fail(Core::RuntimeResultCode::NotFound);
    for(std::uint32_t i=0;i<self.selected->Shaders().size();++i)if(self.selected->Shaders()[i].key==key){output=self.selected->Shaders()[i];return Core::RuntimeResult::Success();}
    return Fail(Core::RuntimeResultCode::NotFound);
}
Core::RuntimeResult AssetSessionService::OpenScope(AssetScope& output){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;
    if(!self.initialized||self.stopping)return Fail(Core::RuntimeResultCode::InvalidTransition);
    for(std::uint32_t i=0;i<self.limits.scopes;++i){auto& scope=self.data->scopes[i];if(scope.state==Impl::ScopeState::Free&&scope.generation){scope.state=Impl::ScopeState::Open;++self.stats.scopes;output={self.domain,i,scope.generation};return Core::RuntimeResult::Success();}}
    return Fail(Core::RuntimeResultCode::CapacityExceeded);
}
AssetAccess AssetSessionService::Access(AssetScope scope)noexcept{AssetAccess access;access.owner_=this;access.scope_=scope;return access;}
Core::RuntimeResult AssetSessionService::BeginCloseScope(AssetScope scope){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;auto* found=self.Find(scope);if(!found)return Fail(Core::RuntimeResultCode::InvalidArgument);
    found->state=Impl::ScopeState::Closing;return Core::RuntimeResult::Success();
}
Core::RuntimeResult AssetSessionService::CloseScope(AssetScope scope){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;auto* found=self.Find(scope);if(!found)return Fail(Core::RuntimeResultCode::InvalidArgument);
    found->state=Impl::ScopeState::Closing;
    for(auto& demand:self.data->demands)if(demand.active&&Same(demand.scope,scope))self.Drop(demand);
    found->state=Impl::ScopeState::Free;found->generation=found->generation>=self.limits.maxGeneration?0:found->generation+1;--self.stats.scopes;return Core::RuntimeResult::Success();
}
Core::RuntimeResult AssetSessionService::Request(AssetScope scope,AssetId asset,AssetDemand& output){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;auto* owner=self.Find(scope);
    if(!owner||owner->state!=Impl::ScopeState::Open||self.stopping)return Fail(Core::RuntimeResultCode::InvalidTransition);
    std::uint32_t entry=0;while(entry<self.entryCount&&self.data->entries[entry].descriptor.id!=asset)++entry;
    if(entry==self.entryCount)return Fail(Core::RuntimeResultCode::NotFound);
    Impl::Demand* demand=nullptr;std::uint32_t demandIndex=0;
    for(std::uint32_t i=0;i<self.limits.demands;++i)if(!self.data->demands[i].active&&self.data->demands[i].generation){demand=&self.data->demands[i];demandIndex=i;break;}
    if(!demand)return Fail(Core::RuntimeResultCode::CapacityExceeded);
    Impl::Node* node=nullptr;std::uint32_t nodeIndex=0;
    for(std::uint32_t i=0;i<self.limits.requests;++i){auto& candidate=self.data->nodes[i];if(candidate.state!=Impl::NodeState::Free&&candidate.entry==entry){node=&candidate;nodeIndex=i;break;}}
    if(node&&node->state==Impl::NodeState::Failed&&!node->references){self.FreeNode(*node);node=nullptr;}
    if(node&&node->state==Impl::NodeState::Cancelling&&!node->references&&node->error!=Core::RuntimeResultCode::Cancelled){node->error=Core::RuntimeResultCode::Cancelled;}
    if(!node){
        for(std::uint32_t i=0;i<self.limits.requests;++i)if(self.data->nodes[i].state==Impl::NodeState::Free){node=&self.data->nodes[i];nodeIndex=i;break;}
        if(!node)for(std::uint32_t i=0;i<self.limits.requests;++i){auto& candidate=self.data->nodes[i];if(!candidate.references&&!candidate.io.IsValid()&&(candidate.state==Impl::NodeState::Ready||candidate.state==Impl::NodeState::Failed)){self.FreeNode(candidate);node=&candidate;nodeIndex=i;break;}}
        if(!node||self.nextNodeGeneration==UINT64_MAX)return Fail(Core::RuntimeResultCode::CapacityExceeded);
        const auto& descriptor=self.data->entries[entry].descriptor;
        if(descriptor.byteSize>self.limits.content.validation.maxPayloadBytes)return Fail(Core::RuntimeResultCode::CapacityExceeded);
        const auto charged=Private::PayloadPages::Reservation(descriptor.byteSize);
        if(!charged||!self.Evict(charged,node))return Fail(Core::RuntimeResultCode::CapacityExceeded);
        self.stats.allocatedBytes+=charged;
        if(!node->bytes.Allocate(charged)){self.stats.allocatedBytes-=charged;return Fail(Core::RuntimeResultCode::CapacityExceeded);}
        self.stats.peakBytes=std::max(self.stats.peakBytes,self.stats.allocatedBytes);node->entry=entry;node->offset=0;node->generation=self.nextNodeGeneration++;node->error=Core::RuntimeResultCode::Success;node->state=Impl::NodeState::Queued;++self.stats.requests;++self.stats.pending;
    }else if(node->state==Impl::NodeState::Ready)++self.stats.cacheHits;
    demand->active=true;demand->node=nodeIndex;demand->scope=scope;++node->references;++self.stats.demands;
    if(node->state==Impl::NodeState::Queued)self.Start(*node);
    output={self.domain,demandIndex,demand->generation};return Core::RuntimeResult::Success();
}
Core::RuntimeResult AssetSessionService::Poll(AssetScope scope,AssetDemand demand,AssetRequestStatus& output){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;auto* owner=self.Find(scope);auto* found=self.Find(demand,scope);
    if(!owner||!found)return Fail(Core::RuntimeResultCode::InvalidArgument);
    AssetRequestStatus status;const auto& node=self.data->nodes[found->node];
    if(owner->state==Impl::ScopeState::Closing){status.state=AssetRequestState::Cancelled;status.result=Fail(Core::RuntimeResultCode::Cancelled);}
    else if(node.state==Impl::NodeState::Ready){status.state=AssetRequestState::Ready;status.payload=&node.view;}
    else if(node.state==Impl::NodeState::Failed){status.state=AssetRequestState::Failed;status.result=Fail(node.error);}
    output=std::move(status);return Core::RuntimeResult::Success();
}
Core::RuntimeResult AssetSessionService::Release(AssetScope scope,AssetDemand demand){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;auto* found=self.Find(demand,scope);if(!found)return Fail(Core::RuntimeResultCode::InvalidArgument);
    self.Drop(*found);return Core::RuntimeResult::Success();
}
Core::RuntimeResult AssetSessionService::Pump(bool deferPreparation){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;if(!self.initialized)return Fail(Core::RuntimeResultCode::InvalidTransition);
    for(std::uint32_t index=0;index<self.limits.requests;++index){auto& node=self.data->nodes[index];
        if(node.state==Impl::NodeState::Free||node.state==Impl::NodeState::Ready||node.state==Impl::NodeState::Failed)continue;
        const auto& entry=self.data->entries[node.entry];
        if(node.state==Impl::NodeState::Preparing)continue;
        if(node.state==Impl::NodeState::AwaitingPreparation){
            if(deferPreparation)continue;
            CookedPayloadView prepared{};const auto ready=self.Prepare(node,prepared);
            if(!ready){self.FinishFailure(node,ready.Code());continue;}
            node.view=prepared;node.state=Impl::NodeState::Ready;--self.stats.pending;continue;
        }
        if(node.state==Impl::NodeState::Queued){
            self.Start(node);if(node.state!=Impl::NodeState::Reading)continue;
        }
        ByteReadCompletion completion;const auto polled=self.source->Poll(node.io,completion);
        if(!polled){(void)self.source->Cancel(node.io);node.state=Impl::NodeState::Cancelling;node.error=polled.Code();continue;}
        if(completion.state==ByteReadState::Pending)continue;
        if(node.state==Impl::NodeState::Cancelling){
            const auto released=self.source->Release(node.io);if(!released)return released;node.io={};
            if(node.references&&node.error==Core::RuntimeResultCode::Cancelled){node.offset=0;node.state=Impl::NodeState::Queued;node.error=Core::RuntimeResultCode::Success;}
            else if(node.references)self.FinishFailure(node,node.error);
            else{--self.stats.pending;self.FreeNode(node);}continue;
        }
        const bool complete=completion.state==ByteReadState::Ready&&completion.bytes.size==node.readSize&&completion.bytes.data;
        if(complete){std::memcpy(node.bytes.Data()+node.offset,completion.bytes.data,node.readSize);node.offset+=node.readSize;self.stats.readBytes+=node.readSize;}
        const auto code=completion.result?Core::RuntimeResultCode::IoFailure:completion.result.Code();
        const auto released=self.source->Release(node.io);if(!released)return released;node.io={};
        if(!complete){self.FinishFailure(node,code);continue;}
        if(node.offset<entry.descriptor.byteSize){node.state=Impl::NodeState::Queued;continue;}
        if(deferPreparation){node.state=Impl::NodeState::AwaitingPreparation;continue;}
        CookedPayloadView prepared{};
        const auto validated = self.Prepare(node, prepared);
        if (!validated) { self.FinishFailure(node, validated.Code()); continue; }
        node.view = std::move(prepared); // owner-thread apply after successful preparation
        node.state=Impl::NodeState::Ready;--self.stats.pending;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult AssetSessionService::Drain(){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;
    const auto begin=std::chrono::steady_clock::now();
    while(self.stats.pending){auto result=Pump();if(!result)return result;
        if(std::chrono::steady_clock::now()-begin>std::chrono::seconds(5))return Fail(Core::RuntimeResultCode::IoFailure);std::this_thread::yield();}
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult AssetSessionService::TrimCache(){auto& self=*impl_;if(auto r=self.Thread();!r)return r;for(auto& node:self.data->nodes)if(!node.references&&!node.io.IsValid()&&(node.state==Impl::NodeState::Ready||node.state==Impl::NodeState::Failed))self.FreeNode(node);return Core::RuntimeResult::Success();}
Core::RuntimeResult AssetSessionService::Shutdown(){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;if(!self.initialized)return Core::RuntimeResult::Success();self.stopping=true;
    for(std::uint32_t i=0;i<self.limits.scopes;++i){auto& scope=self.data->scopes[i];if(scope.state!=Impl::ScopeState::Free){auto closed=CloseScope({self.domain,i,scope.generation});if(!closed)return closed;}}
    if(auto drained=Drain();!drained)return drained;
    for(auto& node:self.data->nodes)if(node.state!=Impl::NodeState::Free)self.FreeNode(node);
    self.initialized=false;return Core::RuntimeResult::Success();
}
Core::RuntimeResult AssetSessionService::BeginShutdown(){
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;if(!self.initialized)return Core::RuntimeResult::Success();self.stopping=true;
    for(std::uint32_t i=0;i<self.limits.scopes;++i)if(self.data->scopes[i].state==Impl::ScopeState::Open)self.data->scopes[i].state=Impl::ScopeState::Closing;
    return Core::RuntimeResult::Success();
}
AssetServiceStats AssetSessionService::Stats()const noexcept{return impl_->stats;}
Core::RuntimeResult AssetSessionService::ObserveRetention(AssetRetentionObservation& output)const{
    auto& self=*impl_;if(auto thread=self.Thread();!thread)return thread;
    if(!self.initialized||!self.data)return Fail(Core::RuntimeResultCode::InvalidTransition);
    AssetRetentionObservation obs{};
    obs.session=self.session;obs.domain=self.domain;
    obs.allocatedBytes=self.stats.allocatedBytes;obs.metadataBytes=self.stats.metadataBytes;
    for(std::uint32_t i=0;i<self.limits.requests;++i){
        const auto& node=self.data->nodes[i];
        if(node.state==Impl::NodeState::Free)continue;
        AssetRetentionEntry item{};
        item.asset=self.data->entries[node.entry].descriptor.id;
        item.generation=node.generation;
        item.demands=node.references;
        item.currentBytes=node.bytes.Bytes();
        item.pendingBytes=node.preparationBytes;
        if(node.references>0)item.reasons|=static_cast<std::uint32_t>(AssetRetentionReason::LevelDemand);
        if(node.state==Impl::NodeState::Queued||node.state==Impl::NodeState::Reading||node.state==Impl::NodeState::AwaitingPreparation)
            item.reasons|=static_cast<std::uint32_t>(AssetRetentionReason::Preparation);
        else if(node.state==Impl::NodeState::Preparing)
            item.reasons|=static_cast<std::uint32_t>(node.cancelPreparation.load(std::memory_order_acquire)?AssetRetentionReason::Cancellation:AssetRetentionReason::Preparation);
        else if(node.state==Impl::NodeState::Cancelling)
            item.reasons|=static_cast<std::uint32_t>(AssetRetentionReason::Cancellation);
        else if(node.state==Impl::NodeState::Ready&&node.references==0)
            item.reasons|=static_cast<std::uint32_t>(AssetRetentionReason::ReusableCache);
        else if(node.state==Impl::NodeState::Failed)
            item.reasons|=static_cast<std::uint32_t>(AssetRetentionReason::RetiringFailure);
        obs.reasons|=item.reasons;
        obs.pendingBytes+=item.pendingBytes;
        obs.entries[obs.entryCount++]=item;
    }
    output=obs;
    return Core::RuntimeResult::Success();
}
bool AssetSessionService::IsOpen(AssetScope scope)const noexcept{auto& self=*impl_;if(self.owner!=std::this_thread::get_id())return false;const auto* s=self.Find(scope);return s&&s->state==Impl::ScopeState::Open&&!self.stopping;}
Core::RuntimeResult AssetSessionService::Descriptor(AssetScope scope,AssetId id,CookedPayloadDesc& out)const{auto& self=*impl_;if(auto r=self.Thread();!r)return r;if(!IsOpen(scope))return Fail(Core::RuntimeResultCode::Cancelled);for(std::uint32_t i=0;i<self.entryCount;++i)if(self.data->entries[i].descriptor.id==id){out=self.data->entries[i].descriptor;return Core::RuntimeResult::Success();}return Fail(Core::RuntimeResultCode::NotFound);}
bool AssetAccess::IsOpen()const noexcept{return owner_&&owner_->IsOpen(scope_);}
Core::RuntimeResult AssetAccess::Descriptor(AssetId id,CookedPayloadDesc& out)const{return owner_?owner_->Descriptor(scope_,id,out):Fail(Core::RuntimeResultCode::InvalidArgument);}
Core::RuntimeResult AssetAccess::Request(AssetId asset,AssetDemand& output)const{return owner_?owner_->Request(scope_,asset,output):Fail(Core::RuntimeResultCode::InvalidTransition);}
Core::RuntimeResult AssetAccess::Poll(AssetDemand demand,AssetRequestStatus& output)const{return owner_?owner_->Poll(scope_,demand,output):Fail(Core::RuntimeResultCode::InvalidTransition);}
Core::RuntimeResult AssetAccess::Release(AssetDemand demand)const{return owner_?owner_->Release(scope_,demand):Fail(Core::RuntimeResultCode::InvalidTransition);}
Core::RuntimeResult AssetAccess::Shader(ContentKey key,CookedShaderVariant& output)const{return owner_?owner_->Shader(scope_,key,output):Fail(Core::RuntimeResultCode::InvalidTransition);}
}
