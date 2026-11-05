#include "GpuContentStore.h"
#include <algorithm>
#include <array>
#include <thread>
namespace JetEngine::RenderCore {
namespace {
Core::RuntimeResult Fail(Core::RuntimeResultCode c){return GraphicsRHI::ContentFailure(c,"RenderCore.Residency");}
bool Same(Asset::AssetScope a,Asset::AssetScope b){return a.domain==b.domain&&a.index==b.index&&a.generation==b.generation;}
bool Same(RenderContent a,RenderContent b){return a.mesh==b.mesh&&a.material==b.material;}
std::uint32_t U32(const std::uint8_t* p){return std::uint32_t(p[0])|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);}
std::uint64_t U64(const std::uint8_t* p){return U32(p)|(std::uint64_t(U32(p+4))<<32);}
constexpr GraphicsRHI::BindingDesc ColorBindings[]={{1,0,1,GraphicsRHI::BindingKind::UniformBuffer,GraphicsRHI::ShaderStages::Vertex}};
constexpr GraphicsRHI::BindingDesc TexturedBindings[]={{0,0,1,GraphicsRHI::BindingKind::Sampler,GraphicsRHI::ShaderStages::Fragment},{1,0,1,GraphicsRHI::BindingKind::UniformBuffer,GraphicsRHI::ShaderStages::Vertex},{2,0,1,GraphicsRHI::BindingKind::SampledTexture2D,GraphicsRHI::ShaderStages::Fragment}};
}
struct GpuContentStore::Impl {
 struct Resource {
  bool active=false,decoded=false;unsigned users=0;Asset::CookedPayloadDesc descriptor{};Asset::AssetDemand demand{};
  GraphicsRHI::BufferHandle vertices{},indices{};GraphicsRHI::TextureHandle texture{};GraphicsRHI::SamplerHandle sampler{};GraphicsRHI::BindingLayoutHandle layout{};
  std::array<GraphicsRHI::UploadTicket,2> uploads{};unsigned textureIndex=64,indexCount=0,indexStride=2;bool textured=false;Asset::CookedShaderVariant shader{};
  Core::RuntimeResultCode error=Core::RuntimeResultCode::Success;
 };
 struct Tuple {bool active=false,retiring=false;RenderContent content{};unsigned mesh=64,material=64;std::uint64_t generation=0;RenderResidencyObservation observation{};};
 struct Claim {bool active=false;unsigned entry=64;Asset::AssetAccess access{};ContentClaim token{};};
 GraphicsRHI::IGraphicsDevice& device;Asset::AssetSessionService* assets=nullptr;Asset::AssetScope uploadScope{};std::uint64_t epoch=0,peak=0,nextGeneration=1;
 std::array<Resource,64> meshes{},materials{},textures{};std::array<Tuple,64> tuples{};std::array<Claim,64> claims{};ContentPinLedger ledger;
 const std::thread::id owner=std::this_thread::get_id();bool collecting=false,closing=false;
 bool rejected=false;RenderContent rejectedContent{};RenderResidencyObservation rejection{};RenderObservationStage stage=RenderObservationStage::Admission;
 explicit Impl(GraphicsRHI::IGraphicsDevice& d):device(d),epoch(d.DeviceEpoch()){}
 Asset::AssetAccess UploadAccess()const{return assets?assets->Access(uploadScope):Asset::AssetAccess{};}
 std::uint64_t Completed()const{GraphicsRHI::GraphicsResourceStats stats;return device.QueryResourceStats(stats)?stats.completedSerial:UINT64_MAX;}
 unsigned Find(RenderContent c)const{for(unsigned i=0;i<64;++i)if(tuples[i].active&&Same(tuples[i].content,c))return i;return 64;}
 Claim* Scoped(unsigned index,Asset::AssetScope scope){for(auto& c:claims)if(c.active&&c.entry==index&&Same(c.access.Scope(),scope)&&ledger.Valid(c.token))return &c;return nullptr;}
 Core::RuntimeResult ResourceFor(std::array<Resource,64>& pool,Asset::AssetId id,Asset::AssetKind kind,Asset::AssetAccess caller,unsigned& out){
  Asset::CookedPayloadDesc descriptor;auto r=caller.Descriptor(id,descriptor);if(!r)return r;if(descriptor.kind!=kind)return Fail(Core::RuntimeResultCode::DataInvalid);
  for(unsigned i=0;i<64;++i)if(pool[i].active&&pool[i].descriptor.id==id&&pool[i].descriptor.key==descriptor.key){++pool[i].users;out=i;return Core::RuntimeResult::Success();}
  for(unsigned i=0;i<64;++i)if(!pool[i].active){auto& value=pool[i];value={};value.active=true;value.users=1;value.descriptor=descriptor;r=UploadAccess().Request(id,value.demand);if(!r){value={};return r;}out=i;return r;}
  return Fail(Core::RuntimeResultCode::CapacityExceeded);
 }
 Core::RuntimeResult Payload(Resource& r,Asset::AssetRequestStatus& out){if(r.error!=Core::RuntimeResultCode::Success)return Fail(r.error);stage=RenderObservationStage::CpuPoll;auto result=UploadAccess().Poll(r.demand,out);if(!result)return result;if(out.state==Asset::AssetRequestState::Failed||out.state==Asset::AssetRequestState::Cancelled)return out.result?Fail(Core::RuntimeResultCode::DataInvalid):out.result;return result;}
 void ReleaseCpu(Resource& r){if(r.demand.IsValid()){(void)UploadAccess().Release(r.demand);r.demand={};}}
 Core::RuntimeResult PollUploads(Resource& r,bool& pending){stage=RenderObservationStage::UploadCompletion;for(auto& t:r.uploads)if(t.IsValid()){GraphicsRHI::UploadStatus s;auto result=device.PollUpload(t,s);if(!result)return result;if(s.state==GraphicsRHI::UploadState::Pending){pending=true;continue;}if(s.state!=GraphicsRHI::UploadState::Completed)return s.result?Fail(Core::RuntimeResultCode::GraphicsFailure):s.result;result=device.ReleaseUpload(t);if(!result)return result;t={};}return Core::RuntimeResult::Success();}
 bool Cancelled(Resource& r){for(auto& t:r.uploads)if(t.IsValid()){(void)device.CancelUpload(t);GraphicsRHI::UploadStatus s;auto result=device.PollUpload(t,s);if(!result||s.state==GraphicsRHI::UploadState::Pending)return false;if(!device.ReleaseUpload(t))return false;t={};}return true;}
 Core::RuntimeResult Mesh(Resource& mesh){
  if(mesh.decoded)return Core::RuntimeResult::Success();Asset::AssetRequestStatus payload;auto r=Payload(mesh,payload);if(!r||payload.state!=Asset::AssetRequestState::Ready)return r;stage=RenderObservationStage::Upload;
  const auto& v=payload.payload->chunks[0];const auto& i=payload.payload->chunks[1];
  if(!mesh.vertices.IsValid()){r=device.UploadBuffer({std::size_t(v.length),32,GraphicsRHI::BufferUsage::Vertex},payload.payload->bytes.data+v.offset,std::size_t(v.length),mesh.vertices,mesh.uploads[0]);if(!r)return r;}
  if(!mesh.indices.IsValid()){r=device.UploadBuffer({std::size_t(i.length),i.stride,GraphicsRHI::BufferUsage::Index},payload.payload->bytes.data+i.offset,std::size_t(i.length),mesh.indices,mesh.uploads[1]);if(!r)return r;}
  mesh.indexCount=i.count;mesh.indexStride=i.stride;mesh.decoded=true;ReleaseCpu(mesh);return Core::RuntimeResult::Success();
 }
 Core::RuntimeResult Texture(Resource& texture){
  if(texture.decoded)return Core::RuntimeResult::Success();Asset::AssetRequestStatus payload;auto r=Payload(texture,payload);if(!r||payload.state!=Asset::AssetRequestState::Ready)return r;stage=RenderObservationStage::Upload;
  const auto* data=payload.payload->bytes.data+payload.payload->chunks[0].offset;GraphicsRHI::Texture2DDesc desc{U32(data),U32(data+4),U32(data+8),U32(data+16)?GraphicsRHI::GraphicsFormat::R8G8B8A8Srgb:GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm};std::array<GraphicsRHI::TextureMipData,16> mips{};if(desc.mipCount>16)return Fail(Core::RuntimeResultCode::Unsupported);
  for(unsigned i=0;i<desc.mipCount;++i){const auto& c=payload.payload->chunks[i+1];mips[i]={payload.payload->bytes.data+c.offset,std::size_t(c.length),c.stride};}
  if(!texture.texture.IsValid()){r=device.CreateTexture2D(desc,mips.data(),desc.mipCount,texture.texture,texture.uploads[0]);if(!r)return r;}
  if(!texture.sampler.IsValid()){r=device.CreateSampler({},texture.sampler);if(!r)return r;}texture.decoded=true;ReleaseCpu(texture);return Core::RuntimeResult::Success();
 }
 Core::RuntimeResult Material(Resource& material){
  if(material.decoded)return Core::RuntimeResult::Success();Asset::AssetRequestStatus payload;auto r=Payload(material,payload);if(!r||payload.state!=Asset::AssetRequestState::Ready)return r;stage=RenderObservationStage::Decode;
  const auto* data=payload.payload->bytes.data+payload.payload->chunks[0].offset;auto key=U64(data);auto variant=U32(data+8);if(!((key==1&&variant==1)||(key==2&&variant==2)))return Fail(Core::RuntimeResultCode::Unsupported);material.textured=variant==2;
  Asset::ContentKey shader;std::copy_n(data+16,32,shader.bytes.begin());r=UploadAccess().Shader(shader,material.shader);if(!r)return r;
  if(material.shader.layoutKey!=key||material.shader.variant!=variant||material.shader.layoutVersion!=1||!material.shader.vertex||!material.shader.fragment)return Fail(Core::RuntimeResultCode::DataInvalid);
  if(material.textured&&material.textureIndex==64){Asset::AssetId id;std::copy_n(data+48,16,id.bytes.begin());r=ResourceFor(textures,id,Asset::AssetKind::Texture,UploadAccess(),material.textureIndex);if(!r)return r;}
  if(!material.layout.IsValid()){GraphicsRHI::BindingLayoutDesc desc=material.textured?GraphicsRHI::BindingLayoutDesc{2,1,TexturedBindings,3}:GraphicsRHI::BindingLayoutDesc{1,1,ColorBindings,1};r=device.CreateBindingLayout(desc,material.layout);if(!r)return r;}
  material.decoded=true;ReleaseCpu(material);return Core::RuntimeResult::Success();
 }
 bool CanDrop(const Tuple& t){if(t.mesh<64&&meshes[t.mesh].users==1&&!Cancelled(meshes[t.mesh]))return false;if(t.material<64&&materials[t.material].users==1){auto& m=materials[t.material];if(m.textureIndex<64&&textures[m.textureIndex].users==1&&!Cancelled(textures[m.textureIndex]))return false;}return true;}
 void DropResource(Resource& r){ReleaseCpu(r);device.DestroyBuffer(r.vertices);device.DestroyBuffer(r.indices);device.DestroyTexture(r.texture);device.DestroySampler(r.sampler);device.DestroyBindingLayout(r.layout);r={};}
 void Drop(unsigned index){auto& t=tuples[index];if(t.mesh<64&&!--meshes[t.mesh].users)DropResource(meshes[t.mesh]);if(t.material<64&&!--materials[t.material].users){auto& material=materials[t.material];if(material.textureIndex<64&&!--textures[material.textureIndex].users)DropResource(textures[material.textureIndex]);DropResource(material);}t={};}
 Core::RuntimeResult Progress(unsigned index,GpuContentView& out){
  auto& t=tuples[index];auto& mesh=meshes[t.mesh];auto& material=materials[t.material];auto r=Mesh(mesh);if(r)r=Material(material);if(r&&material.decoded&&material.textureIndex<64)r=Texture(textures[material.textureIndex]);
  GpuContentView view;bool pending=!mesh.decoded||!material.decoded||(material.textureIndex<64&&!textures[material.textureIndex].decoded);
  if(r)r=PollUploads(mesh,pending);if(r&&material.textureIndex<64)r=PollUploads(textures[material.textureIndex],pending);
  if(r){view.vertices=mesh.vertices;view.indices=mesh.indices;view.indexCount=mesh.indexCount;view.indexFormat=mesh.indexStride==2?GraphicsRHI::IndexFormat::UInt16:GraphicsRHI::IndexFormat::UInt32;view.layout=material.layout;view.shaderInterface=material.textured?GraphicsRHI::BindingLayoutDesc{2,1,TexturedBindings,3}:GraphicsRHI::BindingLayoutDesc{1,1,ColorBindings,1};view.vertexShader=material.shader.vertex;view.fragmentShader=material.shader.fragment;if(material.textureIndex<64){view.texture=textures[material.textureIndex].texture;view.sampler=textures[material.textureIndex].sampler;}if(!pending)view.state=GpuResidency::Resident;out=view;}
  t.observation={r?(pending?RenderResidencyState::Loading:RenderResidencyState::Resident):RenderResidencyState::Failed,r.Code(),stage,epoch,t.generation};return r;
 }
};
GpuContentStore::GpuContentStore(GraphicsRHI::IGraphicsDevice& device):impl_(std::make_unique<Impl>(device)){static_assert(sizeof(Impl)<1024*1024,"Residency service fits the existing metadata reservation.");impl_->ledger.SetDefaultResource(this);impl_->ledger.SetReleaseObserver(+[](void* p)noexcept{static_cast<GpuContentStore*>(p)->Collect();},this);}
GpuContentStore::GpuContentStore(GraphicsRHI::IGraphicsDevice& d,std::size_t&):GpuContentStore(d){}
GpuContentStore::~GpuContentStore(){Close();if(HasPins()||Stats().tuples)std::terminate();}
Core::RuntimeResult GpuContentStore::InitializeLifetime(Asset::AssetSessionService& assets){auto& s=*impl_;if(s.assets)return Fail(Core::RuntimeResultCode::InvalidTransition);auto r=assets.OpenScope(s.uploadScope);if(r){s.assets=&assets;s.closing=false;}return r;}
std::uint64_t GpuContentStore::DeviceEpoch()const noexcept{return impl_->epoch;}
std::size_t GpuContentStore::MetadataBytes()const noexcept{return sizeof(Impl);}
bool GpuContentStore::HasPins()const noexcept{return impl_->ledger.HasPins();}
bool GpuContentStore::IsClosed()const noexcept{return !impl_->assets;}
GpuContentStats GpuContentStore::Stats()const noexcept{GpuContentStats out;auto& s=*impl_;for(unsigned i=0;i<64;++i)if(s.tuples[i].active){++out.tuples;out.heldUnclaimed+=s.ledger.HeldWithoutClaim(i);out.fencedUnclaimed+=s.ledger.FenceWithoutClaim(i,s.Completed());}for(const auto& m:s.meshes)out.meshes+=m.active;for(const auto& m:s.materials)out.materials+=m.active;for(const auto& t:s.textures)out.textures+=t.active;for(const auto& c:s.claims)out.claims+=c.active;out.peakTuples=s.peak;return out;}
void GpuContentStore::Collect()noexcept{
 auto& s=*impl_;if(s.owner!=std::this_thread::get_id()||s.collecting)return;s.collecting=true;
 for(auto& c:s.claims)if(c.active&&(s.closing||!c.access.IsOpen())){c.active=false;(void)s.ledger.ReleaseClaim(c.token);}
 auto completed=s.Completed();for(unsigned i=0;i<64;++i){auto& t=s.tuples[i];if(t.active&&t.observation.state!=RenderResidencyState::Resident&&s.ledger.Unused(i,UINT64_MAX))t.retiring=true;if(!t.active||!t.retiring||!s.ledger.Unused(i,completed))continue;s.ledger.Retire(i);if(s.CanDrop(t)&&s.ledger.ReleaseEntry(i,completed))s.Drop(i);}
 if(s.closing&&!HasPins()&&!Stats().tuples&&s.assets){(void)s.assets->CloseScope(s.uploadScope);s.uploadScope={};s.assets=nullptr;}
 s.collecting=false;
}
void GpuContentStore::Trim()noexcept{auto& s=*impl_;if(s.owner!=std::this_thread::get_id())return;for(unsigned i=0;i<64;++i)if(s.tuples[i].active&&s.ledger.Unused(i,UINT64_MAX))s.tuples[i].retiring=true;Collect();}
void GpuContentStore::Reconcile(const RenderContent* contents,const Asset::AssetScope* scopes,std::size_t count)noexcept{auto& s=*impl_;if(s.owner!=std::this_thread::get_id()||count>64||(count&&(!contents||!scopes)))return;for(auto& claim:s.claims)if(claim.active){bool live=false;for(std::size_t i=0;i<count;++i)if(Same(claim.access.Scope(),scopes[i])&&Same(s.tuples[claim.entry].content,contents[i])){live=true;break;}if(!live){claim.active=false;(void)s.ledger.ReleaseClaim(claim.token);}}Collect();}
void GpuContentStore::DropScope(Asset::AssetScope scope)noexcept{auto& s=*impl_;if(s.owner!=std::this_thread::get_id())return;for(auto& c:s.claims)if(c.active&&Same(c.access.Scope(),scope)){c.active=false;(void)s.ledger.ReleaseClaim(c.token);}Trim();}
void GpuContentStore::Close()noexcept{auto& s=*impl_;s.closing=true;for(auto& t:s.tuples)if(t.active)t.retiring=true;Collect();}
Core::RuntimeResult GpuContentStore::Ensure(RenderContent content,Asset::AssetAccess access,GpuContentView& out){auto result=EnsureInternal(content,access,out);if(!result){auto& s=*impl_;if(s.Find(content)==64){s.rejected=true;s.rejectedContent=content;s.rejection={RenderResidencyState::Failed,result.Code(),s.stage,s.epoch};}}return result;}
Core::RuntimeResult GpuContentStore::EnsureInternal(RenderContent content,Asset::AssetAccess access,GpuContentView& out){
 auto& s=*impl_;if(s.owner!=std::this_thread::get_id())return Fail(Core::RuntimeResultCode::ThreadViolation);s.stage=RenderObservationStage::Admission;if(!content.IsValid()||!access.IsValid())return Fail(Core::RuntimeResultCode::InvalidArgument);if(!access.IsOpen())return Fail(Core::RuntimeResultCode::Cancelled);if(s.closing||!s.assets||s.epoch!=s.device.DeviceEpoch())return Fail(Core::RuntimeResultCode::Cancelled);
 auto cap=s.device.Capabilities();if(!cap.indexedDraws||!cap.texturesRGBA8||!cap.samplers||!cap.bindingSets||!cap.trackedUploads)return Fail(Core::RuntimeResultCode::Unsupported);Collect();unsigned index=s.Find(content);
 if(index==64){for(unsigned i=0;i<64;++i)if(!s.tuples[i].active){index=i;break;}if(index==64){Trim();for(unsigned i=0;i<64;++i)if(!s.tuples[i].active){index=i;break;}}if(index==64)return Fail(Core::RuntimeResultCode::CapacityExceeded);}
 auto& t=s.tuples[index];if(!t.active&&s.nextGeneration==UINT64_MAX)return Fail(Core::RuntimeResultCode::CapacityExceeded);if(t.retiring)return Fail(Core::RuntimeResultCode::CapacityExceeded);
 if(!s.Scoped(index,access.Scope())){Impl::Claim* claim=nullptr;for(auto& c:s.claims)if(!c.active){claim=&c;break;}if(!claim)return Fail(Core::RuntimeResultCode::CapacityExceeded);ContentClaim token;auto r=s.ledger.Claim(index,access.Scope(),token);if(!r)return r;claim->active=true;claim->entry=index;claim->access=access;claim->token=token;
  if(!t.active){t.active=true;t.generation=s.nextGeneration++;t.content=content;s.stage=RenderObservationStage::CpuRequest;r=s.ResourceFor(s.meshes,content.mesh,Asset::AssetKind::Mesh,access,t.mesh);if(r)r=s.ResourceFor(s.materials,content.material,Asset::AssetKind::Material,access,t.material);if(!r){claim->active=false;(void)s.ledger.ReleaseClaim(claim->token);t.retiring=true;Collect();return r;}s.ledger.SetResource(index,this);s.peak=std::max<std::uint64_t>(s.peak,Stats().tuples);}}
 return s.Progress(index,out);
}
Core::RuntimeResult GpuContentStore::Observe(RenderContent c,RenderResidencyObservation& out)const{auto& s=*impl_;if(s.owner!=std::this_thread::get_id())return Fail(Core::RuntimeResultCode::ThreadViolation);if(!c.IsValid())return Fail(Core::RuntimeResultCode::InvalidArgument);auto i=s.Find(c);RenderResidencyObservation result;result.deviceEpoch=s.device.DeviceEpoch();if(s.epoch!=result.deviceEpoch)result.state=RenderResidencyState::Unavailable;else if(i<64)result=s.tuples[i].observation;else if(s.rejected&&Same(c,s.rejectedContent))result=s.rejection;out=result;return Core::RuntimeResult::Success();}
Core::RuntimeResult GpuContentStore::Observe(RenderContent c,Asset::AssetScope scope,RenderResidencyObservation& out)const{auto& s=*impl_;if(s.owner!=std::this_thread::get_id())return Fail(Core::RuntimeResultCode::ThreadViolation);auto i=s.Find(c);auto* claim=i<64?s.Scoped(i,scope):nullptr;if(!claim||!claim->access.IsOpen()){out={};out.deviceEpoch=s.device.DeviceEpoch();return Core::RuntimeResult::Success();}return Observe(c,out);}
Core::RuntimeResult GpuContentStore::Pin(const RenderContent* contents,const Asset::AssetScope* scopes,std::size_t count,Asset::AssetScope packetScope,ContentPin& out){auto& s=*impl_;if(s.owner!=std::this_thread::get_id())return Fail(Core::RuntimeResultCode::ThreadViolation);if(count>64||(count&&(!contents||!scopes)))return Fail(Core::RuntimeResultCode::InvalidArgument);std::array<ContentClaim,64> tokens{};for(std::size_t n=0;n<count;++n){auto i=s.Find(contents[n]);auto* c=i<64?s.Scoped(i,scopes[n]):nullptr;if(!c||!c->access.IsOpen())return Fail(Core::RuntimeResultCode::Cancelled);tokens[n]=c->token;}return s.ledger.PinMany(tokens.data(),count,packetScope,out);}
Core::RuntimeResult GpuContentStore::EnsurePinned(RenderContent c,const ContentPin& pin,GpuContentView& out){auto& s=*impl_;if(s.owner!=std::this_thread::get_id())return Fail(Core::RuntimeResultCode::ThreadViolation);auto i=s.Find(c);if(i==64||!s.ledger.Includes(pin,i)||s.epoch!=s.device.DeviceEpoch())return Fail(Core::RuntimeResultCode::Cancelled);return s.Progress(i,out);}
Core::RuntimeResult GpuContentStore::Submitted(const ContentPin& pin,std::uint64_t serial){return impl_->ledger.Submit(pin,serial);}
Core::RuntimeResult GpuContentStore::Retain(const ContentPin& pin,ContentPin& out){return impl_->ledger.Duplicate(pin,out);}
GpuContentStorePool::GpuContentStorePool(GraphicsRHI::IGraphicsDevice& d,Asset::AssetSessionService& a):device_(d),assets_(a){}
GpuContentStorePool::~GpuContentStorePool(){if(!Shutdown())std::terminate();}
Core::RuntimeResult GpuContentStorePool::Select(Asset::AssetScope scope,GpuContentStore*& out){if(!assets_.Access(scope).IsOpen())return Fail(Core::RuntimeResultCode::Cancelled);if(!store_){try{store_=std::make_unique<GpuContentStore>(device_);}catch(...){return Fail(Core::RuntimeResultCode::CapacityExceeded);}}if(store_->IsClosed()){auto r=store_->InitializeLifetime(assets_);if(!r)return r;}scope_=scope;store_->Collect();out=store_.get();return Core::RuntimeResult::Success();}
Core::RuntimeResult GpuContentStorePool::PinCurrent(ContentPin& out){return store_?store_->Pin(nullptr,nullptr,0,scope_,out):Fail(Core::RuntimeResultCode::InvalidTransition);}
GpuContentStore* GpuContentStorePool::Resolve(const ContentPin& pin)const noexcept{return store_&&pin&&pin.operator->()==store_.get()?store_.get():nullptr;}
void GpuContentStorePool::DropScope(Asset::AssetScope scope)noexcept{if(store_){store_->DropScope(scope);if(!store_->Stats().tuples)store_->Close();}if(Same(scope,scope_))scope_={};}
bool GpuContentStorePool::Shutdown()noexcept{if(!store_)return true;store_->Close();return !store_->HasPins()&&!store_->Stats().tuples;}
std::size_t GpuContentStorePool::MetadataBytes()const noexcept{return sizeof(*this)+(store_?store_->MetadataBytes():0);}
}
