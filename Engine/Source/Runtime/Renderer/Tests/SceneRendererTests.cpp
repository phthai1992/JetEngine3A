#include "TestFramework.h"
#include "SceneRenderer.h"
#include "../Private/SceneConstants.h"
#include "CookedFixtureSource.h"
#include "ICommandList.h"
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>
using namespace JetEngine;
namespace {
struct Commands final:GraphicsRHI::ICommandList {
    std::vector<std::uint32_t> instances;unsigned clears=0;
    void SetRenderTarget(GraphicsRHI::RenderTargetHandle)override{}
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle,const GraphicsRHI::Color&,GraphicsRHI::RenderTargetHandle)override{++clears;}
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle)override{}
    void BindVertexBuffer(GraphicsRHI::BufferHandle,std::uint32_t,std::uint64_t)override{}
    void BindConstantBuffer(GraphicsRHI::BufferHandle)override{JET_CHECK(false);}
    void Draw(std::uint32_t,std::uint32_t,std::uint32_t)override{JET_CHECK(false);}
    Core::RuntimeResult BindIndexBuffer(GraphicsRHI::BufferHandle,GraphicsRHI::IndexFormat,std::uint64_t)override{return Core::RuntimeResult::Success();}
    Core::RuntimeResult BindBindingSet(GraphicsRHI::BindingSetHandle)override{return Core::RuntimeResult::Success();}
    Core::RuntimeResult DrawIndexed(std::uint32_t count,std::uint32_t,std::int32_t,std::uint32_t copies)override{JET_CHECK(count==3);instances.push_back(copies);return Core::RuntimeResult::Success();}
};
class Device final:public GraphicsRHI::IGraphicsDevice{
public:
    std::uint32_t next=1;std::uint64_t ticket=1;GraphicsRHI::GraphicsPipelineDesc pipeline;
    std::vector<std::vector<std::uint8_t>> updates;std::map<std::uint32_t,unsigned> buffers,deleted;unsigned released=0,pipelines=0,destroyedPipelines=0;
    Core::RuntimeResult Initialize()override{return Core::RuntimeResult::Success();}Core::RuntimeResult WaitIdle()override{return Core::RuntimeResult::Success();}void Shutdown()noexcept override{}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc&)override{return Core::RuntimeResult::Success();}void UnloadRenderSurface(std::uint64_t)noexcept override{}
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&,const void*,std::size_t,GraphicsRHI::BufferHandle& out)override{out={next++,1};buffers[out.Index()]=1;return Core::RuntimeResult::Success();}
    void DestroyBuffer(GraphicsRHI::BufferHandle handle)noexcept override{if(handle.IsValid())++deleted[handle.Index()];}
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle,const void* data,std::size_t bytes)override{updates.emplace_back(static_cast<const std::uint8_t*>(data),static_cast<const std::uint8_t*>(data)+bytes);return Core::RuntimeResult::Success();}
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc& desc,GraphicsRHI::PipelineHandle& out)override{pipeline=desc;out={next++,1};++pipelines;return Core::RuntimeResult::Success();}
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle handle)noexcept override{if(handle.IsValid())++destroyedPipelines;}
    GraphicsRHI::GraphicsCapabilities Capabilities()const noexcept override{GraphicsRHI::GraphicsCapabilities result;result.indexedDraws=result.texturesRGBA8=result.samplers=result.bindingSets=result.trackedUploads=true;return result;}
    std::uint64_t DeviceEpoch()const noexcept override{return 1;}
    Core::RuntimeResult CreateBindingLayout(const GraphicsRHI::BindingLayoutDesc& desc,GraphicsRHI::BindingLayoutHandle& out)override{auto valid=GraphicsRHI::ValidateBindingLayout(desc);if(valid)out={next++,1};return valid;}
    Core::RuntimeResult CreateBindingSet(const GraphicsRHI::BindingSetDesc&,GraphicsRHI::BindingSetHandle& out)override{out={next++,1};return Core::RuntimeResult::Success();}
    Core::RuntimeResult CreateSampler(const GraphicsRHI::SamplerDesc&,GraphicsRHI::SamplerHandle& out)override{out={next++,1};return Core::RuntimeResult::Success();}
    Core::RuntimeResult UploadBuffer(const GraphicsRHI::BufferDesc& desc,const void* data,std::size_t bytes,GraphicsRHI::BufferHandle& out,GraphicsRHI::UploadTicket& upload)override{auto result=CreateBuffer(desc,data,bytes,out);upload={1,ticket++};return result;}
    Core::RuntimeResult CreateTexture2D(const GraphicsRHI::Texture2DDesc&,const GraphicsRHI::TextureMipData*,std::size_t,GraphicsRHI::TextureHandle& out,GraphicsRHI::UploadTicket& upload)override{out={next++,1};upload={1,ticket++};return Core::RuntimeResult::Success();}
    Core::RuntimeResult PollUpload(GraphicsRHI::UploadTicket,GraphicsRHI::UploadStatus& out)override{out.state=GraphicsRHI::UploadState::Completed;return Core::RuntimeResult::Success();}
    Core::RuntimeResult CancelUpload(GraphicsRHI::UploadTicket)override{return Core::RuntimeResult::Success();}
    Core::RuntimeResult ReleaseUpload(GraphicsRHI::UploadTicket)override{++released;return Core::RuntimeResult::Success();}
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t,GraphicsRHI::FrameContext&)override{return {GraphicsRHI::FrameAcquireStatus::Skipped,Core::RuntimeResult::Success()};}
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext&)override{return Core::RuntimeResult::Success();}void DiscardFrame(GraphicsRHI::FrameContext&)noexcept override{}
};
GraphicsRHI::RenderSurfaceDesc Surface(){GraphicsRHI::RenderSurfaceDesc out;out.width=640;out.height=480;out.generation=1;out.imageCount=2;out.colorFormat=GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;return out;}
struct Fixture final {
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords project{"Sandbox"};Asset::AssetSessionService assets{&bytes,1,&project.descriptor};Asset::AssetScope scope;
    Device device;Commands commands;Renderer::SceneRenderer renderer;RenderCore::RenderScene scene;GraphicsRHI::FrameContext frame{1,0,&commands,{0,1},{}};
    Fixture(){JET_CHECK(assets.Initialize()&&assets.OpenScope(scope));renderer.SetAssetService(&assets);JET_CHECK(renderer.Initialize(device,Surface()));scene.scope=scope;}
    void Items(std::size_t count){scene.items.clear();for(std::size_t i=0;i<count;++i){RenderCore::RenderItem item;item.objectId=i;item.content={project.descriptor.files[0].payload.id,project.descriptor.files[2].payload.id};item.world=Math::Mat4::translation(Math::Vec3(float(i),2,3));scene.items.push_back(item);}}
    void Render(){for(int i=0;i<30;++i){JET_CHECK(assets.Pump());commands.instances.clear();device.updates.clear();JET_CHECK(renderer.Render(scene,frame));if(renderer.LastContentStats().rendered==scene.items.size())return;}JET_CHECK(false);}
};
}
JET_TEST("Typed resident mesh rendering binds declared indexed content and copies composed matrices"){
    Fixture f;f.Items(2);f.scene.view.view=Math::Mat4::translation(Math::Vec3(1,2,3));f.scene.view.projection=Math::Mat4::scale(Math::Vec3(2,3,4));f.Render();
    JET_CHECK(f.commands.instances.size()==1&&f.commands.instances[0]==2&&f.device.updates.size()==1);
    JET_CHECK(f.device.pipeline.depthTest&&f.device.pipeline.depthWrite&&f.device.pipeline.bindingLayout.IsValid()&&f.device.pipeline.vertexStride==32);
    Renderer::Private::SceneConstants constants;JET_CHECK(f.device.updates[0].size()==sizeof(constants));std::memcpy(&constants,f.device.updates[0].data(),sizeof(constants));
    const auto expected=f.scene.view.projection*f.scene.view.view;
    for(int col=0;col<4;++col)for(int row=0;row<4;++row)JET_CHECK(std::fabs(constants.viewProjection.getElem(col,row)-expected.getElem(col,row))<0.00001f);
    JET_CHECK(constants.world[1].getElem(3,0)==1&&f.device.released==3);
}
JET_TEST("Complete 129 item scenes use distinct uniform batches without truncating the last item"){
    Fixture f;f.Items(129);f.Render();JET_CHECK(f.commands.instances.size()==2&&f.commands.instances[0]==128&&f.commands.instances[1]==1&&f.device.updates.size()==2);
    Renderer::Private::SceneConstants tail;std::memcpy(&tail,f.device.updates[1].data(),sizeof(tail));JET_CHECK(tail.world[0].getElem(3,0)==128);
    JET_CHECK(f.renderer.LastContentStats().rendered==129&&f.renderer.LastContentStats().loading==0);
}
JET_TEST("Empty and unresolved content clears without substituting built-in geometry"){
    Fixture f;JET_CHECK(f.renderer.Render(f.scene,f.frame));JET_CHECK(f.commands.clears==1&&f.commands.instances.empty());
    f.scene.items.resize(1);JET_CHECK(f.renderer.Render(f.scene,f.frame));JET_CHECK(f.commands.instances.empty()&&f.renderer.LastContentStats().loading==1);
}
JET_TEST("Material shader keys must resolve to a matching declared recipe"){
    Fixture f;f.Items(1);f.project.descriptor.shaders[0].layoutKey=99;
    bool rejected=false;for(int i=0;i<30&&!rejected;++i){JET_CHECK(f.assets.Pump());const auto result=f.renderer.Render(f.scene,f.frame);if(!result){JET_CHECK(result.Code()==Core::RuntimeResultCode::DataInvalid);rejected=true;}}
    JET_CHECK(rejected&&f.commands.instances.empty()&&f.device.pipelines==0);
}
JET_TEST("An empty scene after World close releases scoped native ownership"){
    Fixture f;f.Items(129);f.Render();JET_CHECK(f.assets.CloseScope(f.scope));f.scene.scope={};f.scene.items.clear();
    JET_CHECK(f.renderer.Render(f.scene,f.frame));JET_CHECK(f.device.destroyedPipelines==f.device.pipelines);
    for(const auto& pair:f.device.buffers)JET_CHECK(f.device.deleted[pair.first]==1);
}
JET_TEST("Stale surface leases fail and all owned mesh constant buffers retire once on shutdown"){
    Fixture f;f.Items(129);f.Render();f.frame.surfaceGeneration=2;JET_CHECK(!f.renderer.Render(f.scene,f.frame));
    f.renderer.Shutdown();for(const auto& pair:f.device.buffers)JET_CHECK(f.device.deleted[pair.first]==1);JET_CHECK(f.device.pipelines==f.device.destroyedPipelines);
}

JET_TEST("Packet residency pins survive World scope close and release only after their last owner") {
    Fixture f;f.Items(1);f.Render();
    std::shared_ptr<RenderCore::GpuContentStore> pins;JET_CHECK(f.renderer.PinFrame(f.scene,pins));
    RenderCore::GpuContentView view;JET_CHECK(pins->Ensure(f.scene.items[0].content,f.assets.Access(f.scope),view));
    JET_CHECK(view.state==RenderCore::GpuResidency::Resident);
    JET_CHECK(f.assets.CloseScope(f.scope));
    RenderCore::RenderScene empty;JET_CHECK(f.renderer.Render(empty,f.frame));
    JET_CHECK(f.device.deleted[view.vertices.Index()]==0&&f.device.deleted[view.indices.Index()]==0);
    JET_CHECK(f.renderer.Render(f.scene,f.frame,pins));JET_CHECK(f.renderer.LastContentStats().rendered==1);
    f.renderer.Shutdown();JET_CHECK(f.device.deleted[view.vertices.Index()]==0);
    pins.reset();JET_CHECK(f.device.deleted[view.vertices.Index()]==1&&f.device.deleted[view.indices.Index()]==1);
    JET_CHECK(f.assets.Stats().scopes==0);
}
