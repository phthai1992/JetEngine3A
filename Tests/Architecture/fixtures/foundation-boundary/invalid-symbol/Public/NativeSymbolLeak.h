#pragma once

struct ID3D12Device;
struct NativeSymbolLeak final { ID3D12Device* device = nullptr; };
