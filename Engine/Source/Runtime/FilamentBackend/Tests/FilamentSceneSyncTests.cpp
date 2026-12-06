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

JET_TEST(
    "FilamentSceneSync rejects invalid draw handles and syncs retained entities across frames on NOOP") {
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
    const auto badRes = backend->Submitter().SubmitScene(
        RenderBackend::RenderSceneSubmission{frameView, &badItem, 1, nullptr, 0}, serial);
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
        JET_CHECK(backend->Uploads().PollUpload(ticket, st));
        JET_CHECK(st.state == RenderBackend::UploadState::Completed);
        JET_CHECK(backend->Uploads().ReleaseUpload(ticket));

        RenderBackend::MaterialTemplateHandle tmpl{};
        JET_CHECK(backend->Resources().CreateMaterialTemplate(filamatBytes.data(),
                                                              filamatBytes.size(), tmpl));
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
        JET_CHECK(backend->Submitter().SubmitScene(
                      RenderBackend::RenderSceneSubmission{frameView, &item, 1, nullptr, 0}, s1)
                      .status == RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(s1 == 1);

        // Frame 2: same objectId, unchanged transform (retained entity reused)
        frameView.frameNumber = 2;
        JET_CHECK(backend->Submitter().SubmitScene(
                      RenderBackend::RenderSceneSubmission{frameView, &item, 1, nullptr, 0}, s2)
                      .status == RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(s2 == 2);

        // Frame 3: same objectId, moved transform
        frameView.frameNumber = 3;
        item.worldTransform = Math::Mat4::Translation(Math::Vec3(4.0F, 5.0F, -6.0F));
        JET_CHECK(backend->Submitter().SubmitScene(
                      RenderBackend::RenderSceneSubmission{frameView, &item, 1, nullptr, 0}, s3)
                      .status == RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(s3 == 3);

        // Invalid MaterialInstanceHandle on an existing retained entity must fail atomically
        // without corrupting the entity, and a subsequent valid submit (with override + RH projection)
        // must succeed.
        RenderBackend::MaterialInstanceHandle badInst{99, 99, 11};
        RenderBackend::RenderDrawItem badMatItem = item;
        badMatItem.materials = &badInst;
        std::uint64_t badMatSerial = 88;
        const auto badMatRes = backend->Submitter().SubmitScene(
            RenderBackend::RenderSceneSubmission{frameView, &badMatItem, 1, nullptr, 0},
            badMatSerial);
        JET_CHECK(badMatRes.status == RenderBackend::SubmitStatus::Failed && badMatSerial == 0);

        RenderBackend::MaterialInstanceHandle overrideInst{};
        JET_CHECK(backend->Resources().CreateMaterialInstance(tmpl, nullptr, 0, overrideInst));
        item.materials = &overrideInst;
        // Explicit RH OpenGL NDC [-1, 1] perspective (near=0.25, far=250.0).
        const float n = 0.25F;
        const float f = 250.0F;
        Math::Mat4 rhProj = Math::Mat4::Identity();
        rhProj.cols[0] = Math::Vec4(1.0F, 0.0F, 0.0F, 0.0F);
        rhProj.cols[1] = Math::Vec4(0.0F, 1.333333F, 0.0F, 0.0F);
        rhProj.cols[2] = Math::Vec4(0.0F, 0.0F, -(f + n) / (f - n), -1.0F);
        rhProj.cols[3] = Math::Vec4(0.0F, 0.0F, -(2.0F * f * n) / (f - n), 0.0F);
        frameView.projection = rhProj;

        std::uint64_t sOverride = 0;
        JET_CHECK(backend->Submitter().SubmitScene(
                      RenderBackend::RenderSceneSubmission{frameView, &item, 1, nullptr, 0},
                      sOverride)
                      .status == RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(sOverride == 4);

        // Frame 5: empty scene removes retained entity cleanly
        frameView.frameNumber = 5;
        JET_CHECK(backend->Submitter().SubmitScene(
                      RenderBackend::RenderSceneSubmission{frameView, nullptr, 0, nullptr, 0},
                      s4)
                      .status == RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(s4 == 5);

        backend->Resources().DestroyMaterialInstance(overrideInst);
        backend->Resources().DestroyMaterialInstance(inst);
        backend->Resources().DestroyMaterialTemplate(tmpl);
        backend->Resources().DestroyMesh(mesh);
        JET_CHECK(backend->Device().WaitIdle());
    }

    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}

JET_TEST("FilamentSceneSync applies ACES ColorGrading, EV100 exposure, and reuses solidSkybox fallback") {
    auto backend = FilamentBackend::CreateFilamentRenderBackend(33, true);
    JET_CHECK(backend != nullptr);
    JET_CHECK(backend->Device().Initialize());

    RenderBackend::RenderSurfaceDesc surface{};
    surface.generation = 1;
    surface.width = 64;
    surface.height = 64;
    JET_CHECK(backend->Device().LoadRenderSurface(surface));

    RenderBackend::RenderFrameView view{};
    view.viewportWidth = 64;
    view.viewportHeight = 64;
    view.surfaceGeneration = 1;
    view.deviceEpoch = 33;
    view.exposureEv100 = 13.5F;
    view.toneMapping = RenderBackend::ToneMappingMode::AcesFilmic;
    view.skyLight.enabled = true;
    view.skyLight.solidColor = {0.1F, 0.2F, 0.3F, 1.0F};
    view.skyLight.showSkybox = false;

    std::uint64_t serial = 0;
    view.frameNumber = 1;
    JET_CHECK(backend->Submitter().SubmitScene(
                  RenderBackend::RenderSceneSubmission{view, nullptr, 0, nullptr, 0}, serial)
                  .status == RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(serial == 1);

    // Frame 2: different solidColor + Linear tone mapping + EV100=10 -> solidSkybox_ reused
    view.frameNumber = 2;
    view.exposureEv100 = 10.0F;
    view.toneMapping = RenderBackend::ToneMappingMode::Linear;
    view.skyLight.solidColor = {0.4F, 0.5F, 0.6F, 1.0F};
    JET_CHECK(backend->Submitter().SubmitScene(
                  RenderBackend::RenderSceneSubmission{view, nullptr, 0, nullptr, 0}, serial)
                  .status == RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(serial == 2);

    // Frame 3: SkyLight disabled (levels without SkyLight must not inject any default environment)
    view.frameNumber = 3;
    view.skyLight.enabled = false;
    view.toneMapping = RenderBackend::ToneMappingMode::AcesFilmic;
    JET_CHECK(backend->Submitter().SubmitScene(
                  RenderBackend::RenderSceneSubmission{view, nullptr, 0, nullptr, 0}, serial)
                  .status == RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(serial == 3);

    JET_CHECK(backend->Device().WaitIdle());
    RenderBackend::RenderResourceStats stats{};
    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.allocatedBytes == 0 && stats.retiringBytes == 0);

    // Clean teardown order: SceneSync detaches/destroys solidSkybox_ -> ResourceManager -> Device ColorGrading
    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}

JET_TEST("FilamentSceneSync reconciles Directional CSM, Point/Spot, profile clamping, and clean teardown") {
    auto backend = FilamentBackend::CreateFilamentRenderBackend(44, true);
    JET_CHECK(backend != nullptr);
    JET_CHECK(backend->Device().Initialize());

    RenderBackend::RenderSurfaceDesc surface{};
    surface.generation = 1;
    surface.width = 64;
    surface.height = 64;
    JET_CHECK(backend->Device().LoadRenderSurface(surface));

    RenderBackend::RenderFrameView view{};
    view.viewportWidth = 64;
    view.viewportHeight = 64;
    view.surfaceGeneration = 1;
    view.deviceEpoch = 44;

    // 1. DesktopDefault: 1 Directional CSM (3x2048, 60m) + 36 punctual lights (clamped to 32).
    backend->Uploads().SetQualityProfile(RenderBackend::RenderQualityProfile::DesktopDefault);
    std::vector<RenderBackend::RenderLightItem> lights;
    RenderBackend::RenderLightItem sun{};
    sun.objectId = 1;
    sun.type = RenderBackend::RenderLightType::Directional;
    sun.direction = {0.0F, -1.0F, 0.0F};
    sun.intensity = 100000.0F;
    sun.castShadows = true;
    lights.push_back(sun);

    for (std::uint64_t i = 0; i < 36; ++i) {
        RenderBackend::RenderLightItem l{};
        l.objectId = 100 + i;
        l.type = (i % 2 == 0) ? RenderBackend::RenderLightType::Point
                              : RenderBackend::RenderLightType::Spot;
        l.position = {static_cast<float>(i), 0.0F, 0.0F};
        l.intensity = 1500.0F;
        l.falloffRadius = 12.0F;
        l.priority = (i == 35) ? 10 : 0;
        lights.push_back(l);
    }

    std::uint64_t serial = 0;
    view.frameNumber = 1;
    JET_CHECK(backend->Submitter()
                  .SubmitScene(RenderBackend::RenderSceneSubmission{view, nullptr, 0,
                                                                    lights.data(), lights.size()},
                               serial)
                  .status == RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(serial == 1);

    // 2. MobileDefault: Directional CSM switches to 2x1024/45m, punctual clamped to 16.
    backend->Uploads().SetQualityProfile(RenderBackend::RenderQualityProfile::MobileDefault);
    view.frameNumber = 2;
    JET_CHECK(backend->Submitter()
                  .SubmitScene(RenderBackend::RenderSceneSubmission{view, nullptr, 0,
                                                                    lights.data(), lights.size()},
                               serial)
                  .status == RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(serial == 2);

    // 3. Remove DirectionalLight and all punctual lights -> clean CSM teardown.
    view.frameNumber = 3;
    JET_CHECK(backend->Submitter()
                  .SubmitScene(RenderBackend::RenderSceneSubmission{view, nullptr, 0, nullptr, 0},
                               serial)
                  .status == RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(serial == 3);

    // 4. Null lights pointer with non-zero count is rejected.
    view.frameNumber = 4;
    JET_CHECK(backend->Submitter()
                  .SubmitScene(RenderBackend::RenderSceneSubmission{view, nullptr, 0, nullptr, 2},
                               serial)
                  .status == RenderBackend::SubmitStatus::Failed);

    // 5. Re-submit Directional CSM then reject stale deviceEpoch cleanly.
    view.frameNumber = 5;
    JET_CHECK(backend->Submitter()
                  .SubmitScene(RenderBackend::RenderSceneSubmission{view, nullptr, 0, &sun, 1},
                               serial)
                  .status == RenderBackend::SubmitStatus::Submitted);
    RenderBackend::RenderFrameView staleView = view;
    staleView.deviceEpoch = 999;
    JET_CHECK(backend->Submitter()
                  .SubmitScene(RenderBackend::RenderSceneSubmission{staleView, nullptr, 0, &sun, 1},
                               serial)
                  .status == RenderBackend::SubmitStatus::Failed);

    JET_CHECK(backend->Device().WaitIdle());
    RenderBackend::RenderResourceStats stats{};
    JET_CHECK(backend->Diagnostics().QueryResourceStats(stats));
    JET_CHECK(stats.allocatedBytes == 0 && stats.retiringBytes == 0);

    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}

JET_TEST("FilamentBackend rejects non-FILA ShaderPackageDesc and handles draw customParams safely") {
    auto backend = FilamentBackend::CreateFilamentRenderBackend(45, true);
    JET_CHECK(backend != nullptr);
    JET_CHECK(backend->Device().Initialize());
    JET_CHECK(backend->Resources().Capabilities().preferredShaderBackend ==
              RenderBackend::kShaderBackendFilament);

    const std::uint8_t dummyBytes[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    RenderBackend::ShaderPackageDesc dxilPkg{RenderBackend::kShaderBackendDxil, dummyBytes,
                                             sizeof(dummyBytes)};
    RenderBackend::MaterialTemplateHandle badTmpl{};
    auto res = backend->Resources().CreateMaterialTemplate(dxilPkg, badTmpl);
    JET_CHECK(!res && res.Code() == Core::RuntimeResultCode::Unsupported);
    JET_CHECK(!badTmpl.IsValid());

    RenderBackend::RenderSurfaceDesc surface{};
    surface.generation = 1;
    surface.width = 64;
    surface.height = 64;
    JET_CHECK(backend->Device().LoadRenderSurface(surface));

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
        JET_CHECK(backend->Uploads().ReleaseUpload(ticket));

        RenderBackend::ShaderPackageDesc filaPkg{RenderBackend::kShaderBackendFilament,
                                                 filamatBytes.data(), filamatBytes.size()};
        RenderBackend::MaterialTemplateHandle tmpl{};
        JET_CHECK(backend->Resources().CreateMaterialTemplate(filaPkg, tmpl));
        RenderBackend::MaterialInstanceHandle inst{};
        JET_CHECK(backend->Resources().CreateMaterialInstance(tmpl, nullptr, 0, inst));

        RenderBackend::MaterialParameterBlock paramsRed{};
        JET_CHECK(paramsRed.Set(
            RenderBackend::MaterialParamValue::MakeFloat("nonExistentParam", 0.5F)));
        JET_CHECK(paramsRed.Set(RenderBackend::MaterialParamValue::MakeVec4(
            "baseColor", Math::Vec4(1.0F, 0.0F, 0.0F, 1.0F))));

        RenderBackend::MaterialParameterBlock paramsBlue{};
        JET_CHECK(paramsBlue.Set(RenderBackend::MaterialParamValue::MakeVec4(
            "baseColor", Math::Vec4(0.0F, 0.0F, 1.0F, 1.0F))));

        std::array<RenderBackend::RenderDrawItem, 3> items{};
        items[0].objectId = 1001;
        items[0].mesh = mesh;
        items[0].materials = &inst;
        items[0].materialCount = 1;
        items[0].customParams = paramsRed.params.data();
        items[0].customParamCount = paramsRed.count;

        items[1].objectId = 1002;
        items[1].mesh = mesh;
        items[1].materials = &inst;
        items[1].materialCount = 1;
        items[1].customParams = paramsBlue.params.data();
        items[1].customParamCount = paramsBlue.count;

        items[2].objectId = 1003;
        items[2].mesh = mesh;
        items[2].materials = &inst;
        items[2].materialCount = 1;
        items[2].customParams = nullptr;
        items[2].customParamCount = 0;

        RenderBackend::RenderFrameView view{};
        view.viewportWidth = 64;
        view.viewportHeight = 64;
        view.surfaceGeneration = 1;
        view.deviceEpoch = 45;
        view.frameNumber = 1;

        std::uint64_t serial = 0;
        auto submit = backend->Submitter().SubmitScene(
            RenderBackend::RenderSceneSubmission{view, items.data(), items.size(), nullptr, 0},
            serial);
        JET_CHECK(submit.status == RenderBackend::SubmitStatus::Submitted && serial == 1);

        // Clear customParams on overridden entities to verify clean revert and override teardown.
        items[0].customParams = nullptr;
        items[0].customParamCount = 0;
        items[1].customParams = nullptr;
        items[1].customParamCount = 0;
        view.frameNumber = 2;
        submit = backend->Submitter().SubmitScene(
            RenderBackend::RenderSceneSubmission{view, items.data(), items.size(), nullptr, 0},
            serial);
        JET_CHECK(submit.status == RenderBackend::SubmitStatus::Submitted && serial == 2);

        // Detach before destroying resources
        view.frameNumber = 3;
        JET_CHECK(backend->Submitter()
                      .SubmitScene(RenderBackend::RenderSceneSubmission{view, nullptr, 0, nullptr, 0},
                                   serial)
                      .status == RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(backend->Device().WaitIdle());
        backend->Resources().DestroyMaterialInstance(inst);
        backend->Resources().DestroyMaterialTemplate(tmpl);
        backend->Resources().DestroyMesh(mesh);
    }

    JET_CHECK(backend->Device().WaitIdle());
    backend->Device().UnloadRenderSurface(1);
    backend->Device().Shutdown();
}
