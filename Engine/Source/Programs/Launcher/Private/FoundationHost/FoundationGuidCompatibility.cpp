// The pinned Agility SDK defines three newer D3D12 interface GUIDs in the
// foundation renderer.  Recent Windows SDK dxguid.lib defines them again, so
// the launcher supplies only the older GUIDs the renderer consumes and omits
// dxguid.lib entirely.  Keeping this shim in FoundationHost preserves the
// public engine/foundation boundary and avoids a /FORCE-linked executable.
#include "Common_3/Graphics/ThirdParty/OpenSource/Direct3d12Agility/include/d3d12.h"
#include "Common_3/Graphics/ThirdParty/OpenSource/Direct3d12Agility/include/d3d12sdklayers.h"
#include "Common_3/Graphics/ThirdParty/OpenSource/Direct3d12Agility/include/dxgi1_4.h"
#include <dxgidebug.h>

#define JETENGINE_DEFINE_INTERFACE_GUID(symbol, interfaceType) \
    EXTERN_C const IID symbol = __uuidof(interfaceType)

JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12DebugCommandList, ID3D12DebugCommandList);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12Heap, ID3D12Heap);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12CommandAllocator, ID3D12CommandAllocator);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12Debug, ID3D12Debug);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12StateObject, ID3D12StateObject);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12InfoQueue, ID3D12InfoQueue);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12PipelineState, ID3D12PipelineState);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12CommandSignature, ID3D12CommandSignature);
JETENGINE_DEFINE_INTERFACE_GUID(IID_IDXGIDebug1, IDXGIDebug1);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12Device, ID3D12Device);
JETENGINE_DEFINE_INTERFACE_GUID(IID_IDXGIDevice, IDXGIDevice);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12Resource, ID3D12Resource);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12Fence, ID3D12Fence);
JETENGINE_DEFINE_INTERFACE_GUID(IID_IDXGISwapChain3, IDXGISwapChain3);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12PipelineLibrary, ID3D12PipelineLibrary);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12DescriptorHeap, ID3D12DescriptorHeap);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12RootSignature, ID3D12RootSignature);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12Debug1, ID3D12Debug1);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12CommandQueue, ID3D12CommandQueue);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12Device3, ID3D12Device3);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12GraphicsCommandList1, ID3D12GraphicsCommandList1);
JETENGINE_DEFINE_INTERFACE_GUID(IID_ID3D12GraphicsCommandList4, ID3D12GraphicsCommandList4);

EXTERN_C const GUID DXGI_DEBUG_ALL = {
    0xe48ae283, 0xda80, 0x490b, {0x87, 0xe6, 0x43, 0xe9, 0xa9, 0xcf, 0xda, 0x08}};

#undef JETENGINE_DEFINE_INTERFACE_GUID
