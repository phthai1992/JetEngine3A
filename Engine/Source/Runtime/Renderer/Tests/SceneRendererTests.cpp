#include "TestFramework.h"
#include "SceneRenderer.h"
#include "../Private/SceneConstants.h"
#include "CookedFixtureSource.h"
#include "ICommandList.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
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
    std::uint64_t epoch=1;unsigned uploadPolls=0;bool holdUploads=false,failUploads=false,failPipeline=false;
    std::vector<std::vector<std::uint8_t>> updates;std::map<std::uint32_t,unsigned> buffers,deleted;unsigned released=0,pipelines=0,destroyedPipelines=0;
    Core::RuntimeResult Initialize()override{return Core::RuntimeResult::Success();}Core::RuntimeResult WaitIdle()override{return Core::RuntimeResult::Success();}void Shutdown()noexcept override{}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc&)override{return Core::RuntimeResult::Success();}void UnloadRenderSurface(std::uint64_t)noexcept override{}
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&,const void*,std::size_t,GraphicsRHI::BufferHandle& out)override{out={next++,1};buffers[out.Index()]=1;return Core::RuntimeResult::Success();}
    void DestroyBuffer(GraphicsRHI::BufferHandle handle)noexcept override{if(handle.IsValid())++deleted[handle.Index()];}
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle,const void* data,std::size_t bytes)override{updates.emplace_back(static_cast<const std::uint8_t*>(data),static_cast<const std::uint8_t*>(data)+bytes);return Core::RuntimeResult::Success();}
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc& desc,GraphicsRHI::PipelineHandle& out)override{
        pipeline=desc;if(failPipeline)return GraphicsRHI::ContentFailure(Core::RuntimeResultCode::GraphicsFailure,"Fixture.Pipeline");
        out={next++,1};++pipelines;return Core::RuntimeResult::Success();}
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle handle)noexcept override{if(handle.IsValid())++destroyedPipelines;}
    GraphicsRHI::GraphicsCapabilities Capabilities()const noexcept override{GraphicsRHI::GraphicsCapabilities result;result.indexedDraws=result.texturesRGBA8=result.samplers=result.bindingSets=result.trackedUploads=true;return result;}
    std::uint64_t DeviceEpoch()const noexcept override{return epoch;}
    Core::RuntimeResult CreateBindingLayout(const GraphicsRHI::BindingLayoutDesc& desc,GraphicsRHI::BindingLayoutHandle& out)override{auto valid=GraphicsRHI::ValidateBindingLayout(desc);if(valid)out={next++,1};return valid;}
    Core::RuntimeResult CreateBindingSet(const GraphicsRHI::BindingSetDesc&,GraphicsRHI::BindingSetHandle& out)override{out={next++,1};return Core::RuntimeResult::Success();}
    Core::RuntimeResult CreateSampler(const GraphicsRHI::SamplerDesc&,GraphicsRHI::SamplerHandle& out)override{out={next++,1};return Core::RuntimeResult::Success();}
    Core::RuntimeResult UploadBuffer(const GraphicsRHI::BufferDesc& desc,const void* data,std::size_t bytes,GraphicsRHI::BufferHandle& out,GraphicsRHI::UploadTicket& upload)override{auto result=CreateBuffer(desc,data,bytes,out);upload={1,ticket++};return result;}
    Core::RuntimeResult CreateTexture2D(const GraphicsRHI::Texture2DDesc&,const GraphicsRHI::TextureMipData*,std::size_t,GraphicsRHI::TextureHandle& out,GraphicsRHI::UploadTicket& upload)override{out={next++,1};upload={1,ticket++};return Core::RuntimeResult::Success();}
    Core::RuntimeResult PollUpload(GraphicsRHI::UploadTicket,GraphicsRHI::UploadStatus& out)override{
        ++uploadPolls;out.state=failUploads?GraphicsRHI::UploadState::Failed:holdUploads?GraphicsRHI::UploadState::Pending:GraphicsRHI::UploadState::Completed;
        if(failUploads)out.result=GraphicsRHI::ContentFailure(Core::RuntimeResultCode::GraphicsFailure,"Fixture.Upload");return Core::RuntimeResult::Success();}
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
    RenderCore::ContentPin pins;JET_CHECK(f.renderer.PinFrame(f.scene,pins));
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
JET_TEST("Content observation is read-only unrequested scope qualified and unchanged on invalid input"){
    Fixture f;f.Items(1);const auto content=f.scene.items[0].content;const auto before=f.assets.Stats();
    RenderCore::RenderContentObservation out;JET_CHECK(f.renderer.QueryContent({f.scope,content},out));
    JET_CHECK(out.state==RenderCore::RenderContentState::NotRequested&&f.device.ticket==1&&f.device.uploadPolls==0);
    const auto after=f.assets.Stats();JET_CHECK(before.demands==after.demands&&before.requests==after.requests&&before.scopes==after.scopes);
    out.frame=77;JET_CHECK(!f.renderer.QueryContent({{},content},out)&&out.frame==77);
    f.Render();Asset::AssetScope other;JET_CHECK(f.assets.OpenScope(other));
    JET_CHECK(f.renderer.QueryContent({other,content},out)&&out.state==RenderCore::RenderContentState::NotRequested);JET_CHECK(f.assets.CloseScope(other));
}
JET_TEST("Display Ready requires completed uploads and current compatible surface pipeline"){
    Fixture f;f.Items(1);f.device.holdUploads=true;const auto content=f.scene.items[0].content;
    for(int i=0;i<30;++i){JET_CHECK(f.assets.Pump());JET_CHECK(f.renderer.Render(f.scene,f.frame));}
    RenderCore::RenderContentObservation out;JET_CHECK(f.renderer.QueryContent({f.scope,content},out));
    JET_CHECK(f.device.uploadPolls>0&&f.device.pipelines==0&&out.state==RenderCore::RenderContentState::Loading);
    const auto polls=f.device.uploadPolls;JET_CHECK(f.renderer.QueryContent({f.scope,content},out));JET_CHECK(f.device.uploadPolls==polls);
    f.device.holdUploads=false;f.Render();JET_CHECK(f.renderer.QueryContent({f.scope,content},out));
    JET_CHECK(out.state==RenderCore::RenderContentState::Ready&&out.deviceEpoch==1&&out.surfaceGeneration==1);
    f.renderer.UnloadSurface(1);JET_CHECK(f.renderer.QueryContent({f.scope,content},out));JET_CHECK(out.state==RenderCore::RenderContentState::Unavailable);
    auto surface=Surface();surface.generation=2;JET_CHECK(f.renderer.LoadSurface(surface));f.frame.surfaceGeneration=2;
    JET_CHECK(f.renderer.QueryContent({f.scope,content},out)&&out.state!=RenderCore::RenderContentState::Ready);
    f.Render();JET_CHECK(f.renderer.QueryContent({f.scope,content},out)&&out.state==RenderCore::RenderContentState::Ready&&out.surfaceGeneration==2);
    ++f.device.epoch;JET_CHECK(f.renderer.QueryContent({f.scope,content},out)&&out.state==RenderCore::RenderContentState::Unavailable);
}
JET_TEST("Pipeline and upload failures are per-content observations before renderer early return"){
    for(bool upload:{false,true}){
        Fixture f;f.Items(1);f.device.failUploads=upload;f.device.failPipeline=!upload;bool failed=false;
        for(int i=0;i<30&&!failed;++i){JET_CHECK(f.assets.Pump());failed=!f.renderer.Render(f.scene,f.frame);}
        JET_CHECK(failed);RenderCore::RenderContentObservation out;
        JET_CHECK(f.renderer.QueryContent({f.scope,f.scene.items[0].content},out));
        JET_CHECK(out.state==RenderCore::RenderContentState::Failed&&out.code==Core::RuntimeResultCode::GraphicsFailure);
        JET_CHECK(out.stage==(upload?RenderCore::RenderObservationStage::UploadCompletion:RenderCore::RenderObservationStage::Pipeline));
    }
}
JET_TEST("Observation capacity retains one explicit rejected tuple without query admission"){
    Fixture f;f.Items(65);for(std::size_t i=0;i<f.scene.items.size();++i)f.scene.items[i].content.mesh.bytes[0]=static_cast<std::uint8_t>(i+1);
    auto rejected=f.renderer.Render(f.scene,f.frame);JET_CHECK(!rejected&&rejected.Code()==Core::RuntimeResultCode::CapacityExceeded);
    RenderCore::RenderContentObservation out;JET_CHECK(f.renderer.QueryContent({f.scope,f.scene.items.back().content},out));
    JET_CHECK(out.state==RenderCore::RenderContentState::Failed&&out.code==Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(f.device.ticket==1&&f.device.uploadPolls==0);
}
JET_TEST("Sectioned mesh selection renders sorted DrawIndexed ranges across 130 instances and suppresses incomplete loads") {
    struct IndexedDraw final {
        std::uint32_t indexCount = 0;
        std::uint32_t firstIndex = 0;
        std::int32_t baseVertex = 0;
        std::uint32_t instanceCount = 0;
        GraphicsRHI::PipelineHandle pipeline{};
        GraphicsRHI::BindingSetHandle binding{};
    };
    struct MultiSectionCommands final : GraphicsRHI::ICommandList {
        std::vector<IndexedDraw> draws;
        unsigned clears = 0;
        GraphicsRHI::PipelineHandle currentPipeline{};
        GraphicsRHI::BindingSetHandle currentBinding{};
        void SetRenderTarget(GraphicsRHI::RenderTargetHandle) override {}
        void ClearRenderTarget(GraphicsRHI::RenderTargetHandle, const GraphicsRHI::Color&, GraphicsRHI::RenderTargetHandle) override { ++clears; }
        void BindGraphicsPipeline(GraphicsRHI::PipelineHandle p) override { currentPipeline = p; }
        void BindVertexBuffer(GraphicsRHI::BufferHandle, std::uint32_t, std::uint64_t) override {}
        void BindConstantBuffer(GraphicsRHI::BufferHandle) override { JET_CHECK(false); }
        void Draw(std::uint32_t, std::uint32_t, std::uint32_t) override { JET_CHECK(false); }
        Core::RuntimeResult BindIndexBuffer(GraphicsRHI::BufferHandle, GraphicsRHI::IndexFormat, std::uint64_t) override { return Core::RuntimeResult::Success(); }
        Core::RuntimeResult BindBindingSet(GraphicsRHI::BindingSetHandle b) override { currentBinding = b; return Core::RuntimeResult::Success(); }
        Core::RuntimeResult DrawIndexed(std::uint32_t count, std::uint32_t first, std::int32_t baseVertex, std::uint32_t instances) override {
            draws.push_back({count, first, baseVertex, instances, currentPipeline, currentBinding});
            return Core::RuntimeResult::Success();
        }
    };

    const char* env = std::getenv("JETENGINE_COOKED_FIXTURES");
    const std::string root = env ? env : "DerivedData/CookedFixtures";
    const char* targets[] = {
        "MeshSections/tex_a.jec", "MeshSections/tex_b.jec",
        "MeshSections/mat_a.jec", "MeshSections/mat_b.jec",
        "MeshSections/mat_c.jec", "MeshSections/mat_unused.jec",
        "MeshSections/mesh_valid.jec"
    };
    std::array<std::string, 7> paths{};
    std::array<Asset::CookedFileDesc, 7> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    std::size_t shaderCount = 0;
    std::ifstream idx(root + "/MeshSections/index.txt");
    JET_CHECK(idx.good());
    std::string p, id, k, d;
    unsigned kind = 0;
    std::uint64_t sz = 0;
    while (idx >> p >> kind >> id >> k >> d >> sz) {
        for (std::size_t i = 0; i < 7; ++i) {
            if (p != targets[i]) continue;
            paths[i] = "Cooked/" + p;
            files[i].path = paths[i].c_str();
            JET_CHECK(Asset::TryParseAssetId(id, files[i].payload.id));
            JET_CHECK(Asset::TryParseContentKey(k, files[i].payload.key));
            JET_CHECK(Asset::TryParseContentKey(d, files[i].payload.digest));
            files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
            files[i].payload.byteSize = sz;
            if (kind == 3) {
                std::ifstream f(root + "/" + p, std::ios::binary);
                std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
                Asset::CookedPayloadView view;
                JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, files[i].payload, {}, view));
                Asset::ContentKey sk;
                std::copy_n(bytes.data() + view.chunks[0].offset + 16, 32, sk.bytes.begin());
                bool seen = false;
                for (std::size_t s = 0; s < shaderCount; ++s) {
                    if (shaders[s].key == sk) seen = true;
                }
                if (!seen) {
                    auto& sh = shaders[shaderCount++];
                    sh.key = sk;
                    sh.variant = bytes[view.chunks[0].offset + 8];
                    sh.layoutKey = sh.variant;
                    sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                    sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                }
            }
        }
    }
    Asset::ProjectContentDesc catalog{};
    JET_CHECK(Asset::SetProjectCatalog(files.data(), 7, shaders.data(), shaderCount, catalog));

    Tests::CookedFixtureSource bytes;
    Asset::AssetSessionService assets(&bytes, 81520, &catalog);
    Asset::AssetScope scope{};
    JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

    Device device;
    MultiSectionCommands cmds;
    Renderer::SceneRenderer renderer;
    renderer.SetAssetService(&assets);
    JET_CHECK(renderer.Initialize(device, Surface()));

    RenderCore::GpuSelectionSpec spec{};
    spec.mesh = files[6].payload.id;
    spec.meshKey = files[6].payload.key;
    spec.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
    spec.slotCount = 5;
    spec.usedSlotMask = 0b00111u;
    spec.materials[0] = files[3].payload.id;
    spec.materials[1] = files[2].payload.id;
    spec.materials[2] = files[4].payload.id;

    // Exercise SceneRenderer selection reservation, incomplete suppression, sorted DrawIndexed partition, and >128 batching.
    RenderCore::RenderSelectionId selId{};
    RenderCore::GpuSelectionTicket tk{};
    JET_CHECK(renderer.ReserveSelection(spec, scope, selId, tk));
    JET_CHECK(renderer.CommitSelection(tk));

    RenderCore::RenderScene scene{};
    scene.scope = scope;
    scene.items.resize(131);
    for (std::size_t i = 0; i < 130; ++i) {
        scene.items[i].objectId = i;
        scene.items[i].content = {{}, {}, selId};
        scene.items[i].world = Math::Mat4::translation(Math::Vec3(float(i), 1.0f, 2.0f));
    }
    // Append one None unbind item (must remain nondrawable without rejecting the frame)
    scene.items[130].objectId = 130;
    scene.items[130].content = {};

    // Held upload suppresses whole multi-section component without partial section draws
    device.holdUploads = true;
    for (int pStep = 0; pStep < 10; ++pStep) {
        JET_CHECK(assets.Pump());
        cmds.draws.clear();
        GraphicsRHI::FrameContext heldFrame{1, static_cast<std::uint64_t>(pStep + 1), &cmds, {0, 1}, {}};
        JET_CHECK(renderer.Render(scene, heldFrame));
        JET_CHECK(cmds.draws.empty() && renderer.LastContentStats().rendered == 0);
    }

    // Complete upload renders all 3 sorted sections per batch across 128 + 2 instances
    device.holdUploads = false;
    bool drawn = false;
    for (int pStep = 0; pStep < 30 && !drawn; ++pStep) {
        JET_CHECK(assets.Pump());
        cmds.draws.clear();
        device.updates.clear();
        GraphicsRHI::FrameContext drawFrame{1, static_cast<std::uint64_t>(pStep + 20), &cmds, {0, 1}, {}};
        JET_CHECK(renderer.Render(scene, drawFrame));
        if (renderer.LastContentStats().rendered == 130) drawn = true;
    }
    JET_CHECK(drawn);
    JET_CHECK(cmds.draws.size() == 6); // 3 sections * 2 batches
    // Batch 0: 128 instances across sections [0,3), [3,6), [6,9)
    JET_CHECK(cmds.draws[0].firstIndex == 0 && cmds.draws[0].indexCount == 3 && cmds.draws[0].instanceCount == 128);
    JET_CHECK(cmds.draws[1].firstIndex == 3 && cmds.draws[1].indexCount == 3 && cmds.draws[1].instanceCount == 128);
    JET_CHECK(cmds.draws[2].firstIndex == 6 && cmds.draws[2].indexCount == 3 && cmds.draws[2].instanceCount == 128);
    // Batch 1: 2 instances across sections [0,3), [3,6), [6,9)
    JET_CHECK(cmds.draws[3].firstIndex == 0 && cmds.draws[3].indexCount == 3 && cmds.draws[3].instanceCount == 2);
    JET_CHECK(cmds.draws[4].firstIndex == 3 && cmds.draws[4].indexCount == 3 && cmds.draws[4].instanceCount == 2);
    JET_CHECK(cmds.draws[5].firstIndex == 6 && cmds.draws[5].indexCount == 3 && cmds.draws[5].instanceCount == 2);
    // Distinct pipelines/bindings across textured vs unlit color section
    JET_CHECK(cmds.draws[0].binding != cmds.draws[1].binding);
    JET_CHECK(cmds.draws[0].pipeline != cmds.draws[2].pipeline);
    JET_CHECK(device.updates.size() == 2);
}
