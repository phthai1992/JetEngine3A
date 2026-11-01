#include "TestFramework.h"
#include "ForgeResourceRegistry.h"
#include "GpuUseTracker.h"
#include "GraphicsContent.h"
#include "UploadMemoryBlock.h"
using namespace JetEngine;
using namespace JetEngine::ForgeBackend::Private;
namespace {
GpuUseLimits Small(){GpuUseLimits cfg;cfg.allocationBytes=100;cfg.retirementBytes=80;cfg.resources=8;return cfg;}
GraphicsRHI::BufferHandle BufferIn(ForgeResourceRegistry& registry,std::uint64_t bytes=40){
    GpuUseId use;JET_CHECK(registry.Reserve(bytes,use));
    return registry.AddBuffer(reinterpret_cast<Buffer*>(0x10),use);
}
}
JET_TEST("Registry invalidates CPU access immediately while recorded native use survives until discard"){
    ForgeResourceRegistry registry(101,Small());const auto buffer=BufferIn(registry);
    JET_CHECK(buffer.DeviceEpoch()==101);JET_CHECK(registry.Usage().BeginRecording());JET_CHECK(registry.RecordUse(buffer));
    JET_CHECK(registry.Invalidate(buffer));JET_CHECK(registry.Resolve(buffer)==nullptr);
    ForgeResourceRegistry::RemovedBuffer removed;JET_CHECK(!registry.TakeRetiredBuffer(removed));
    registry.Usage().DiscardRecording();JET_CHECK(registry.TakeRetiredBuffer(removed));
    JET_CHECK(removed.frames[0]==reinterpret_cast<Buffer*>(0x10)&&registry.Usage().Stats().allocatedBytes==0);
    JET_CHECK(!registry.TakeRetiredBuffer(removed));
}
JET_TEST("Registry delays pipeline and shader release until matching completion is observed"){
    ForgeResourceRegistry registry(102,Small());auto pipeline=registry.AddPipeline(reinterpret_cast<Pipeline*>(0x20),reinterpret_cast<Shader*>(0x30));
    JET_CHECK(registry.Usage().BeginRecording());JET_CHECK(registry.RecordUse(pipeline));std::uint64_t serial=0;
    JET_CHECK(registry.Usage().SubmitConfirmed(serial));JET_CHECK(registry.Invalidate(pipeline));
    ForgeResourceRegistry::RemovedPipeline removed;JET_CHECK(!registry.TakeRetiredPipeline(removed));
    JET_CHECK(registry.Usage().ObserveCompletion(serial));JET_CHECK(registry.TakeRetiredPipeline(removed));
    JET_CHECK(removed.pipeline==reinterpret_cast<Pipeline*>(0x20)&&removed.shader==reinterpret_cast<Shader*>(0x30));
}
JET_TEST("Registry rejects foreign epochs and stale generations after native reclamation"){
    ForgeResourceRegistry first(103,Small()),second(104,Small());auto a=BufferIn(first),b=BufferIn(second);
    JET_CHECK(a.Index()==b.Index()&&a.Generation()==b.Generation()&&a!=b);
    JET_CHECK(!first.Resolve(b)&&!second.Resolve(a));
    JET_CHECK(first.Invalidate(a));ForgeResourceRegistry::RemovedBuffer removed;JET_CHECK(first.TakeRetiredBuffer(removed));
    const auto fresh=BufferIn(first);JET_CHECK(fresh!=a&&!first.Resolve(a)&&first.Resolve(fresh));
}
JET_TEST("Registry keeps ambiguous submitted ownership until explicit native failure teardown"){
    ForgeResourceRegistry registry(105,Small());auto buffer=BufferIn(registry);
    JET_CHECK(registry.Usage().BeginRecording());JET_CHECK(registry.RecordUse(buffer));registry.Usage().SubmissionFailed();
    JET_CHECK(registry.Resolve(buffer)==nullptr);ForgeResourceRegistry::RemovedBuffer removed;
    JET_CHECK(!registry.TakeRetiredBuffer(removed)&&registry.Usage().LastSubmittedSerial()==0);
    registry.Usage().ConfirmDeviceLostForTeardown();JET_CHECK(registry.TakeRetiredBuffer(removed));
    JET_CHECK(registry.Usage().CompletedSerial()==0);
}
JET_TEST("Binding layouts reject duplicate entries invalid stages and unsupported arrays"){
    using namespace GraphicsRHI;BindingDesc bindings[2]{};
    BindingLayoutDesc layout{1,1,bindings,1};JET_CHECK(ValidateBindingLayout(layout));
    layout.bindingCount=2;JET_CHECK(ValidateBindingLayout(layout).Code()==Core::RuntimeResultCode::InvalidArgument);
    bindings[1].binding=1;JET_CHECK(ValidateBindingLayout(layout));
    bindings[1].count=2;JET_CHECK(ValidateBindingLayout(layout).Code()==Core::RuntimeResultCode::Unsupported);
    bindings[1].count=1;bindings[1].stages=ShaderStages::None;JET_CHECK(!ValidateBindingLayout(layout));
}
JET_TEST("Binding values reject foreign resources missing entries duplicate slots and wrong kinds"){
    using namespace GraphicsRHI;
    BindingDesc bindings[]={{1,0,1,BindingKind::UniformBuffer,ShaderStages::Vertex},{2,0,1,BindingKind::SampledTexture2D,ShaderStages::Fragment}};
    BindingLayoutDesc layout{1,1,bindings,2};BindingValue values[2]{};
    values[0].group=1;values[0].buffer={1,1,401};values[1].group=2;values[1].kind=BindingKind::SampledTexture2D;values[1].texture={2,1,401};
    BindingSetDesc set{{0,1,401},values,2};JET_CHECK(ValidateBindingValues(layout,set));
    values[1].texture={2,1,402};JET_CHECK(!ValidateBindingValues(layout,set));
    values[1].texture={2,1,401};values[1].kind=BindingKind::Sampler;JET_CHECK(!ValidateBindingValues(layout,set));
    values[1]=values[0];JET_CHECK(!ValidateBindingValues(layout,set));
    set.valueCount=1;JET_CHECK(!ValidateBindingValues(layout,set));
}
JET_TEST("Generated shader interfaces match declaration order independently and reject ABI mismatch"){
    using namespace GraphicsRHI;
    BindingDesc bindings[]={{1,0,1,BindingKind::UniformBuffer,ShaderStages::Vertex},{2,0,1,BindingKind::SampledTexture2D,ShaderStages::Fragment}};
    BindingDesc reversed[]={bindings[1],bindings[0]};
    BindingLayoutDesc layout{2,1,bindings,2},shader{2,1,reversed,2};JET_CHECK(ValidateShaderLayoutCompatibility(layout,shader));
    reversed[0].stages=ShaderStages::Vertex;JET_CHECK(ValidateShaderLayoutCompatibility(layout,shader).Code()==Core::RuntimeResultCode::DataInvalid);
    reversed[0]=bindings[1];shader.key=3;JET_CHECK(!ValidateShaderLayoutCompatibility(layout,shader));
    shader.key=2;shader.version=2;JET_CHECK(ValidateShaderLayoutCompatibility(layout,shader).Code()==Core::RuntimeResultCode::Unsupported);
}
JET_TEST("Typed native registry refuses kind confusion and keeps uploading resources unavailable for draw"){
    ForgeResourceRegistry registry(501,Small());GpuUseId use;JET_CHECK(registry.Reserve(40,use));
    auto texture=registry.AddTexture(reinterpret_cast<Texture*>(0x40),use,true);
    JET_CHECK(texture.IsValid()&&registry.Resolve(texture));JET_CHECK(!registry.Usage().IsResident(use));
    JET_CHECK(registry.Usage().BeginRecording());JET_CHECK(!registry.RecordUse(texture));registry.Usage().DiscardRecording();
    const GraphicsRHI::SamplerHandle wrong{texture.Index(),texture.Generation(),texture.DeviceEpoch()};JET_CHECK(registry.Resolve(wrong)==nullptr);
    JET_CHECK(registry.Invalidate(texture));ForgeResourceRegistry::RemovedOpaque removed;JET_CHECK(registry.TakeRetiredOpaque(removed));
    JET_CHECK(removed.kind==NativeOpaqueKind::Texture&&removed.value==reinterpret_cast<Texture*>(0x40));
}
JET_TEST("Native pipeline layout data survives CPU invalidation until its owning pipeline is reclaimed"){
    ForgeResourceRegistry registry(502,Small());GpuUseId layoutUse,pipelineUse;
    JET_CHECK(registry.Reserve(0,layoutUse));auto layout=registry.AddLayout(reinterpret_cast<NativeBindingLayout*>(0x50),layoutUse);
    JET_CHECK(registry.Reserve(0,pipelineUse));auto pipeline=registry.AddPipeline(reinterpret_cast<Pipeline*>(0x20),reinterpret_cast<Shader*>(0x30),pipelineUse,layoutUse);
    JET_CHECK(registry.Invalidate(layout)&&registry.Resolve(layout)==nullptr&&registry.RetainedLayout(layoutUse));
    ForgeResourceRegistry::RemovedOpaque removed;JET_CHECK(!registry.TakeRetiredOpaque(removed));
    JET_CHECK(registry.Invalidate(pipeline));ForgeResourceRegistry::RemovedPipeline retired;JET_CHECK(registry.TakeRetiredPipeline(retired));
    JET_CHECK(registry.Usage().ReleaseNativeOwner(retired.layout));JET_CHECK(registry.TakeRetiredOpaque(removed));
}
JET_TEST("CPU upload copy storage reserves native pages before allocation and releases its exact reservation"){
    UploadMemoryBlock block;const auto size=UploadMemoryBlock::Reservation(17);
    JET_CHECK(size>=17&&UploadMemoryBlock::Reservation(0)==0&&UploadMemoryBlock::Reservation(UINT64_MAX)==0);
    JET_CHECK(block.Allocate(size)&&block.ReservedBytes()==size&&block.Data());
    block.Data()[0]=42;JET_CHECK(!block.Allocate(size)&&block.Data()[0]==42);
    block.Reset();JET_CHECK(!block.Data()&&block.ReservedBytes()==0);
}
