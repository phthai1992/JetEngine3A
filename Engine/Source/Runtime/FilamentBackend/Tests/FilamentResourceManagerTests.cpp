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
    JET_CHECK(!backend->Resources().PollUpload({99, meshTicket.serial}, wrongStatus));

    // Poll until upload completes (flush in NOOP completes staging callbacks).
    RenderBackend::UploadStatus meshStatus{};
    for (int i = 0; i < 16; ++i) {
        JET_CHECK(backend->Resources().PollUpload(meshTicket, meshStatus));
        if (meshStatus.state == RenderBackend::UploadState::Completed)
            break;
        JET_CHECK(backend->Device().WaitIdle());
    }
    JET_CHECK(meshStatus.state == RenderBackend::UploadState::Completed);
    JET_CHECK(backend->Resources().ReleaseUpload(meshTicket));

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
        JET_CHECK(backend->Resources().PollUpload(texTicket, texStatus));
        if (texStatus.state == RenderBackend::UploadState::Completed)
            break;
        JET_CHECK(backend->Device().WaitIdle());
    }
    JET_CHECK(texStatus.state == RenderBackend::UploadState::Completed);
    JET_CHECK(backend->Resources().ReleaseUpload(texTicket));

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
    JET_CHECK(backend->Resources().CancelUpload(cancelTicket));
    JET_CHECK(backend->Device().WaitIdle());
    RenderBackend::UploadStatus cancelStatus{};
    JET_CHECK(backend->Resources().PollUpload(cancelTicket, cancelStatus));
    JET_CHECK(cancelStatus.state == RenderBackend::UploadState::Cancelled);
    JET_CHECK(backend->Resources().ReleaseUpload(cancelTicket));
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
    JET_CHECK(backend->Resources().ReleaseUpload(pendingTicket));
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

        // Leave active mesh + template + instance at Shutdown.
        RenderBackend::MeshHandle activeMesh{};
        RenderBackend::UploadTicket activeTicket{};
        JET_CHECK(backend->Resources().CreateMeshAsync(meshDesc, activeMesh, activeTicket));
        JET_CHECK(backend->Resources().CreateMaterialTemplate(filamatBytes.data(),
                                                              filamatBytes.size(), tmpl));
        JET_CHECK(backend->Resources().CreateMaterialInstance(tmpl, nullptr, 0, inst));
    }

    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}
