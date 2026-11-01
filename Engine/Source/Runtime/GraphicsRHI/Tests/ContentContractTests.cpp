#include "TestFramework.h"
#include "GraphicsContent.h"
#include "NullGraphicsDevice.h"
namespace {
using namespace JetEngine;
JET_TEST("EO1 appends generic codes without changing historical values") {
    using Code=Core::RuntimeResultCode;
    static_assert(static_cast<int>(Code::Success)==0 && static_cast<int>(Code::InjectedFailure)==8);
    static_assert(static_cast<int>(Code::Unsupported)==9 && static_cast<int>(Code::CapacityExceeded)==14);
    for(auto code:{Code::Unsupported,Code::Cancelled,Code::NotFound,Code::IoFailure,Code::DataInvalid,Code::CapacityExceeded}){
        const auto result=Core::RuntimeResult::Failure(code,"Owner.Operation","Rejected",Core::RuntimeResultSeverity::Recoverable);
        JET_CHECK(!result);JET_CHECK(result.Code()==code);JET_CHECK(result.Severity()==Core::RuntimeResultSeverity::Recoverable);
    }
}
JET_TEST("RHI rejects invalid and duplicate bindings without creating a layout") {
    Tests::NullGraphicsDevice device;
    GraphicsRHI::BindingDesc bindings[2]{};
    GraphicsRHI::BindingLayoutDesc desc{1,1,bindings,2};
    GraphicsRHI::BindingLayoutHandle output{7,9};
    JET_CHECK(device.CreateBindingLayout(desc,output).Code()==Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK((output==GraphicsRHI::BindingLayoutHandle{7,9}));
    bindings[1].binding=1;bindings[1].stages=GraphicsRHI::ShaderStages::None;
    JET_CHECK(!GraphicsRHI::ValidateBindingLayout(desc));
    bindings[1].stages=GraphicsRHI::ShaderStages::Fragment;bindings[1].count=2;
    JET_CHECK(GraphicsRHI::ValidateBindingLayout(desc).Code()==Core::RuntimeResultCode::Unsupported);
}
JET_TEST("Unimplemented RHI content returns typed Unsupported and unchanged outputs") {
    Tests::NullGraphicsDevice device;
    GraphicsRHI::TextureHandle texture{3,5};GraphicsRHI::UploadTicket ticket{11,13};
    const auto result=device.CreateTexture2D({},nullptr,0,texture,ticket);
    JET_CHECK(result.Code()==Core::RuntimeResultCode::Unsupported);
    JET_CHECK(result.Severity()==Core::RuntimeResultSeverity::Recoverable);
    JET_CHECK((texture==GraphicsRHI::TextureHandle{3,5}));JET_CHECK(ticket.deviceEpoch==11 && ticket.serial==13);
    GraphicsRHI::BindingDesc binding{};GraphicsRHI::BindingLayoutDesc desc{1,1,&binding,1};
    GraphicsRHI::BindingLayoutHandle layout{2,4};
    JET_CHECK(device.CreateBindingLayout(desc,layout).Code()==Core::RuntimeResultCode::Unsupported);
    JET_CHECK((layout==GraphicsRHI::BindingLayoutHandle{2,4}));
    JET_CHECK(!device.Capabilities().trackedUploads);JET_CHECK(device.DeviceEpoch()==0);
}
JET_TEST("Legacy stand-ins cannot silently create unsupported index buffers") {
    Tests::NullGraphicsDevice device;
    const std::uint16_t indices[]={0,1,2};
    GraphicsRHI::BufferDesc desc{sizeof(indices),2,GraphicsRHI::BufferUsage::Index,GraphicsRHI::MemoryUsage::GpuOnly};
    GraphicsRHI::BufferHandle output{7,11};
    JET_CHECK(device.CreateBuffer(desc,indices,sizeof(indices),output).Code()==Core::RuntimeResultCode::Unsupported);
    JET_CHECK((output==GraphicsRHI::BufferHandle{7,11}));
}
}
