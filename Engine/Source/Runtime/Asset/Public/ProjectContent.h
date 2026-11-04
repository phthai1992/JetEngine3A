#pragma once
#include "IAssetByteSource.h"
#include <array>
#include <memory>

namespace JetEngine::Asset {
struct CookedFileDesc final {const char* path=nullptr;CookedPayloadDesc payload;};
struct CookedShaderVariant final {
    ContentKey key{};std::uint64_t layoutKey=0;std::uint32_t layoutVersion=1,variant=0;
    const char* vertex=nullptr;const char* fragment=nullptr;
};
template<class T> struct CatalogView final {
    const T* data=nullptr;std::size_t count=0;
    const T* begin()const noexcept{return data;}const T* end()const noexcept{return data?data+count:data;}
    std::size_t size()const noexcept{return count;}const T& operator[](std::size_t i)const noexcept{return data[i];}
};
// Root-owned immutable counted storage is borrowed until all sessions drain.
// Existing authored three-file initializers remain a mesh/texture/material bridge.
struct ProjectContentDesc final {
    std::array<CookedFileDesc,3> files;std::array<CookedShaderVariant,2> shaders{};std::uint32_t shaderCount=0;
    CatalogView<CookedFileDesc> countedFiles{};CatalogView<CookedShaderVariant> countedShaders{};bool counted=false;
    CatalogView<CookedFileDesc> Files()const noexcept{return counted?countedFiles:CatalogView<CookedFileDesc>{files.data(),files.size()};}
    CatalogView<CookedShaderVariant> Shaders()const noexcept{return counted?countedShaders:CatalogView<CookedShaderVariant>{shaders.data(),shaderCount};}
    bool ValidCatalog()const noexcept{auto f=Files();auto s=Shaders();return f.size()<=64&&s.size()<=2&&(!f.size()||f.data)&&(!s.size()||s.data);}
};
inline Core::RuntimeResult SetProjectCatalog(const CookedFileDesc* files,std::size_t count,const CookedShaderVariant* shaders,std::size_t shaderCount,ProjectContentDesc& out)noexcept{
    if(count>64||shaderCount>2||(count&&!files)||(shaderCount&&!shaders))return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,"Asset.Catalog","Invalid counted catalog.",Core::RuntimeResultSeverity::Recoverable);
    auto next=out;next.counted=true;next.countedFiles={files,count};next.countedShaders={shaders,shaderCount};out=next;return Core::RuntimeResult::Success();
}
struct ProjectContentLimits final {
    CookedValidationLimits validation;
    std::uint64_t maxCpuBytes=240ULL*1024*1024;
    std::uint32_t readChunkBytes=1024*1024;
};
struct ProjectContentStats final {std::uint64_t currentBytes=0,peakBytes=0,blockingMicroseconds=0;};
class ProjectContentLoader;
class LoadedCookedPayload final {
public:
    LoadedCookedPayload();~LoadedCookedPayload();
    LoadedCookedPayload(LoadedCookedPayload&&) noexcept;
    LoadedCookedPayload& operator=(LoadedCookedPayload&&) noexcept;
    LoadedCookedPayload(const LoadedCookedPayload&)=delete;
    LoadedCookedPayload& operator=(const LoadedCookedPayload&)=delete;
    [[nodiscard]] const CookedPayloadView& View() const noexcept;
private:
    friend class ProjectContentLoader;
    struct Storage;std::unique_ptr<Storage> storage_;
};
struct LoadedProjectContent final {std::array<LoadedCookedPayload,64> payloads;std::uint32_t count=0;};
// Exact typed-loader groundwork before extraction of a registry/cache/service.
// Blocking cost is explicit. Owner thread; loaded payloads must precede loader
// destruction. EngineRuntime guarantees this by destroying game state first.
class ProjectContentLoader final {
public:
    ProjectContentLoader(IAssetByteSource&,std::uint64_t session,ProjectContentLimits);
    ~ProjectContentLoader();
    [[nodiscard]] Core::RuntimeResult LoadProject(const ProjectContentDesc&,LoadedProjectContent& output);
    [[nodiscard]] ProjectContentStats Stats() const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
    Core::RuntimeResult Load(const CookedFileDesc&,LoadedCookedPayload&);
};
}
