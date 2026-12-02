#include "TestFramework.h"
#include "FilamentRenderBackend.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <vector>

using namespace JetEngine;

namespace {

struct TestVertex final {
    float pos[3];
    float normal[3];
    float uv[2];
};
static_assert(sizeof(TestVertex) == 32);

RenderBackend::MeshUploadDesc MakeTriangleDesc(const std::array<TestVertex, 3>& verts,
                                               const std::array<std::uint16_t, 3>& indices,
                                               const RenderBackend::MeshSectionRange& section) {
    RenderBackend::MeshUploadDesc desc{};
    desc.vertexData = verts.data();
    desc.vertexBytes = verts.size() * sizeof(TestVertex);
    desc.vertexStride = sizeof(TestVertex);
    desc.vertexCount = static_cast<std::uint32_t>(verts.size());
    desc.indexData = indices.data();
    desc.indexBytes = indices.size() * sizeof(std::uint16_t);
    desc.indexStride = sizeof(std::uint16_t);
    desc.indexCount = static_cast<std::uint32_t>(indices.size());
    desc.sections = &section;
    desc.sectionCount = 1;
    desc.boundsMin = {-1.0F, -1.0F, 0.0F};
    desc.boundsMax = {1.0F, 1.0F, 0.0F};
    return desc;
}

} // namespace

JET_TEST(
    "FilamentResourceManager handles async mesh/texture uploads, cancellation, epoch checks, and budget ledger") {
    auto backend = FilamentBackend::CreateFilamentRenderBackend(7, true);
    JET_CHECK(backend->Device().Initialize());

    RenderBackend::RenderSurfaceDesc surf{};
    surf.width = 320;
    surf.height = 240;
    surf.generation = 1;
    JET_CHECK(backend->Device().LoadRenderSurface(surf));

    const std::array<TestVertex, 3> verts{{
        {{-1.0F, -1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {0.0F, 0.0F}},
        {{1.0F, -1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 0.0F}},
        {{0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {0.5F, 1.0F}},
    }};
    const std::array<std::uint16_t, 3> indices{0, 1, 2};
    const RenderBackend::MeshSectionRange section{0, 3, 0};
    const auto meshDesc = MakeTriangleDesc(verts, indices, section);

    RenderBackend::MeshHandle mesh{};
    RenderBackend::UploadTicket meshTicket{};
    JET_CHECK(backend->Resources().CreateMeshAsync(meshDesc, mesh, meshTicket));
    JET_CHECK(mesh.IsValid() && mesh.DeviceEpoch() == 7);
    JET_CHECK(meshTicket.IsValid() && meshTicket.deviceEpoch == 7);

    // Wrong epoch ticket must fail PollUpload.
    RenderBackend::UploadStatus wrongStatus{};
    JET_CHECK(!backend->Uploads().PollUpload({99, meshTicket.serial}, wrongStatus));

    // Poll until upload completes (flush in NOOP completes staging callbacks).
    RenderBackend::UploadStatus meshStatus{};
    for (int i = 0; i < 16; ++i) {
        JET_CHECK(backend->Uploads().PollUpload(meshTicket, meshStatus));
        if (meshStatus.state == RenderBackend::UploadState::Completed)
            break;
        JET_CHECK(backend->Device().WaitIdle());
    }
    JET_CHECK(meshStatus.state == RenderBackend::UploadState::Completed);
    JET_CHECK(backend->Uploads().ReleaseUpload(meshTicket));

    // Create RGBA8 2D texture and verify upload completion.
    const std::array<std::uint8_t, 16> pixels{255, 0, 0,   255, 0,   255, 0,   255,
                                              0,   0, 255, 255, 255, 255, 255, 255};
    const RenderBackend::TextureMipData mip{pixels.data(), pixels.size(), 8};
    RenderBackend::Texture2DDesc texDesc{};
    texDesc.width = 2;
    texDesc.height = 2;
    texDesc.mipCount = 1;
    texDesc.srgb = true;
    texDesc.mips = &mip;

    RenderBackend::TextureHandle tex{};
    RenderBackend::UploadTicket texTicket{};
    JET_CHECK(backend->Resources().CreateTexture2DAsync(texDesc, tex, texTicket));
    JET_CHECK(tex.IsValid() && texTicket.IsValid());

    RenderBackend::UploadStatus texStatus{};
    for (int i = 0; i < 16; ++i) {
        JET_CHECK(backend->Uploads().PollUpload(texTicket, texStatus));
        if (texStatus.state == RenderBackend::UploadState::Completed)
            break;
        JET_CHECK(backend->Device().WaitIdle());
    }
    JET_CHECK(texStatus.state == RenderBackend::UploadState::Completed);
    JET_CHECK(backend->Uploads().ReleaseUpload(texTicket));

    // Budget ledger invariant: residentBytes > 0, retiringBytes <= allocatedBytes.
    RenderBackend::RenderResourceStats stats{};
    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    const std::uint64_t expectedBytes = meshDesc.vertexBytes + meshDesc.indexBytes + pixels.size();
    JET_CHECK(stats.residentBytes == expectedBytes);
    JET_CHECK(stats.allocatedBytes == expectedBytes);
    JET_CHECK(stats.retiringBytes == 0);

    // Invalid .filamat bytes must reject cleanly without leaking slots.
    const std::array<std::uint8_t, 4> garbage{1, 2, 3, 4};
    RenderBackend::MaterialTemplateHandle badTmpl{};
    JET_CHECK(
        !backend->Resources().CreateMaterialTemplate(garbage.data(), garbage.size(), badTmpl));
    JET_CHECK(!badTmpl.IsValid());

    // Destroy mesh and texture, then drain via WaitIdle -> allocatedBytes returns to 0.
    backend->Resources().DestroyMesh(mesh);
    backend->Resources().DestroyTexture2D(tex);
    JET_CHECK(backend->Device().WaitIdle());

    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.retiringBytes <= stats.allocatedBytes);
    JET_CHECK(stats.allocatedBytes == 0 && stats.retiringBytes == 0);
    JET_CHECK(stats.peakAllocatedBytes >= expectedBytes);

    // Cancellation safety on a fresh upload ticket.
    RenderBackend::MeshHandle cancelMesh{};
    RenderBackend::UploadTicket cancelTicket{};
    JET_CHECK(backend->Resources().CreateMeshAsync(meshDesc, cancelMesh, cancelTicket));
    JET_CHECK(backend->Uploads().CancelUpload(cancelTicket));
    JET_CHECK(backend->Device().WaitIdle());
    RenderBackend::UploadStatus cancelStatus{};
    JET_CHECK(backend->Uploads().PollUpload(cancelTicket, cancelStatus));
    JET_CHECK(cancelStatus.state == RenderBackend::UploadState::Cancelled);
    JET_CHECK(backend->Uploads().ReleaseUpload(cancelTicket));
    backend->Resources().DestroyMesh(cancelMesh);
    JET_CHECK(backend->Device().WaitIdle());

    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}

JET_TEST(
    "FilamentResourceManager handles pending-upload destroy, early ReleaseUpload, template-before-instance retirement, and active-resource Shutdown") {
    auto backend = FilamentBackend::CreateFilamentRenderBackend(19, true);
    JET_CHECK(backend->Device().Initialize());

    RenderBackend::RenderSurfaceDesc surf{};
    surf.width = 320;
    surf.height = 240;
    surf.generation = 1;
    JET_CHECK(backend->Device().LoadRenderSurface(surf));

    const std::array<TestVertex, 3> verts{{
        {{-1.0F, -1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {0.0F, 0.0F}},
        {{1.0F, -1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 0.0F}},
        {{0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {0.5F, 1.0F}},
    }};
    const std::array<std::uint16_t, 3> indices{0, 1, 2};
    const RenderBackend::MeshSectionRange section{0, 3, 0};
    const auto meshDesc = MakeTriangleDesc(verts, indices, section);

    // 1. Destroy mesh while upload is pending and release ticket immediately.
    RenderBackend::MeshHandle pendingMesh{};
    RenderBackend::UploadTicket pendingTicket{};
    JET_CHECK(backend->Resources().CreateMeshAsync(meshDesc, pendingMesh, pendingTicket));
    backend->Resources().DestroyMesh(pendingMesh);
    JET_CHECK(backend->Uploads().ReleaseUpload(pendingTicket));
    JET_CHECK(backend->Device().WaitIdle());

    RenderBackend::RenderResourceStats stats{};
    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.retiringBytes <= stats.allocatedBytes);
    JET_CHECK(stats.allocatedBytes == 0 && stats.retiringBytes == 0);
    JET_CHECK(stats.cpuUploadCopyBytes == 0);

    // 2. If UnlitColor.filamat is available, destroy MaterialTemplate before MaterialInstance
    //    in the same retirement epoch and also leave resources active at Shutdown.
    std::vector<std::uint8_t> filamatBytes;
    for (const auto& candidate : {
             std::string("Intermediate/Windows/CompiledMaterials/UnlitColor.filamat"),
             std::string("../../../Intermediate/Windows/CompiledMaterials/UnlitColor.filamat"),
             std::string("../../../../Intermediate/Windows/CompiledMaterials/UnlitColor.filamat"),
         }) {
        std::ifstream in(candidate, std::ios::binary);
        if (in) {
            filamatBytes.assign(std::istreambuf_iterator<char>(in), {});
            break;
        }
    }
    if (!filamatBytes.empty()) {
        RenderBackend::MaterialTemplateHandle tmpl{};
        JET_CHECK(backend->Resources().CreateMaterialTemplate(filamatBytes.data(),
                                                              filamatBytes.size(), tmpl));
        RenderBackend::MaterialInstanceHandle inst{};
        JET_CHECK(backend->Resources().CreateMaterialInstance(tmpl, nullptr, 0, inst));

        // Destroy template before instance in the same epoch.
        backend->Resources().DestroyMaterialTemplate(tmpl);
        backend->Resources().DestroyMaterialInstance(inst);
        JET_CHECK(backend->Device().WaitIdle());
        JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
        JET_CHECK(stats.allocatedBytes == 0 && stats.retiringBytes == 0);

        // Leave active mesh + template + live instance + pending-retired instance at Shutdown
        // (regression check: retired MaterialInstance must be destroyed before live MaterialTemplate).
        RenderBackend::MeshHandle activeMesh{};
        RenderBackend::UploadTicket activeTicket{};
        JET_CHECK(backend->Resources().CreateMeshAsync(meshDesc, activeMesh, activeTicket));
        JET_CHECK(backend->Resources().CreateMaterialTemplate(filamatBytes.data(),
                                                              filamatBytes.size(), tmpl));
        JET_CHECK(backend->Resources().CreateMaterialInstance(tmpl, nullptr, 0, inst));
        RenderBackend::MaterialInstanceHandle retiredInst{};
        JET_CHECK(backend->Resources().CreateMaterialInstance(tmpl, nullptr, 0, retiredInst));
        backend->Resources().DestroyMaterialInstance(retiredInst);
    }

    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}

JET_TEST(
    "FilamentResourceManager 48B TANGENTS mesh, 1x1 PBR fallbacks, and Multi-Frame Upload Scheduler") {
    auto backend = FilamentBackend::CreateFilamentRenderBackend(23, true);
    JET_CHECK(backend != nullptr);
    JET_CHECK(backend->Device().Initialize());

    RenderBackend::RenderSurfaceDesc surf{};
    surf.width = 320;
    surf.height = 240;
    surf.generation = 1;
    JET_CHECK(backend->Device().LoadRenderSurface(surf));

    auto advanceFrame = [&](std::uint64_t frameNumber) {
        RenderBackend::RenderFrameView view{};
        view.viewportWidth = surf.width;
        view.viewportHeight = surf.height;
        view.surfaceGeneration = surf.generation;
        view.frameNumber = frameNumber;
        view.deviceEpoch = backend->Resources().DeviceEpoch();
        std::uint64_t serial = 0;
        const auto submit = backend->Submitter().SubmitScene(
            RenderBackend::RenderSceneSubmission{view, nullptr, 0, nullptr, 0}, serial);
        JET_CHECK(submit.status == RenderBackend::SubmitStatus::Submitted);
    };

    // 1. 48B PBR vertex upload -> compact 28B GPU vertex with TANGENTS quaternion
    struct TestPbrVertex final {
        float pos[3];
        float normal[3];
        float tangent[4];
        float uv[2];
    };
    static_assert(sizeof(TestPbrVertex) == 48);
    const std::array<TestPbrVertex, 3> pbrVerts{{
        {{-1.0F, -1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 0.0F, 0.0F, 1.0F}, {0.0F, 0.0F}},
        {{1.0F, -1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 0.0F, 0.0F, 1.0F}, {1.0F, 0.0F}},
        {{0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 0.0F, 0.0F, -1.0F}, {0.5F, 1.0F}},
    }};
    const std::array<std::uint16_t, 3> indices{0, 1, 2};
    const RenderBackend::MeshSectionRange section{0, 3, 0};
    RenderBackend::MeshUploadDesc pbrMeshDesc{};
    pbrMeshDesc.vertexData = pbrVerts.data();
    pbrMeshDesc.vertexBytes = sizeof(pbrVerts);
    pbrMeshDesc.vertexStride = 48;
    pbrMeshDesc.vertexCount = 3;
    pbrMeshDesc.indexData = indices.data();
    pbrMeshDesc.indexBytes = sizeof(indices);
    pbrMeshDesc.indexStride = 2;
    pbrMeshDesc.indexCount = 3;
    pbrMeshDesc.sections = &section;
    pbrMeshDesc.sectionCount = 1;
    pbrMeshDesc.boundsMin = {-1.0F, -1.0F, 0.0F};
    pbrMeshDesc.boundsMax = {1.0F, 1.0F, 0.0F};
    JET_CHECK(pbrMeshDesc.IsValid());

    RenderBackend::MeshHandle pbrMesh{};
    RenderBackend::UploadTicket pbrTicket{};
    JET_CHECK(backend->Resources().CreateMeshAsync(pbrMeshDesc, pbrMesh, pbrTicket));
    JET_CHECK(pbrMesh.IsValid() && pbrTicket.IsValid());
    RenderBackend::UploadStatus meshStatus{};
    for (int i = 0; i < 16; ++i) {
        JET_CHECK(backend->Uploads().PollUpload(pbrTicket, meshStatus));
        if (meshStatus.state == RenderBackend::UploadState::Completed)
            break;
        JET_CHECK(backend->Device().WaitIdle());
    }
    JET_CHECK(meshStatus.state == RenderBackend::UploadState::Completed);
    JET_CHECK(backend->Uploads().ReleaseUpload(pbrTicket));

    RenderBackend::RenderResourceStats stats{};
    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    // 3 vertices * 28B packed GPU vertex + 6B indices = 90B
    JET_CHECK(stats.residentBytes == 3 * 28 + 6);
    backend->Resources().DestroyMesh(pbrMesh);
    JET_CHECK(backend->Device().WaitIdle());

    // 2. Multi-Frame Upload Scheduler: 2048x2048 RGBA8 texture (16 MiB) > 8 MiB/frame budget
    //    Must split across >= 2 frames and never exceed 8 MiB/frame.
    constexpr std::uint64_t kPerFrameCap = 8ULL * 1024 * 1024;
    std::vector<std::uint8_t> bigPixels(2048u * 2048u * 4u, 0xCC); // 16 MiB
    RenderBackend::TextureMipData bigMip{bigPixels.data(), bigPixels.size(), 2048u * 4u};
    RenderBackend::Texture2DDesc bigTexDesc{};
    bigTexDesc.width = 2048;
    bigTexDesc.height = 2048;
    bigTexDesc.mipCount = 1;
    bigTexDesc.srgb = true;
    bigTexDesc.mips = &bigMip;

    std::uint64_t frameIdx = 1;
    advanceFrame(frameIdx++);

    RenderBackend::TextureHandle bigTex{};
    RenderBackend::UploadTicket bigTicket{};
    JET_CHECK(backend->Resources().CreateTexture2DAsync(bigTexDesc, bigTex, bigTicket));
    JET_CHECK(bigTex.IsValid() && bigTicket.IsValid());

    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.uploadBytesThisFrame <= kPerFrameCap);
    JET_CHECK(stats.allocatedBytes == bigPixels.size()); // Full GPU bytes reserved atomically

    RenderBackend::UploadStatus bigStatus{};
    JET_CHECK(backend->Uploads().PollUpload(bigTicket, bigStatus));
    JET_CHECK(bigStatus.state == RenderBackend::UploadState::Pending);

    // Advance frames until complete (each frame resets uploadBytesThisFrame_ and pumps FIFO)
    for (int step = 0; step < 8 && bigStatus.state == RenderBackend::UploadState::Pending; ++step) {
        advanceFrame(frameIdx++);
        JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
        JET_CHECK(stats.uploadBytesThisFrame <= kPerFrameCap);
        JET_CHECK(backend->Device().WaitIdle());
        JET_CHECK(backend->Uploads().PollUpload(bigTicket, bigStatus));
    }
    JET_CHECK(bigStatus.state == RenderBackend::UploadState::Completed);
    JET_CHECK(backend->Uploads().ReleaseUpload(bigTicket));
    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.residentBytes == bigPixels.size());
    JET_CHECK(stats.cpuUploadCopyBytes == 0);

    // 3. CapacityExceeded atomic rollback: 16384x8192 RGBA8 (512 MiB) > 256 MiB GPU pool
    const std::array<std::uint8_t, 4> dummyPixel{0, 0, 0, 255};
    RenderBackend::TextureMipData hugeMip{dummyPixel.data(), 16384ULL * 8192ULL * 4ULL,
                                          16384u * 4u};
    RenderBackend::Texture2DDesc hugeTexDesc{};
    hugeTexDesc.width = 16384;
    hugeTexDesc.height = 8192;
    hugeTexDesc.mipCount = 1;
    hugeTexDesc.srgb = false;
    hugeTexDesc.mips = &hugeMip;

    const std::uint64_t allocBefore = stats.allocatedBytes;
    const std::uint32_t resBefore = stats.resources;
    RenderBackend::TextureHandle failedTex{};
    RenderBackend::UploadTicket failedTicket{};
    const auto capResult =
        backend->Resources().CreateTexture2DAsync(hugeTexDesc, failedTex, failedTicket);
    JET_CHECK(!capResult);
    JET_CHECK(capResult.Code() == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(!failedTex.IsValid() && !failedTicket.IsValid());
    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.allocatedBytes == allocBefore);
    JET_CHECK(stats.resources == resBefore);
    JET_CHECK(stats.cpuUploadCopyBytes == 0);

    backend->Resources().DestroyTexture2D(bigTex);
    JET_CHECK(backend->Device().WaitIdle());

    // 4. Mid-flight CancelUpload on a multi-frame texture upload leaks 0 bytes
    advanceFrame(frameIdx++);
    RenderBackend::TextureHandle cancelTex{};
    RenderBackend::UploadTicket cancelTicket{};
    JET_CHECK(backend->Resources().CreateTexture2DAsync(bigTexDesc, cancelTex, cancelTicket));
    JET_CHECK(backend->Uploads().CancelUpload(cancelTicket));
    JET_CHECK(backend->Device().WaitIdle());
    RenderBackend::UploadStatus cancelStatus{};
    JET_CHECK(backend->Uploads().PollUpload(cancelTicket, cancelStatus));
    JET_CHECK(cancelStatus.state == RenderBackend::UploadState::Cancelled);
    JET_CHECK(backend->Uploads().ReleaseUpload(cancelTicket));
    backend->Resources().DestroyTexture2D(cancelTex);
    JET_CHECK(backend->Device().WaitIdle());

    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.allocatedBytes == 0 && stats.retiringBytes == 0);
    JET_CHECK(stats.cpuUploadCopyBytes == 0);

    // 5. 1x1 fallback PBR textures + MaterialInstanceOptions (alphaCutoff, doubleSided)
    auto loadCompiledMat = [](const char* fileName) -> std::vector<std::uint8_t> {
        for (const char* prefix : {"Intermediate/Windows/CompiledMaterials/",
                                   "../../../Intermediate/Windows/CompiledMaterials/",
                                   "../../../../Intermediate/Windows/CompiledMaterials/"}) {
            std::ifstream in(std::string(prefix) + fileName, std::ios::binary);
            if (in) {
                return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
            }
        }
        return {};
    };
    const auto pbrMaskedBytes = loadCompiledMat("StandardPbrMasked.filamat");
    if (!pbrMaskedBytes.empty()) {
        RenderBackend::MaterialTemplateHandle pbrTmpl{};
        JET_CHECK(backend->Resources().CreateMaterialTemplate(pbrMaskedBytes.data(),
                                                              pbrMaskedBytes.size(), pbrTmpl));
        // Create instance with ONLY scalar params (0 textures passed -> all 5 PBR samplers bind 1x1 fallbacks)
        const std::array<RenderBackend::MaterialParamValue, 6> pbrParams{{
            RenderBackend::MaterialParamValue::MakeVec4("baseColorFactor",
                                                        {1.0F, 0.8F, 0.6F, 1.0F}),
            RenderBackend::MaterialParamValue::MakeVec3("emissiveFactor", {0.0F, 0.0F, 0.0F}),
            RenderBackend::MaterialParamValue::MakeFloat("metallicFactor", 0.5F),
            RenderBackend::MaterialParamValue::MakeFloat("roughnessFactor", 0.4F),
            RenderBackend::MaterialParamValue::MakeFloat("normalScale", 1.0F),
            RenderBackend::MaterialParamValue::MakeFloat("occlusionStrength", 1.0F),
        }};
        RenderBackend::MaterialInstanceOptions opts{};
        opts.alphaCutoff = 0.35F;
        opts.doubleSided = true;
        RenderBackend::MaterialInstanceHandle pbrInst{};
        JET_CHECK(backend->Resources().CreateMaterialInstance(pbrTmpl, pbrParams.data(),
                                                              pbrParams.size(), opts, pbrInst));
        JET_CHECK(pbrInst.IsValid());
        backend->Resources().DestroyMaterialInstance(pbrInst);
        backend->Resources().DestroyMaterialTemplate(pbrTmpl);
        JET_CHECK(backend->Device().WaitIdle());
    }

    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}

JET_TEST("FilamentResourceManager uploads Environment cubemap face-by-face across frames, cancels, and retires cleanly") {
    auto backend = FilamentBackend::CreateFilamentRenderBackend(21, true);
    JET_CHECK(backend != nullptr);
    JET_CHECK(backend->Device().Initialize());

    RenderBackend::RenderSurfaceDesc surface{};
    surface.generation = 1;
    surface.width = 64;
    surface.height = 64;
    JET_CHECK(backend->Device().LoadRenderSurface(surface));

    // Set MobileDefault (4 MiB/frame cap) and test multi-frame face-by-face upload with a 512 skybox
    // (each 512x512 R11G11B10F face = 1 MiB, 6 faces = 6 MiB -> > 1 frame at 4 MiB/frame!).
    backend->Uploads().SetQualityProfile(RenderBackend::RenderQualityProfile::MobileDefault);
    JET_CHECK(backend->Uploads().QualityProfile() ==
              RenderBackend::RenderQualityProfile::MobileDefault);

    constexpr std::uint32_t kIblSize = 16;
    constexpr std::uint32_t kIblMips = 5;
    constexpr std::uint32_t kSkySize = 512;

    std::vector<std::vector<std::uint8_t>> iblBuffers;
    std::vector<RenderBackend::CubemapFaceMipData> iblFaces;
    for (std::uint32_t m = 0; m < kIblMips; ++m) {
        const std::uint32_t dim = std::max<std::uint32_t>(1u, kIblSize >> m);
        const std::uint32_t rowBytes = dim * 4u;
        const std::size_t faceBytes = std::size_t(rowBytes) * dim;
        for (std::uint32_t f = 0; f < 6u; ++f) {
            iblBuffers.emplace_back(faceBytes, static_cast<std::uint8_t>(0x10 + m));
            iblFaces.push_back({iblBuffers.back().data(), faceBytes, rowBytes});
        }
    }

    std::vector<std::vector<std::uint8_t>> skyBuffers;
    std::vector<RenderBackend::CubemapFaceMipData> skyFaces;
    const std::uint32_t skyRow = kSkySize * 4u;
    const std::size_t skyFaceBytes = std::size_t(skyRow) * kSkySize;
    for (std::uint32_t f = 0; f < 6u; ++f) {
        skyBuffers.emplace_back(skyFaceBytes, static_cast<std::uint8_t>(0x40 + f));
        skyFaces.push_back({skyBuffers.back().data(), skyFaceBytes, skyRow});
    }

    RenderBackend::EnvironmentUploadDesc envDesc{};
    envDesc.format = RenderBackend::CubemapPixelFormat::R11G11B10F;
    envDesc.iblSize = kIblSize;
    envDesc.iblMipCount = kIblMips;
    envDesc.iblFaceMips = iblFaces.data();
    envDesc.skyboxSize = kSkySize;
    envDesc.skyboxFaces = skyFaces.data();
    envDesc.defaultIntensityLux = 30000.0F;
    envDesc.sh3Irradiance[0] = Math::Vec3(0.5F, 0.6F, 0.7F);

    RenderBackend::EnvironmentHandle envHandle{};
    RenderBackend::UploadTicket envTicket{};
    JET_CHECK(backend->Resources().CreateEnvironmentAsync(envDesc, envHandle, envTicket));
    JET_CHECK(envHandle.IsValid() && envTicket.IsValid());

    // Frame 0: capped at 4 MiB, so 6 MiB skybox + IBL must still be Pending!
    RenderBackend::UploadStatus status{};
    JET_CHECK(backend->Uploads().PollUpload(envTicket, status));
    JET_CHECK(status.state == RenderBackend::UploadState::Pending);
    RenderBackend::RenderResourceStats midStats{};
    JET_CHECK(backend->Diagnostics().QueryResourceStats(midStats));
    JET_CHECK(midStats.uploadBytesThisFrame > 0 &&
              midStats.uploadBytesThisFrame <= 4ULL * 1024 * 1024);

    // Advance frames via SubmitScene (which calls BeginFrameBudget()) until Completed
    RenderBackend::RenderFrameView frameView{};
    frameView.viewportWidth = 64;
    frameView.viewportHeight = 64;
    frameView.surfaceGeneration = 1;
    frameView.deviceEpoch = 21;
    frameView.skyLight.enabled = true;
    frameView.skyLight.environment = envHandle;
    frameView.skyLight.intensityLux = 30000.0F;
    frameView.skyLight.yawRadians = 0.5F;
    frameView.skyLight.showSkybox = true;

    int frames = 0;
    while (status.state == RenderBackend::UploadState::Pending && frames < 16) {
        frameView.frameNumber = static_cast<std::uint64_t>(++frames);
        std::uint64_t serial = 0;
        JET_CHECK(backend->Submitter().SubmitScene(
                      RenderBackend::RenderSceneSubmission{frameView, nullptr, 0, nullptr, 0},
                      serial)
                      .status == RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(backend->Uploads().PollUpload(envTicket, status));
    }
    JET_CHECK(status.state == RenderBackend::UploadState::Completed);
    JET_CHECK(frames >= 1); // Frame 0 (CreateEnvironmentAsync) + >=1 SubmitScene frame = multi-frame!
    JET_CHECK(backend->Uploads().ReleaseUpload(envTicket));

    // Submit one more frame with resident Environment active, then DestroyEnvironment -> fence retire
    frameView.frameNumber = static_cast<std::uint64_t>(++frames);
    std::uint64_t activeSerial = 0;
    JET_CHECK(backend->Submitter().SubmitScene(
                  RenderBackend::RenderSceneSubmission{frameView, nullptr, 0, nullptr, 0},
                  activeSerial)
                  .status == RenderBackend::SubmitStatus::Submitted);

    backend->Resources().DestroyEnvironment(envHandle);
    JET_CHECK(backend->Device().WaitIdle());

    RenderBackend::RenderResourceStats stats{};
    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.allocatedBytes == 0 && stats.retiringBytes == 0 &&
              stats.cpuUploadCopyBytes == 0);

    // CancelUpload mid-flight + DestroyEnvironment -> zero leaked bytes
    RenderBackend::EnvironmentHandle cancelEnv{};
    RenderBackend::UploadTicket cancelTicket{};
    JET_CHECK(backend->Resources().CreateEnvironmentAsync(envDesc, cancelEnv, cancelTicket));
    JET_CHECK(backend->Uploads().CancelUpload(cancelTicket));
    JET_CHECK(backend->Device().WaitIdle());
    RenderBackend::UploadStatus cancelStatus{};
    JET_CHECK(backend->Uploads().PollUpload(cancelTicket, cancelStatus));
    JET_CHECK(cancelStatus.state == RenderBackend::UploadState::Cancelled);
    JET_CHECK(backend->Uploads().ReleaseUpload(cancelTicket));
    backend->Resources().DestroyEnvironment(cancelEnv);
    JET_CHECK(backend->Device().WaitIdle());

    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.allocatedBytes == 0 && stats.retiringBytes == 0 &&
              stats.cpuUploadCopyBytes == 0);

    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}
