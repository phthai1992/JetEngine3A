#include "TestFramework.h"
#include "FilamentRenderBackend.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace JetEngine;

namespace {

struct TestVertex final {
    float pos[3];
    float normal[3];
    float uv[2];
};

std::vector<std::uint8_t> TryLoadCompiledMaterial(const char* fileName) {
    const std::array<std::string, 3> candidates{
        std::string("Intermediate/Windows/CompiledMaterials/") + fileName,
        std::string("../../../Intermediate/Windows/CompiledMaterials/") + fileName,
        std::string("../../../../Intermediate/Windows/CompiledMaterials/") + fileName,
    };
    for (const auto& path : candidates) {
        std::ifstream in(path, std::ios::binary);
        if (in) {
            return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in), {}};
        }
    }
    return {};
}

} // namespace

JET_TEST("FilamentSceneSync rejects invalid draw handles and syncs retained entities across frames on NOOP") {
    auto backend = FilamentBackend::CreateFilamentRenderBackend(11, true);
    JET_CHECK(backend->Device().Initialize());

    RenderBackend::RenderSurfaceDesc surf{};
    surf.width = 640;
    surf.height = 480;
    surf.generation = 1;
    JET_CHECK(backend->Device().LoadRenderSurface(surf));

    RenderBackend::RenderFrameView frameView{};
    frameView.viewportWidth = 640;
    frameView.viewportHeight = 480;
    frameView.surfaceGeneration = 1;
    frameView.frameNumber = 1;
    frameView.deviceEpoch = 11;

    // Invalid MeshHandle in RenderDrawItem must fail cleanly without fabricating a serial.
    RenderBackend::RenderDrawItem badItem{};
    badItem.objectId = 100;
    std::uint64_t serial = 99;
    const auto badRes = backend->Submitter().SubmitScene(frameView, &badItem, 1, serial);
    JET_CHECK(badRes.status == RenderBackend::SubmitStatus::Failed && serial == 0);

    // If compiled UnlitColor.filamat is present in Intermediate/, test full retained-sync submission!
    const auto filamatBytes = TryLoadCompiledMaterial("UnlitColor.filamat");
    if (!filamatBytes.empty()) {
        const std::array<TestVertex, 3> verts{{
            {{-0.5F, -0.5F, -2.0F}, {0.0F, 0.0F, 1.0F}, {0.0F, 0.0F}},
            {{0.5F, -0.5F, -2.0F}, {0.0F, 0.0F, 1.0F}, {1.0F, 0.0F}},
            {{0.0F, 0.5F, -2.0F}, {0.0F, 0.0F, 1.0F}, {0.5F, 1.0F}},
        }};
        const std::array<std::uint16_t, 3> indices{0, 1, 2};
        const RenderBackend::MeshSectionRange section{0, 3, 0};

        RenderBackend::MeshUploadDesc meshDesc{};
        meshDesc.vertexData = verts.data();
        meshDesc.vertexBytes = verts.size() * sizeof(TestVertex);
        meshDesc.vertexStride = sizeof(TestVertex);
        meshDesc.vertexCount = 3;
        meshDesc.indexData = indices.data();
        meshDesc.indexBytes = indices.size() * sizeof(std::uint16_t);
        meshDesc.indexStride = sizeof(std::uint16_t);
        meshDesc.indexCount = 3;
        meshDesc.sections = &section;
        meshDesc.sectionCount = 1;
        meshDesc.boundsMin = {-0.5F, -0.5F, -2.0F};
        meshDesc.boundsMax = {0.5F, 0.5F, -2.0F};

        RenderBackend::MeshHandle mesh{};
        RenderBackend::UploadTicket ticket{};
        JET_CHECK(backend->Resources().CreateMeshAsync(meshDesc, mesh, ticket));
        JET_CHECK(backend->Device().WaitIdle());
        RenderBackend::UploadStatus st{};
        JET_CHECK(backend->Resources().PollUpload(ticket, st));
        JET_CHECK(st.state == RenderBackend::UploadState::Completed);
        JET_CHECK(backend->Resources().ReleaseUpload(ticket));

        RenderBackend::MaterialTemplateHandle tmpl{};
        JET_CHECK(backend->Resources().CreateMaterialTemplate(
            filamatBytes.data(), filamatBytes.size(), tmpl));
        RenderBackend::MaterialInstanceHandle inst{};
        JET_CHECK(backend->Resources().CreateMaterialInstance(tmpl, nullptr, 0, inst));

        // Frame 1: create entity
        RenderBackend::RenderDrawItem item{};
        item.objectId = 777;
        item.worldTransform = Math::Mat4::Translation(Math::Vec3(1.0F, 2.0F, -3.0F));
        item.mesh = mesh;
        item.materials = &inst;
        item.materialCount = 1;

        std::uint64_t s1 = 0, s2 = 0, s3 = 0, s4 = 0;
        JET_CHECK(backend->Submitter().SubmitScene(frameView, &item, 1, s1).status ==
                  RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(s1 == 1);

        // Frame 2: same objectId, unchanged transform (retained entity reused)
        frameView.frameNumber = 2;
        JET_CHECK(backend->Submitter().SubmitScene(frameView, &item, 1, s2).status ==
                  RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(s2 == 2);

        // Frame 3: same objectId, moved transform
        frameView.frameNumber = 3;
        item.worldTransform = Math::Mat4::Translation(Math::Vec3(4.0F, 5.0F, -6.0F));
        JET_CHECK(backend->Submitter().SubmitScene(frameView, &item, 1, s3).status ==
                  RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(s3 == 3);

        // Frame 4: empty scene removes retained entity cleanly
        frameView.frameNumber = 4;
        JET_CHECK(backend->Submitter().SubmitScene(frameView, nullptr, 0, s4).status ==
                  RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(s4 == 4);

        backend->Resources().DestroyMaterialInstance(inst);
        backend->Resources().DestroyMaterialTemplate(tmpl);
        backend->Resources().DestroyMesh(mesh);
        JET_CHECK(backend->Device().WaitIdle());
    }

    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}
