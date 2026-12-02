#include "TestFramework.h"
#include "SceneRenderer.h"
#include "CookedFixtureSource.h"
#include "ResidencyTestBackend.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

using namespace JetEngine;

class MutationBackend final : public RenderBackend::IRenderBackend,
                              public RenderBackend::IRenderDevice,
                              public RenderBackend::IRenderResourceService,
                              public RenderBackend::IRenderUploadService,
                              public RenderBackend::ISceneSubmitter,
                              public RenderBackend::IRenderDiagnostics {
public:
    Tests::ResidencyTestBackend inner;
    bool failNextTextureUpload = false;
    std::uint64_t failTextureTicket = 0;

    MutationBackend() {
        inner.submitReady = true;
    }

    RenderBackend::IRenderDevice& Device() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderDevice& Device() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderResourceService& Resources() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderResourceService& Resources() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderUploadService& Uploads() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderUploadService& Uploads() const noexcept override {
        return *this;
    }
    RenderBackend::ISceneSubmitter& Submitter() noexcept override {
        return *this;
    }
    const RenderBackend::ISceneSubmitter& Submitter() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderDiagnostics& Diagnostics() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderDiagnostics& Diagnostics() const noexcept override {
        return *this;
    }

    Core::RuntimeResult Initialize() override {
        return inner.Initialize();
    }
    Core::RuntimeResult WaitIdle() override {
        return inner.WaitIdle();
    }
    void Shutdown() noexcept override {
        inner.Shutdown();
    }
    std::uint64_t DeviceEpoch() const noexcept override {
        return inner.DeviceEpoch();
    }
    RenderBackend::DeviceHealth Health() const noexcept override {
        return inner.Health();
    }
    Core::RuntimeResult AttachNativeSurface(std::uintptr_t h) override {
        return inner.AttachNativeSurface(h);
    }
    void DetachNativeSurface() noexcept override {
        inner.DetachNativeSurface();
    }
    Core::RuntimeResult LoadRenderSurface(RenderBackend::RenderSurfaceDesc& s) override {
        return inner.LoadRenderSurface(s);
    }
    void UnloadRenderSurface(std::uint64_t g) noexcept override {
        inner.UnloadRenderSurface(g);
    }

    RenderBackend::RenderCapabilities Capabilities() const noexcept override {
        return inner.Capabilities();
    }
    Core::RuntimeResult CreateMeshAsync(const RenderBackend::MeshUploadDesc& d,
                                        RenderBackend::MeshHandle& out,
                                        RenderBackend::UploadTicket& u) override {
        return inner.CreateMeshAsync(d, out, u);
    }
    void DestroyMesh(RenderBackend::MeshHandle h) noexcept override {
        inner.DestroyMesh(h);
    }
    Core::RuntimeResult CreateTexture2DAsync(const RenderBackend::Texture2DDesc& d,
                                             RenderBackend::TextureHandle& out,
                                             RenderBackend::UploadTicket& u) override {
        auto r = inner.CreateTexture2DAsync(d, out, u);
        if (r && failNextTextureUpload && !failTextureTicket)
            failTextureTicket = u.serial;
        return r;
    }
    void DestroyTexture2D(RenderBackend::TextureHandle h) noexcept override {
        inner.DestroyTexture2D(h);
    }
    Core::RuntimeResult
    CreateMaterialTemplate(const std::uint8_t* b, std::size_t sz,
                           RenderBackend::MaterialTemplateHandle& out) override {
        return inner.CreateMaterialTemplate(b, sz, out);
    }
    void DestroyMaterialTemplate(RenderBackend::MaterialTemplateHandle h) noexcept override {
        inner.DestroyMaterialTemplate(h);
    }
    Core::RuntimeResult
    CreateMaterialInstance(RenderBackend::MaterialTemplateHandle t,
                           const RenderBackend::MaterialParamValue* p, std::size_t n,
                           RenderBackend::MaterialInstanceHandle& out) override {
        return inner.CreateMaterialInstance(t, p, n, out);
    }
    void DestroyMaterialInstance(RenderBackend::MaterialInstanceHandle h) noexcept override {
        inner.DestroyMaterialInstance(h);
    }
    Core::RuntimeResult PollUpload(RenderBackend::UploadTicket u,
                                   RenderBackend::UploadStatus& out) override {
        if (failTextureTicket && u.serial == failTextureTicket) {
            out.state = RenderBackend::UploadState::Failed;
            out.result = RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                       "Fixture.TextureUpload");
            return Core::RuntimeResult::Success();
        }
        return inner.PollUpload(u, out);
    }
    Core::RuntimeResult CancelUpload(RenderBackend::UploadTicket u) override {
        return inner.CancelUpload(u);
    }
    Core::RuntimeResult ReleaseUpload(RenderBackend::UploadTicket u) override {
        return inner.ReleaseUpload(u);
    }
    std::uint64_t CompletedSubmissionSerial() const noexcept override {
        return inner.CompletedSubmissionSerial();
    }

    RenderBackend::SubmitResult SubmitScene(const RenderBackend::RenderFrameView& v,
                                            const RenderBackend::RenderDrawItem* items,
                                            std::size_t n, std::uint64_t& serial) override {
        return inner.SubmitScene(v, items, n, serial);
    }

    Core::RuntimeResult QueryResourceStats(RenderBackend::RenderResourceStats& out) const override {
        return inner.QueryResourceStats(out);
    }
    Core::RuntimeResult RequestScreenshot(const char* name) override {
        return inner.RequestScreenshot(name);
    }
    Core::RuntimeResult ValidateResourceLifetime() override {
        return inner.ValidateResourceLifetime();
    }
    Core::RuntimeResult ValidateUploads() override {
        return inner.ValidateUploads();
    }
};

class SelectiveFaultByteSource final : public Asset::IAssetByteSource {
public:
    std::string failRelativePath;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc,
                                  Asset::ByteReadTicket& out) override {
        if (!failRelativePath.empty() && desc.relativePath &&
            failRelativePath == desc.relativePath) {
            failedTicket_ = nextTicket_++;
            out = MakeTicket(failedTicket_, 1);
            return Core::RuntimeResult::Success();
        }
        return inner_.BeginRead(desc, out);
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket t, Asset::ByteReadCompletion& out) override {
        if (failedTicket_ && t.Value() == failedTicket_) {
            out.state = Asset::ByteReadState::Failed;
            out.result = Core::RuntimeResult::Failure(Core::RuntimeResultCode::IoFailure,
                                                      "Fixture.SelectiveIo", "Injected failure.");
            out.bytes = {};
            return Core::RuntimeResult::Success();
        }
        return inner_.Poll(t, out);
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket t) override {
        if (failedTicket_ && t.Value() == failedTicket_)
            return Core::RuntimeResult::Success();
        return inner_.Cancel(t);
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket t) override {
        if (failedTicket_ && t.Value() == failedTicket_) {
            failedTicket_ = 0;
            return Core::RuntimeResult::Success();
        }
        return inner_.Release(t);
    }

private:
    JetEngine::Tests::CookedFixtureSource inner_;
    std::uint64_t nextTicket_ = 500;
    std::uint64_t failedTicket_ = 0;
};

struct RendererCatalog final {
    std::array<std::string, 11> paths{};
    std::array<Asset::CookedFileDesc, 11> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::ProjectContentDesc descriptor{};
    Asset::MeshSectionsView validView{};

    RendererCatalog() {
        const auto* env = std::getenv("JETENGINE_COOKED_FIXTURES");
        const std::string root = env ? env : "DerivedData/CookedFixtures";
        const std::array<const char*, 11> wanted{
            "MeshSections/tex_a.jec",
            "MeshSections/tex_b.jec",
            "MeshSections/mat_a.jec",
            "MeshSections/mat_b.jec",
            "MeshSections/mat_c.jec",
            "MeshSections/mat_unused.jec",
            "MeshSections/mesh_valid.jec",
            "MeshSections/mesh_32slots.jec",
            "Sandbox/mesh.jec",
            "Sandbox/material.jec",
            "Sandbox/texture.jec",
        };
        std::size_t shaderCount = 0;
        const auto scan = [&](const std::string& indexPath) {
            std::ifstream idx(indexPath);
            std::string rel, id, key, digest;
            unsigned kind = 0;
            std::uint64_t size = 0;
            while (idx >> rel >> kind >> id >> key >> digest >> size) {
                const std::string& full = rel;
                for (std::size_t i = 0; i < wanted.size(); ++i) {
                    if (full != wanted[i])
                        continue;
                    paths[i] = "Cooked/" + full;
                    files[i].path = paths[i].c_str();
                    JET_CHECK(Asset::TryParseAssetId(id, files[i].payload.id));
                    JET_CHECK(Asset::TryParseContentKey(key, files[i].payload.key));
                    JET_CHECK(Asset::TryParseContentKey(digest, files[i].payload.digest));
                    files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
                    files[i].payload.byteSize = size;
                    if (kind == 3 || i == 6) {
                        std::ifstream in(root + "/" + full, std::ios::binary);
                        std::vector<std::uint8_t> raw{std::istreambuf_iterator<char>(in), {}};
                        Asset::CookedPayloadView view{};
                        JET_CHECK(Asset::ValidateCookedPayload({raw.data(), raw.size()},
                                                               files[i].payload, {}, view));
                        if (i == 6) {
                            JET_CHECK(Asset::DecodeMeshSections(view, validView));
                        } else {
                            Asset::ContentKey sk{};
                            std::copy_n(raw.data() + view.chunks[0].offset + 16, 32,
                                        sk.bytes.begin());
                            bool seen = false;
                            for (std::size_t s = 0; s < shaderCount; ++s)
                                if (shaders[s].key == sk)
                                    seen = true;
                            if (!seen && shaderCount < shaders.size()) {
                                auto& sh = shaders[shaderCount++];
                                sh.key = sk;
                                sh.variant = raw[view.chunks[0].offset + 8];
                                sh.layoutKey = sh.variant;
                                sh.vertex =
                                    sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                                sh.fragment =
                                    sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                            }
                        }
                    }
                }
            }
        };
        scan(root + "/MeshSections/index.txt");
        scan(root + "/index.txt");
        JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), shaders.data(), shaderCount,
                                           descriptor));
    }
};

RenderCore::GpuSelectionSpec SpecFor(const RendererCatalog& cat,
                                     Asset::AssetId overrideMatForSlot1) {
    RenderCore::GpuSelectionSpec spec{};
    spec.mesh = cat.files[6].payload.id;
    spec.meshKey = cat.files[6].payload.key;
    spec.layoutRevision = cat.validView.layoutRevision;
    spec.slotCount = cat.validView.slotCount;
    spec.usedSlotMask = cat.validView.usedSlotMask;
    for (std::uint32_t i = 0; i < cat.validView.slotCount; ++i)
        spec.materials[i] = cat.validView.slots[i].defaultMaterial;
    for (std::uint32_t i = 0; i < cat.validView.slotCount; ++i) {
        if ((spec.usedSlotMask & (1u << i)) != 0u && i > 0) {
            spec.materials[i] = overrideMatForSlot1;
            break;
        }
    }
    return spec;
}

std::uint32_t SecondUsedSlot(const Asset::MeshSectionsView& v) {
    unsigned seen = 0;
    for (std::uint32_t i = 0; i < v.slotCount; ++i) {
        if ((v.usedSlotMask & (1u << i)) != 0u) {
            if (seen == 1)
                return i;
            ++seen;
        }
    }
    return Asset::kMaxMeshSlots;
}

std::uint32_t SectionForSlot(const Asset::MeshSectionsView& v, std::uint32_t slot) {
    for (std::uint32_t i = 0; i < v.sectionCount; ++i)
        if (v.sections[i].slotIndex == slot)
            return i;
    return Asset::kMaxMeshSections;
}

RenderBackend::RenderSurfaceDesc DefaultSurface() {
    RenderBackend::RenderSurfaceDesc surf{};
    surf.width = 640;
    surf.height = 480;
    surf.generation = 1;
    surf.imageCount = 2;
    surf.colorFormat = RenderBackend::SurfaceFormat::R8G8B8A8Unorm;
    return surf;
}

} // namespace

JET_TEST(
    "US2 Mid-session selection replacement frees superseded materials while preserving live renders") {
    SelectiveFaultByteSource bytes;
    RendererCatalog cat;
    Asset::AssetSessionService assets{&bytes, 1, &cat.descriptor};
    Asset::AssetScope scope{};
    JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

    MutationBackend backend;
    auto surf = DefaultSurface();
    JET_CHECK(backend.LoadRenderSurface(surf));
    Renderer::SceneRenderer renderer;
    renderer.SetAssetService(&assets);
    JET_CHECK(renderer.Initialize(backend, surf));

    RenderCore::RenderSelectionId sel1{}, sel2{};
    RenderCore::GpuSelectionTicket tk1{}, tk2{};
    JET_CHECK(renderer.ReserveSelection(SpecFor(cat, cat.files[2].payload.id), scope, sel1, tk1));
    JET_CHECK(renderer.CommitSelection(tk1));

    RenderCore::RenderScene scene{};
    scene.scope = scope;
    scene.items.push_back({1, Math::Mat4::Identity(), {{}, {}, sel1}, scope});
    std::uint64_t frameNum = 1, serial = 0;
    for (int i = 0; i < 40; ++i) {
        JET_CHECK(assets.Pump());
        JET_CHECK(renderer.Render(scene, frameNum++, serial).status ==
                  RenderBackend::SubmitStatus::Submitted);
        if (renderer.LastContentStats().rendered == 1)
            break;
    }
    JET_CHECK(renderer.LastContentStats().rendered == 1 && !backend.inner.lastDraws.empty());

    JET_CHECK(renderer.ReserveSelection(SpecFor(cat, cat.files[5].payload.id), scope, sel2, tk2));
    JET_CHECK(renderer.CommitSelection(tk2));
    scene.items[0].content = {{}, {}, sel2};
    for (int i = 0; i < 40; ++i) {
        JET_CHECK(assets.Pump());
        JET_CHECK(renderer.Render(scene, frameNum++, serial).status ==
                  RenderBackend::SubmitStatus::Submitted);
        if (renderer.LastContentStats().rendered == 1)
            break;
    }
    JET_CHECK(renderer.LastContentStats().rendered == 1);
    const auto beforeMats = renderer.ResidencyStats().materials;

    JET_CHECK(renderer.ReleaseSelection(sel1, scope));
    renderer.TrimContent();
    JET_CHECK(renderer.Render(scene, frameNum++, serial).status ==
              RenderBackend::SubmitStatus::Submitted);
    JET_CHECK(renderer.LastContentStats().rendered == 1);
    JET_CHECK(renderer.ResidencyStats().tuples == 1);
    JET_CHECK(renderer.ResidencyStats().materials <= beforeMats);

    RenderCore::RenderContentQuery badQuery{scope, {{}, {}, {999, 0, 1}}};
    RenderCore::RenderContentObservation badObs{};
    JET_CHECK(renderer.QueryContent(badQuery, badObs));
    JET_CHECK(badObs.state != RenderCore::RenderContentState::Ready);

    {
        RenderCore::ContentPin pin;
        JET_CHECK(renderer.PinFrame(scene, pin));
        RenderCore::RenderSelectionId sel3{};
        RenderCore::GpuSelectionTicket tk3{};
        JET_CHECK(
            renderer.ReserveSelection(SpecFor(cat, cat.files[2].payload.id), scope, sel3, tk3));
        JET_CHECK(renderer.CommitSelection(tk3));
        scene.items[0].content = {{}, {}, sel3};
        for (int i = 0; i < 20; ++i) {
            JET_CHECK(assets.Pump());
            JET_CHECK(renderer.Render(scene, frameNum++, serial).status ==
                      RenderBackend::SubmitStatus::Submitted);
            if (renderer.LastContentStats().rendered == 1)
                break;
        }
        JET_CHECK(renderer.ReleaseSelection(sel2, scope));
        renderer.TrimContent();
        JET_CHECK(renderer.ResidencyStats().tuples == 2);
        pin.reset();
        JET_CHECK(renderer.Render(scene, frameNum++, serial).status ==
                  RenderBackend::SubmitStatus::Submitted);
        renderer.TrimContent();
        JET_CHECK(renderer.ResidencyStats().tuples == 1);

        const Asset::AssetId mats[2] = {cat.files[2].payload.id, cat.files[3].payload.id};
        std::array<RenderCore::RenderSelectionId, 63> extra{};
        for (std::uint32_t k = 0; k < 63; ++k) {
            RenderCore::GpuSelectionSpec sp{};
            sp.mesh = cat.files[7].payload.id;
            sp.meshKey = cat.files[7].payload.key;
            sp.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
            sp.slotCount = 32;
            sp.usedSlotMask = 0xFFFFFFFFu;
            for (std::uint32_t s = 0; s < 32; ++s)
                sp.materials[s] = (s < 6) ? mats[(k >> s) & 1u] : mats[0];
            RenderCore::GpuSelectionTicket tk{};
            JET_CHECK(renderer.ReserveSelection(sp, scope, extra[k], tk));
            JET_CHECK(renderer.CommitSelection(tk));
        }
        RenderCore::GpuSelectionSpec overflow{};
        overflow.mesh = cat.files[7].payload.id;
        overflow.meshKey = cat.files[7].payload.key;
        overflow.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
        overflow.slotCount = 32;
        overflow.usedSlotMask = 0xFFFFFFFFu;
        for (std::uint32_t s = 0; s < 32; ++s)
            overflow.materials[s] = mats[0];
        overflow.materials[7] = cat.files[4].payload.id;
        RenderCore::RenderSelectionId ovId{};
        RenderCore::GpuSelectionTicket ovTk{};
        const auto capFail = renderer.ReserveSelection(overflow, scope, ovId, ovTk);
        JET_CHECK(!capFail && capFail.Code() == Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(renderer.Render(scene, frameNum++, serial).status ==
                  RenderBackend::SubmitStatus::Submitted);
        JET_CHECK(renderer.LastContentStats().rendered == 1 && !backend.inner.lastDraws.empty());
        for (auto id : extra)
            JET_CHECK(renderer.ReleaseSelection(id, scope));
    }

    JET_CHECK(renderer.Shutdown());
}

JET_TEST(
    "US2 RenderCore and Renderer attribute failed used slot material across CPU and upload failures") {
    const std::uint32_t targetSlot = SecondUsedSlot(RendererCatalog{}.validView);
    JET_CHECK(targetSlot != Asset::kMaxMeshSlots);
    const std::uint32_t targetSec = SectionForSlot(RendererCatalog{}.validView, targetSlot);
    JET_CHECK(targetSec != Asset::kMaxMeshSections);

    {
        RendererCatalog cat;
        SelectiveFaultByteSource bytes;
        bytes.failRelativePath = cat.files[5].path;
        Asset::AssetSessionService assets{&bytes, 1, &cat.descriptor};
        Asset::AssetScope scope{};
        JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

        MutationBackend backend;
        auto surf = DefaultSurface();
        JET_CHECK(backend.LoadRenderSurface(surf));
        Renderer::SceneRenderer renderer;
        renderer.SetAssetService(&assets);
        JET_CHECK(renderer.Initialize(backend, surf));

        RenderCore::RenderSelectionId sel{};
        RenderCore::GpuSelectionTicket tk{};
        JET_CHECK(renderer.ReserveSelection(SpecFor(cat, cat.files[5].payload.id), scope, sel, tk));
        JET_CHECK(renderer.CommitSelection(tk));

        RenderCore::RenderScene scene{};
        scene.scope = scope;
        scene.items.push_back({1, Math::Mat4::Identity(), {{}, {}, sel}, scope});
        RenderCore::RenderContentObservation obs{};
        std::uint64_t serial = 0;
        for (int i = 0; i < 40; ++i) {
            JET_CHECK(assets.Pump());
            backend.inner.lastDraws.clear();
            (void)renderer.Render(scene, static_cast<std::uint64_t>(i + 1), serial);
            JET_CHECK(backend.inner.lastDraws.empty());
            JET_CHECK(renderer.QueryContent({scope, {{}, {}, sel}}, obs));
            if (obs.state == RenderCore::RenderContentState::Failed)
                break;
        }
        JET_CHECK(obs.state == RenderCore::RenderContentState::Failed);
        JET_CHECK(obs.failingSlot == targetSlot);
        JET_CHECK(obs.failingSection == targetSec);
        JET_CHECK(obs.failingMaterial == cat.files[5].payload.id);
        JET_CHECK(renderer.Shutdown());
    }

    {
        RendererCatalog cat;
        SelectiveFaultByteSource bytes;
        Asset::AssetSessionService assets{&bytes, 1, &cat.descriptor};
        Asset::AssetScope scope{};
        JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

        MutationBackend backend;
        backend.failNextTextureUpload = true;
        auto surf = DefaultSurface();
        JET_CHECK(backend.LoadRenderSurface(surf));
        Renderer::SceneRenderer renderer;
        renderer.SetAssetService(&assets);
        JET_CHECK(renderer.Initialize(backend, surf));

        auto spec = SpecFor(cat, cat.files[3].payload.id);
        spec.materials[0] = cat.files[2].payload.id;
        RenderCore::RenderSelectionId sel{};
        RenderCore::GpuSelectionTicket tk{};
        JET_CHECK(renderer.ReserveSelection(spec, scope, sel, tk));
        JET_CHECK(renderer.CommitSelection(tk));

        RenderCore::RenderScene scene{};
        scene.scope = scope;
        scene.items.push_back({1, Math::Mat4::Identity(), {{}, {}, sel}, scope});
        RenderCore::RenderContentObservation obs{};
        std::uint64_t serial = 0;
        for (int i = 0; i < 40; ++i) {
            JET_CHECK(assets.Pump());
            backend.inner.lastDraws.clear();
            (void)renderer.Render(scene, static_cast<std::uint64_t>(i + 1), serial);
            JET_CHECK(backend.inner.lastDraws.empty());
            JET_CHECK(renderer.QueryContent({scope, {{}, {}, sel}}, obs));
            if (obs.state == RenderCore::RenderContentState::Failed)
                break;
        }
        JET_CHECK(obs.state == RenderCore::RenderContentState::Failed);
        JET_CHECK(obs.failingSlot < spec.slotCount &&
                  obs.failingMaterial == spec.materials[obs.failingSlot] &&
                  obs.failingSection == SectionForSlot(cat.validView, obs.failingSlot));
        JET_CHECK(renderer.Shutdown());
    }
}

JET_TEST(
    "US2 Cold legacy pair on JETCOOK3 mesh rejects Unsupported without poisoning shared sectioned selection") {
    SelectiveFaultByteSource bytes;
    RendererCatalog cat;
    Asset::AssetSessionService assets{&bytes, 1, &cat.descriptor};
    Asset::AssetScope scope{};
    JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

    MutationBackend backend;
    auto surf = DefaultSurface();
    JET_CHECK(backend.LoadRenderSurface(surf));
    Renderer::SceneRenderer renderer;
    renderer.SetAssetService(&assets);
    JET_CHECK(renderer.Initialize(backend, surf));

    const RenderCore::RenderContent coldLegacy{cat.files[6].payload.id, cat.files[2].payload.id};
    RenderCore::RenderScene scene{};
    scene.scope = scope;
    scene.items.push_back({1, Math::Mat4::Identity(), coldLegacy, scope});

    RenderCore::RenderContentObservation coldObs{};
    std::uint64_t serial = 0;
    for (int i = 0; i < 40; ++i) {
        JET_CHECK(assets.Pump());
        (void)renderer.Render(scene, static_cast<std::uint64_t>(i + 1), serial);
        JET_CHECK(renderer.QueryContent({scope, coldLegacy}, coldObs));
        if (coldObs.state == RenderCore::RenderContentState::Failed)
            break;
    }
    JET_CHECK(coldObs.state == RenderCore::RenderContentState::Failed &&
              coldObs.code == Core::RuntimeResultCode::Unsupported);

    RenderCore::RenderSelectionId validSel{};
    RenderCore::GpuSelectionTicket tk{};
    JET_CHECK(
        renderer.ReserveSelection(SpecFor(cat, cat.files[3].payload.id), scope, validSel, tk));
    JET_CHECK(renderer.CommitSelection(tk));

    scene.items.clear();
    scene.items.push_back({2, Math::Mat4::Identity(), {{}, {}, validSel}, scope});
    for (int i = 0; i < 40; ++i) {
        JET_CHECK(assets.Pump());
        JET_CHECK(renderer.Render(scene, static_cast<std::uint64_t>(i + 50), serial).status ==
                  RenderBackend::SubmitStatus::Submitted);
        if (renderer.LastContentStats().rendered == 1)
            break;
    }
    JET_CHECK(renderer.LastContentStats().rendered == 1);
    RenderCore::RenderContentObservation validObs{};
    JET_CHECK(renderer.QueryContent({scope, {{}, {}, validSel}}, validObs));
    JET_CHECK(validObs.state == RenderCore::RenderContentState::Ready);

    JET_CHECK(renderer.Shutdown());
}
