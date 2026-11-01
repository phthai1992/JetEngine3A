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
struct ProjectContentDesc final {std::array<CookedFileDesc,3> files;std::array<CookedShaderVariant,2> shaders{};std::uint32_t shaderCount=0;}; // mesh, texture, material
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
struct LoadedProjectContent final {std::array<LoadedCookedPayload,3> payloads;};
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
