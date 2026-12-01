#include "TestFramework.h"
#include "SceneRenderer.h"
#include "CookedFixtureSource.h"
#include "ResidencyTestBackend.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

using namespace JetEngine;
namespace {

RenderBackend::RenderSurfaceDesc Surface() {
    RenderBackend::RenderSurfaceDesc out;
    out.width = 640;
    out.height = 480;
    out.generation = 1;
    out.imageCount = 2;
    out.colorFormat = RenderBackend::SurfaceFormat::R8G8B8A8Unorm;
    return out;
}

struct Fixture final {
    Tests::CookedFixtureSource bytes;
    Tests::FixtureProjectRecords project{"Sandbox"};
    Asset::AssetSessionService assets{&bytes, 1, &project.descriptor};
    Asset::AssetScope scope;
    Tests::ResidencyTestBackend backend;
    Renderer::SceneRenderer renderer;
    RenderCore::RenderScene scene;
    std::uint64_t frameNumber = 1;

    Fixture() {
        backend.submitReady = true;
        auto surf = Surface();
        JET_CHECK(backend.Device().LoadRenderSurface(surf));
        JET_CHECK(assets.Initialize() && assets.OpenScope(scope));
        renderer.SetAssetService(&assets);
        JET_CHECK(renderer.Initialize(backend, surf));
        scene.scope = scope;
    }
    void Items(std::size_t count) {
        scene.items.clear();
        for (std::size_t i = 0; i < count; ++i) {
            RenderCore::RenderItem item;
            item.objectId = i + 1;
            item.content = {project.descriptor.files[0].payload.id,
                            project.descriptor.files[2].payload.id};
            item.world = Math::Mat4::Translation(Math::Vec3(float(i), 2, 3));
            scene.items.push_back(item);
        }
    }
    void Render() {
        for (int i = 0; i < 30; ++i) {
            JET_CHECK(assets.Pump());
            std::uint64_t serial = 0;
            const auto res = renderer.Render(scene, frameNumber++, serial);
            JET_CHECK(res.status == RenderBackend::SubmitStatus::Submitted && res.result);
            if (renderer.LastContentStats().rendered == scene.items.size())
                return;
        }
        JET_CHECK(false);
    }
};

} // namespace

JET_TEST(
    "Typed resident mesh rendering submits RenderDrawItem records with view and world matrices") {
    Fixture f;
    f.Items(2);
    f.scene.view.view = Math::Mat4::Translation(Math::Vec3(1, 2, 3));
    f.scene.view.projection = Math::Mat4::Scale(Math::Vec3(2, 3, 4));
    f.Render();
    JET_CHECK(f.backend.lastDraws.size() == 2);
    JET_CHECK(f.backend.lastDraws[0].objectId == 1 && f.backend.lastDraws[1].objectId == 2);
    JET_CHECK(f.backend.lastDraws[0].mesh.IsValid() &&
              f.backend.lastDraws[0].mesh == f.backend.lastDraws[1].mesh);
    JET_CHECK(f.backend.lastDraws[0].materials.size() == 1 &&
              f.backend.lastDraws[0].materials[0].IsValid());
    JET_CHECK(std::fabs(f.backend.lastDraws[1].worldTransform.Elem(3, 0) - 1.0F) < 0.00001F);
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row) {
            JET_CHECK(std::fabs(f.backend.lastView.view.Elem(col, row) -
                                f.scene.view.view.Elem(col, row)) < 0.00001F);
            JET_CHECK(std::fabs(f.backend.lastView.projection.Elem(col, row) -
                                f.scene.view.projection.Elem(col, row)) < 0.00001F);
        }
    JET_CHECK(f.backend.released == 2); // 1 mesh + 1 texture upload ticket
}

JET_TEST(
    "Complete 129 item scenes submit in one SubmitScene call without 128-instance UBO truncation") {
    Fixture f;
    f.Items(129);
    f.Render();
    JET_CHECK(f.backend.lastDraws.size() == 129);
    JET_CHECK(std::fabs(f.backend.lastDraws[128].worldTransform.Elem(3, 0) - 128.0F) < 0.00001F);
    JET_CHECK(f.renderer.LastContentStats().rendered == 129 &&
              f.renderer.LastContentStats().loading == 0 &&
              f.renderer.LastContentStats().batches == 1);
}

JET_TEST(
    "Empty and unresolved content submits zero draw items without substituting built-in geometry") {
    Fixture f;
    std::uint64_t serial = 0;
    auto res = f.renderer.Render(f.scene, f.frameNumber++, serial);
    JET_CHECK(res.status == RenderBackend::SubmitStatus::Submitted && f.backend.lastDraws.empty());
    f.scene.items.resize(1);
    res = f.renderer.Render(f.scene, f.frameNumber++, serial);
    JET_CHECK(res.status == RenderBackend::SubmitStatus::Submitted && f.backend.lastDraws.empty() &&
              f.renderer.LastContentStats().loading == 1);
}

JET_TEST("Material recipe keys must resolve to a matching declared recipe") {
    Fixture f;
    f.Items(1);
    f.project.descriptor.shaders[0].layoutKey = 99;
    bool rejected = false;
    for (int i = 0; i < 30 && !rejected; ++i) {
        JET_CHECK(f.assets.Pump());
        std::uint64_t serial = 0;
        const auto res = f.renderer.Render(f.scene, f.frameNumber++, serial);
        if (res.status == RenderBackend::SubmitStatus::Failed) {
            JET_CHECK(res.result.Code() == Core::RuntimeResultCode::DataInvalid);
            rejected = true;
        }
    }
    JET_CHECK(rejected && f.backend.lastDraws.empty() && f.backend.templateCreates == 0);
}

JET_TEST("An empty scene after World close releases scoped native ownership") {
    Fixture f;
    f.Items(129);
    f.Render();
    JET_CHECK(f.assets.CloseScope(f.scope));
    f.scene.scope = {};
    f.scene.items.clear();
    std::uint64_t serial = 0;
    auto res = f.renderer.Render(f.scene, f.frameNumber++, serial);
    JET_CHECK(res.status == RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(f.backend.meshDestroys == f.backend.meshCreates);
    JET_CHECK(f.backend.templateDestroys == f.backend.templateCreates);
    JET_CHECK(f.backend.instanceDestroys == f.backend.instanceCreates);
}

JET_TEST("Unloaded surface rejects Render and all owned resources retire once on shutdown") {
    Fixture f;
    f.Items(129);
    f.Render();
    f.renderer.UnloadSurface(1);
    std::uint64_t serial = 0;
    auto res = f.renderer.Render(f.scene, f.frameNumber++, serial);
    JET_CHECK(res.status == RenderBackend::SubmitStatus::Failed);
    JET_CHECK(f.renderer.Shutdown());
    JET_CHECK(f.backend.meshDestroys == f.backend.meshCreates);
    JET_CHECK(f.backend.templateDestroys == f.backend.templateCreates);
    JET_CHECK(f.backend.instanceDestroys == f.backend.instanceCreates);
}

JET_TEST(
    "Packet residency pins survive World scope close and release only after their last owner") {
    Fixture f;
    f.Items(1);
    f.Render();
    RenderCore::ContentPin pins;
    JET_CHECK(f.renderer.PinFrame(f.scene, pins));
    RenderCore::GpuContentView view;
    JET_CHECK(pins->Ensure(f.scene.items[0].content, f.assets.Access(f.scope), view));
    JET_CHECK(view.state == RenderCore::GpuResidency::Resident);
    JET_CHECK(f.assets.CloseScope(f.scope));
    RenderCore::RenderScene empty;
    std::uint64_t serial = 0;
    auto res = f.renderer.Render(empty, f.frameNumber++, serial);
    JET_CHECK(res.status == RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(f.backend.meshes[view.mesh.Index()].alive);
    res = f.renderer.Render(f.scene, f.frameNumber++, serial, pins);
    JET_CHECK(res.status == RenderBackend::SubmitStatus::Submitted &&
              f.renderer.LastContentStats().rendered == 1);
    JET_CHECK(!f.renderer.Shutdown());
    JET_CHECK(f.backend.meshes[view.mesh.Index()].alive);
    pins.reset();
    JET_CHECK(!f.backend.meshes[view.mesh.Index()].alive);
    JET_CHECK(f.renderer.Shutdown());
    JET_CHECK(f.assets.Stats().scopes == 0);
}

JET_TEST(
    "Content observation is read-only unrequested scope qualified and unchanged on invalid input") {
    Fixture f;
    f.Items(1);
    const auto content = f.scene.items[0].content;
    const auto before = f.assets.Stats();
    RenderCore::RenderContentObservation out;
    JET_CHECK(f.renderer.QueryContent({f.scope, content}, out));
    JET_CHECK(out.state == RenderCore::RenderContentState::NotRequested &&
              f.backend.nextTicket == 1 && f.backend.uploadPolls == 0);
    const auto after = f.assets.Stats();
    JET_CHECK(before.demands == after.demands && before.requests == after.requests &&
              before.scopes == after.scopes);
    out.frame = 77;
    JET_CHECK(!f.renderer.QueryContent({{}, content}, out) && out.frame == 77);
    f.Render();
    Asset::AssetScope other;
    JET_CHECK(f.assets.OpenScope(other));
    JET_CHECK(f.renderer.QueryContent({other, content}, out) &&
              out.state == RenderCore::RenderContentState::NotRequested);
    JET_CHECK(f.assets.CloseScope(other));
}

JET_TEST("Display Ready requires completed uploads and current compatible surface") {
    Fixture f;
    f.Items(1);
    f.backend.holdUploads = true;
    const auto content = f.scene.items[0].content;
    for (int i = 0; i < 30; ++i) {
        JET_CHECK(f.assets.Pump());
        std::uint64_t serial = 0;
        JET_CHECK(f.renderer.Render(f.scene, f.frameNumber++, serial).status ==
                  RenderBackend::SubmitStatus::Submitted);
    }
    RenderCore::RenderContentObservation out;
    JET_CHECK(f.renderer.QueryContent({f.scope, content}, out));
    JET_CHECK(f.backend.uploadPolls > 0 && f.backend.instanceCreates == 0 &&
              out.state == RenderCore::RenderContentState::Loading);
    const auto polls = f.backend.uploadPolls;
    JET_CHECK(f.renderer.QueryContent({f.scope, content}, out));
    JET_CHECK(f.backend.uploadPolls == polls);
    f.backend.holdUploads = false;
    f.Render();
    JET_CHECK(f.renderer.QueryContent({f.scope, content}, out));
    JET_CHECK(out.state == RenderCore::RenderContentState::Ready && out.deviceEpoch == 1 &&
              out.surfaceGeneration == 1);
    f.renderer.UnloadSurface(1);
    JET_CHECK(f.renderer.QueryContent({f.scope, content}, out));
    JET_CHECK(out.state == RenderCore::RenderContentState::Unavailable);
    auto surface = Surface();
    surface.generation = 2;
    JET_CHECK(f.backend.Device().LoadRenderSurface(surface));
    JET_CHECK(f.renderer.LoadSurface(surface));
    JET_CHECK(f.renderer.QueryContent({f.scope, content}, out) &&
              out.state != RenderCore::RenderContentState::Ready);
    f.Render();
    JET_CHECK(f.renderer.QueryContent({f.scope, content}, out) &&
              out.state == RenderCore::RenderContentState::Ready && out.surfaceGeneration == 2);
    ++f.backend.epoch;
    JET_CHECK(f.renderer.QueryContent({f.scope, content}, out) &&
              out.state == RenderCore::RenderContentState::Unavailable);
}

JET_TEST(
    "Material template and upload failures are per-content observations before renderer early return") {
    for (bool upload : {false, true}) {
        Fixture f;
        f.Items(1);
        f.backend.failUploads = upload;
        f.backend.failMaterialTemplate = !upload;
        bool failed = false;
        for (int i = 0; i < 30 && !failed; ++i) {
            JET_CHECK(f.assets.Pump());
            std::uint64_t serial = 0;
            const auto res = f.renderer.Render(f.scene, f.frameNumber++, serial);
            failed = (res.status == RenderBackend::SubmitStatus::Failed);
        }
        JET_CHECK(failed);
        RenderCore::RenderContentObservation out;
        JET_CHECK(f.renderer.QueryContent({f.scope, f.scene.items[0].content}, out));
        JET_CHECK(out.state == RenderCore::RenderContentState::Failed &&
                  out.code == Core::RuntimeResultCode::GraphicsFailure);
        JET_CHECK(out.stage == (upload ? RenderCore::RenderObservationStage::UploadCompletion
                                       : RenderCore::RenderObservationStage::Pipeline));
    }
}

JET_TEST("Observation capacity retains one explicit rejected tuple without query admission") {
    Fixture f;
    f.Items(65);
    for (std::size_t i = 0; i < f.scene.items.size(); ++i)
        f.scene.items[i].content.mesh.bytes[0] = static_cast<std::uint8_t>(i + 1);
    std::uint64_t serial = 0;
    auto rejected = f.renderer.Render(f.scene, f.frameNumber++, serial);
    JET_CHECK(rejected.status == RenderBackend::SubmitStatus::Failed &&
              rejected.result.Code() == Core::RuntimeResultCode::CapacityExceeded);
    RenderCore::RenderContentObservation out;
    JET_CHECK(f.renderer.QueryContent({f.scope, f.scene.items.back().content}, out));
    JET_CHECK(out.state == RenderCore::RenderContentState::Failed &&
              out.code == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(f.backend.nextTicket == 1 && f.backend.uploadPolls == 0);
}

JET_TEST(
    "Sectioned mesh selection submits 130 multi-section draw items without UBO splitting and suppresses incomplete loads") {
    const char* env = std::getenv("JETENGINE_COOKED_FIXTURES");
    const std::string root = env ? env : "DerivedData/CookedFixtures";
    const char* targets[] = {"MeshSections/tex_a.jec",     "MeshSections/tex_b.jec",
                             "MeshSections/mat_a.jec",     "MeshSections/mat_b.jec",
                             "MeshSections/mat_c.jec",     "MeshSections/mat_unused.jec",
                             "MeshSections/mesh_valid.jec"};
    std::array<std::string, 7> paths{};
    std::array<Asset::CookedFileDesc, 7> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    std::size_t shaderCount = 0;
    std::ifstream idx(root + "/MeshSections/index.txt");
    JET_CHECK(idx.good());
    std::string p, id, k, d;
    unsigned kind = 0;
    std::uint64_t sz = 0;
    while (idx >> p >> kind >> id >> k >> d >> sz) {
        for (std::size_t i = 0; i < 7; ++i) {
            if (p != targets[i])
                continue;
            paths[i] = "Cooked/" + p;
            files[i].path = paths[i].c_str();
            JET_CHECK(Asset::TryParseAssetId(id, files[i].payload.id));
            JET_CHECK(Asset::TryParseContentKey(k, files[i].payload.key));
            JET_CHECK(Asset::TryParseContentKey(d, files[i].payload.digest));
            files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
            files[i].payload.byteSize = sz;
            if (kind == 3) {
                std::ifstream f(root + "/" + p, std::ios::binary);
                std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
                Asset::CookedPayloadView view;
                JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()},
                                                       files[i].payload, {}, view));
                Asset::ContentKey sk;
                std::copy_n(bytes.data() + view.chunks[0].offset + 16, 32, sk.bytes.begin());
                bool seen = false;
                for (std::size_t s = 0; s < shaderCount; ++s) {
                    if (shaders[s].key == sk)
                        seen = true;
                }
                if (!seen) {
                    auto& sh = shaders[shaderCount++];
                    sh.key = sk;
                    sh.variant = bytes[view.chunks[0].offset + 8];
                    sh.layoutKey = sh.variant;
                    sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                    sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                }
            }
        }
    }
    Asset::ProjectContentDesc catalog{};
    JET_CHECK(Asset::SetProjectCatalog(files.data(), 7, shaders.data(), shaderCount, catalog));

    Tests::CookedFixtureSource bytes;
    Asset::AssetSessionService assets(&bytes, 81520, &catalog);
    Asset::AssetScope scope{};
    JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

    Tests::ResidencyTestBackend backend;
    backend.submitReady = true;
    auto surf = Surface();
    JET_CHECK(backend.Device().LoadRenderSurface(surf));
    Renderer::SceneRenderer renderer;
    renderer.SetAssetService(&assets);
    JET_CHECK(renderer.Initialize(backend, surf));

    RenderCore::GpuSelectionSpec spec{};
    spec.mesh = files[6].payload.id;
    spec.meshKey = files[6].payload.key;
    spec.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
    spec.slotCount = 5;
    spec.usedSlotMask = 0b00111u;
    spec.materials[0] = files[3].payload.id;
    spec.materials[1] = files[2].payload.id;
    spec.materials[2] = files[4].payload.id;

    RenderCore::RenderSelectionId selId{};
    RenderCore::GpuSelectionTicket tk{};
    JET_CHECK(renderer.ReserveSelection(spec, scope, selId, tk));
    JET_CHECK(renderer.CommitSelection(tk));

    RenderCore::RenderScene scene{};
    scene.scope = scope;
    scene.items.resize(131);
    for (std::size_t i = 0; i < 130; ++i) {
        scene.items[i].objectId = i + 1;
        scene.items[i].content = {{}, {}, selId};
        scene.items[i].world = Math::Mat4::Translation(Math::Vec3(float(i), 1.0f, 2.0f));
    }
    scene.items[130].objectId = 131;
    scene.items[130].content = {};

    // Held upload suppresses whole multi-section component without partial section draws
    backend.holdUploads = true;
    for (int pStep = 0; pStep < 10; ++pStep) {
        JET_CHECK(assets.Pump());
        std::uint64_t serial = 0;
        JET_CHECK(renderer.Render(scene, static_cast<std::uint64_t>(pStep + 1), serial).status ==
                  RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(backend.lastDraws.empty() && renderer.LastContentStats().rendered == 0);
    }

    // Complete upload submits all 130 draw items with 3 section material instances each
    backend.holdUploads = false;
    bool drawn = false;
    for (int pStep = 0; pStep < 30 && !drawn; ++pStep) {
        JET_CHECK(assets.Pump());
        std::uint64_t serial = 0;
        JET_CHECK(renderer.Render(scene, static_cast<std::uint64_t>(pStep + 20), serial).status ==
                  RenderBackend::SubmitStatus::Submitted);
        if (renderer.LastContentStats().rendered == 130)
            drawn = true;
    }
    JET_CHECK(drawn);
    JET_CHECK(backend.lastDraws.size() == 130);
    JET_CHECK(backend.lastDraws[0].materials.size() == 3);
    JET_CHECK(backend.lastDraws[0].materials[0] != backend.lastDraws[0].materials[1]);
    JET_CHECK(backend.lastDraws[0].materials[0] != backend.lastDraws[0].materials[2]);
    JET_CHECK(backend.meshes[backend.lastDraws[0].mesh.Index()].sectionCount == 3);
    JET_CHECK(renderer.LastContentStats().batches == 1);
}
