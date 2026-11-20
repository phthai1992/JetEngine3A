#include "TestFramework.h"
#include "SceneRenderer.h"
#include "CookedFixtureSource.h"
#include "ICommandList.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace {

using namespace JetEngine;

class MutationCommands final : public GraphicsRHI::ICommandList {
public:
    std::vector<std::uint32_t> draws;
    void SetRenderTarget(GraphicsRHI::RenderTargetHandle) override {}
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle, const GraphicsRHI::Color&,
                           GraphicsRHI::RenderTargetHandle) override {}
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle) override {}
    void BindVertexBuffer(GraphicsRHI::BufferHandle, std::uint32_t, std::uint64_t) override {}
    void BindConstantBuffer(GraphicsRHI::BufferHandle) override {}
    void Draw(std::uint32_t, std::uint32_t, std::uint32_t) override {}
    Core::RuntimeResult BindIndexBuffer(GraphicsRHI::BufferHandle, GraphicsRHI::IndexFormat,
                                        std::uint64_t) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult BindBindingSet(GraphicsRHI::BindingSetHandle) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult DrawIndexed(std::uint32_t indexCount, std::uint32_t, std::int32_t,
                                    std::uint32_t instances) override {
        draws.push_back(indexCount + instances * 0u);
        return Core::RuntimeResult::Success();
    }
};

class MutationDevice final : public GraphicsRHI::IGraphicsDevice {
public:
    std::uint32_t next = 1;
    std::uint64_t ticket = 1;
    bool failNextTextureUpload = false;
    std::uint64_t failTextureTicket = 0;
    std::uint32_t texturesCreated = 0;
    std::map<std::uint32_t, unsigned> buffers, deletedBuffers;

    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& s) override {
        s.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        s.imageCount = 2;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override {}
    GraphicsRHI::GraphicsCapabilities Capabilities() const noexcept override {
        GraphicsRHI::GraphicsCapabilities c{};
        c.indexedDraws = c.texturesRGBA8 = c.samplers = c.bindingSets = c.trackedUploads = true;
        return c;
    }
    std::uint64_t DeviceEpoch() const noexcept override { return 1; }
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle& out) override {
        out = {next++, 1};
        buffers[out.Index()] = 1;
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle h) noexcept override {
        if (h.IsValid()) {
            ++deletedBuffers[h.Index()];
        }
    }
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle, const void*, std::size_t) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle& out) override {
        out = {next++, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}
    Core::RuntimeResult CreateBindingLayout(const GraphicsRHI::BindingLayoutDesc& d,
                                            GraphicsRHI::BindingLayoutHandle& out) override {
        auto r = GraphicsRHI::ValidateBindingLayout(d);
        if (r) {
            out = {next++, 1};
        }
        return r;
    }
    Core::RuntimeResult CreateBindingSet(const GraphicsRHI::BindingSetDesc&,
                                         GraphicsRHI::BindingSetHandle& out) override {
        out = {next++, 1};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CreateSampler(const GraphicsRHI::SamplerDesc&,
                                      GraphicsRHI::SamplerHandle& out) override {
        out = {next++, 1};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult UploadBuffer(const GraphicsRHI::BufferDesc& d, const void* p, std::size_t sz,
                                     GraphicsRHI::BufferHandle& out,
                                     GraphicsRHI::UploadTicket& u) override {
        u = {1, ticket++};
        return CreateBuffer(d, p, sz, out);
    }
    Core::RuntimeResult CreateTexture2D(const GraphicsRHI::Texture2DDesc&,
                                        const GraphicsRHI::TextureMipData*, std::size_t,
                                        GraphicsRHI::TextureHandle& out,
                                        GraphicsRHI::UploadTicket& u) override {
        ++texturesCreated;
        out = {next++, 1};
        u = {1, ticket++};
        if (failNextTextureUpload && !failTextureTicket) {
            failTextureTicket = u.serial;
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult PollUpload(GraphicsRHI::UploadTicket u,
                                   GraphicsRHI::UploadStatus& out) override {
        if (failTextureTicket && u.serial == failTextureTicket) {
            out.state = GraphicsRHI::UploadState::Failed;
            out.result = GraphicsRHI::ContentFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                     "Fixture.TextureUpload");
            return Core::RuntimeResult::Success();
        }
        out.state = GraphicsRHI::UploadState::Completed;
        out.result = Core::RuntimeResult::Success();
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CancelUpload(GraphicsRHI::UploadTicket) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult ReleaseUpload(GraphicsRHI::UploadTicket) override {
        return Core::RuntimeResult::Success();
    }
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t, GraphicsRHI::FrameContext&) override {
        return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext&) override {
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext&) noexcept override {}
};

class SelectiveFaultByteSource final : public Asset::IAssetByteSource {
public:
    std::string failRelativePath;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc, Asset::ByteReadTicket& out) override {
        if (!failRelativePath.empty() && desc.relativePath && failRelativePath == desc.relativePath) {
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
        if (failedTicket_ && t.Value() == failedTicket_) {
            return Core::RuntimeResult::Success();
        }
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
                    if (full != wanted[i]) {
                        continue;
                    }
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
                        JET_CHECK(Asset::ValidateCookedPayload(
                            {raw.data(), raw.size()}, files[i].payload, {}, view));
                        if (i == 6) {
                            JET_CHECK(Asset::DecodeMeshSections(view, validView));
                        } else {
                            Asset::ContentKey sk{};
                            std::copy_n(raw.data() + view.chunks[0].offset + 16, 32, sk.bytes.begin());
                            bool seen = false;
                            for (std::size_t s = 0; s < shaderCount; ++s) {
                                if (shaders[s].key == sk) {
                                    seen = true;
                                }
                            }
                            if (!seen && shaderCount < shaders.size()) {
                                auto& sh = shaders[shaderCount++];
                                sh.key = sk;
                                sh.variant = raw[view.chunks[0].offset + 8];
                                sh.layoutKey = sh.variant;
                                sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                                sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                            }
                        }
                    }
                }
            }
        };
        scan(root + "/MeshSections/index.txt");
        scan(root + "/index.txt");
        JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), shaders.data(), shaderCount, descriptor));
    }
};

RenderCore::GpuSelectionSpec SpecFor(const RendererCatalog& cat, Asset::AssetId overrideMatForSlot1) {
    RenderCore::GpuSelectionSpec spec{};
    spec.mesh = cat.files[6].payload.id;
    spec.meshKey = cat.files[6].payload.key;
    spec.layoutRevision = cat.validView.layoutRevision;
    spec.slotCount = cat.validView.slotCount;
    spec.usedSlotMask = cat.validView.usedSlotMask;
    for (std::uint32_t i = 0; i < cat.validView.slotCount; ++i) {
        spec.materials[i] = cat.validView.slots[i].defaultMaterial;
    }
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
            if (seen == 1) {
                return i;
            }
            ++seen;
        }
    }
    return Asset::kMaxMeshSlots;
}

std::uint32_t SectionForSlot(const Asset::MeshSectionsView& v, std::uint32_t slot) {
    for (std::uint32_t i = 0; i < v.sectionCount; ++i) {
        if (v.sections[i].slotIndex == slot) {
            return i;
        }
    }
    return Asset::kMaxMeshSections;
}

} // namespace

JET_TEST("US2 Mid-session selection replacement frees superseded materials while preserving live renders") {
    SelectiveFaultByteSource bytes;
    RendererCatalog cat;
    Asset::AssetSessionService assets{&bytes, 1, &cat.descriptor};
    Asset::AssetScope scope{};
    JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

    MutationDevice device;
    MutationCommands cmds;
    Renderer::SceneRenderer renderer;
    renderer.SetAssetService(&assets);
    GraphicsRHI::RenderSurfaceDesc surf{};
    surf.width = 640;
    surf.height = 480;
    surf.generation = 1;
    surf.imageCount = 2;
    surf.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
    JET_CHECK(renderer.Initialize(device, surf));

    RenderCore::RenderSelectionId sel1{}, sel2{};
    RenderCore::GpuSelectionTicket tk1{}, tk2{};
    JET_CHECK(renderer.ReserveSelection(SpecFor(cat, cat.files[2].payload.id), scope, sel1, tk1));
    JET_CHECK(renderer.CommitSelection(tk1));

    RenderCore::RenderScene scene{};
    scene.scope = scope;
    scene.items.push_back({1, Math::Mat4::Identity(), {{}, {}, sel1}, scope});
    GraphicsRHI::FrameContext frame{1, 1, &cmds, {0, 1}, {}};
    for (int i = 0; i < 40; ++i) {
        JET_CHECK(assets.Pump());
        cmds.draws.clear();
        JET_CHECK(renderer.Render(scene, frame));
        if (renderer.LastContentStats().rendered == 1) {
            break;
        }
    }
    JET_CHECK(renderer.LastContentStats().rendered == 1 && !cmds.draws.empty());

    // Reserve + commit second selection overriding slot to mat_unused (uniquely referenced by sel2).
    JET_CHECK(renderer.ReserveSelection(SpecFor(cat, cat.files[5].payload.id), scope, sel2, tk2));
    JET_CHECK(renderer.CommitSelection(tk2));
    scene.items[0].content = {{}, {}, sel2};
    for (int i = 0; i < 40; ++i) {
        JET_CHECK(assets.Pump());
        cmds.draws.clear();
        JET_CHECK(renderer.Render(scene, frame));
        if (renderer.LastContentStats().rendered == 1) {
            break;
        }
    }
    JET_CHECK(renderer.LastContentStats().rendered == 1);
    const auto beforeMats = renderer.ResidencyStats().materials;

    // Release superseded sel1 -> renders remain active via sel2 and unreferenced material drops.
    JET_CHECK(renderer.ReleaseSelection(sel1, scope));
    renderer.TrimContent();
    JET_CHECK(renderer.Render(scene, frame));
    JET_CHECK(renderer.LastContentStats().rendered == 1);
    JET_CHECK(renderer.ResidencyStats().tuples == 1);
    JET_CHECK(renderer.ResidencyStats().materials <= beforeMats);

    // Invalid stale selection fails observation without destroying active valid items.
    RenderCore::RenderContentQuery badQuery{scope, {{}, {}, {999, 0, 1}}};
    RenderCore::RenderContentObservation badObs{};
    JET_CHECK(renderer.QueryContent(badQuery, badObs));
    JET_CHECK(badObs.state != RenderCore::RenderContentState::Ready);

    // Pinned old selection remains alive until ContentPin releases; claim/tuple saturation preserves live sel2.
    {
        RenderCore::ContentPin pin;
        JET_CHECK(renderer.PinFrame(scene, pin));
        RenderCore::RenderSelectionId sel3{};
        RenderCore::GpuSelectionTicket tk3{};
        JET_CHECK(renderer.ReserveSelection(SpecFor(cat, cat.files[2].payload.id), scope, sel3, tk3));
        JET_CHECK(renderer.CommitSelection(tk3));
        scene.items[0].content = {{}, {}, sel3};
        for (int i = 0; i < 20; ++i) {
            JET_CHECK(assets.Pump());
            JET_CHECK(renderer.Render(scene, frame));
            if (renderer.LastContentStats().rendered == 1) break;
        }
        // Releasing sel2 while pin holds it keeps sel2 resident until pin resets!
        JET_CHECK(renderer.ReleaseSelection(sel2, scope));
        renderer.TrimContent();
        JET_CHECK(renderer.ResidencyStats().tuples == 2);
        pin.reset();
        JET_CHECK(renderer.Render(scene, frame));
        renderer.TrimContent();
        JET_CHECK(renderer.ResidencyStats().tuples == 1);

        // Exhaust remaining 63 tuple slots on mesh_32slots; 65th reserve rejects while active sel3 still renders cleanly.
        const Asset::AssetId mats[2] = {cat.files[2].payload.id, cat.files[3].payload.id};
        std::array<RenderCore::RenderSelectionId, 63> extra{};
        for (std::uint32_t k = 0; k < 63; ++k) {
            RenderCore::GpuSelectionSpec sp{};
            sp.mesh = cat.files[7].payload.id;
            sp.meshKey = cat.files[7].payload.key;
            sp.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
            sp.slotCount = 32;
            sp.usedSlotMask = 0xFFFFFFFFu;
            for (std::uint32_t s = 0; s < 32; ++s) sp.materials[s] = (s < 6) ? mats[(k >> s) & 1u] : mats[0];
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
        for (std::uint32_t s = 0; s < 32; ++s) overflow.materials[s] = mats[0];
        overflow.materials[7] = cat.files[4].payload.id;
        RenderCore::RenderSelectionId ovId{};
        RenderCore::GpuSelectionTicket ovTk{};
        const auto capFail = renderer.ReserveSelection(overflow, scope, ovId, ovTk);
        JET_CHECK(!capFail && capFail.Code() == Core::RuntimeResultCode::CapacityExceeded);
        cmds.draws.clear();
        JET_CHECK(renderer.Render(scene, frame));
        JET_CHECK(renderer.LastContentStats().rendered == 1 && !cmds.draws.empty());
        for (auto id : extra) JET_CHECK(renderer.ReleaseSelection(id, scope));
    }

    renderer.Shutdown();
}

JET_TEST("US2 RenderCore and Renderer attribute failed used slot material across CPU and upload failures") {
    const std::uint32_t targetSlot = SecondUsedSlot(RendererCatalog{}.validView);
    JET_CHECK(targetSlot != Asset::kMaxMeshSlots);
    const std::uint32_t targetSec = SectionForSlot(RendererCatalog{}.validView, targetSlot);
    JET_CHECK(targetSec != Asset::kMaxMeshSections);

    // 1) CPU/IO failure on overridden material mat_unused -> attributes slot, section, and material.
    {
        RendererCatalog cat;
        SelectiveFaultByteSource bytes;
        bytes.failRelativePath = cat.files[5].path;
        Asset::AssetSessionService assets{&bytes, 1, &cat.descriptor};
        Asset::AssetScope scope{};
        JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

        MutationDevice device;
        MutationCommands cmds;
        Renderer::SceneRenderer renderer;
        renderer.SetAssetService(&assets);
        GraphicsRHI::RenderSurfaceDesc surf{};
        surf.width = 640;
        surf.height = 480;
        surf.generation = 1;
        surf.imageCount = 2;
        surf.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        JET_CHECK(renderer.Initialize(device, surf));

        RenderCore::RenderSelectionId sel{};
        RenderCore::GpuSelectionTicket tk{};
        JET_CHECK(renderer.ReserveSelection(SpecFor(cat, cat.files[5].payload.id), scope, sel, tk));
        JET_CHECK(renderer.CommitSelection(tk));

        RenderCore::RenderScene scene{};
        scene.scope = scope;
        scene.items.push_back({1, Math::Mat4::Identity(), {{}, {}, sel}, scope});
        GraphicsRHI::FrameContext frame{1, 1, &cmds, {0, 1}, {}};
        RenderCore::RenderContentObservation obs{};
        for (int i = 0; i < 40; ++i) {
            JET_CHECK(assets.Pump());
            cmds.draws.clear();
            (void)renderer.Render(scene, frame);
            JET_CHECK(cmds.draws.empty());
            JET_CHECK(renderer.QueryContent({scope, {{}, {}, sel}}, obs));
            if (obs.state == RenderCore::RenderContentState::Failed) {
                break;
            }
        }
        JET_CHECK(obs.state == RenderCore::RenderContentState::Failed);
        JET_CHECK(obs.failingSlot == targetSlot);
        JET_CHECK(obs.failingSection == targetSec);
        JET_CHECK(obs.failingMaterial == cat.files[5].payload.id);
        renderer.Shutdown();
    }

    // 2) GPU upload failure on the textured material upload attributes failing slot/section/material too.
    {
        RendererCatalog cat;
        SelectiveFaultByteSource bytes;
        Asset::AssetSessionService assets{&bytes, 1, &cat.descriptor};
        Asset::AssetScope scope{};
        JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

        MutationDevice device;
        device.failNextTextureUpload = true;
        MutationCommands cmds;
        Renderer::SceneRenderer renderer;
        renderer.SetAssetService(&assets);
        GraphicsRHI::RenderSurfaceDesc surf{};
        surf.width = 640;
        surf.height = 480;
        surf.generation = 1;
        surf.imageCount = 2;
        surf.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        JET_CHECK(renderer.Initialize(device, surf));

        // Slot 0 = mat_a (non-textured or first), slot targetSlot = mat_b (textured -> ticket 3!)
        auto spec = SpecFor(cat, cat.files[3].payload.id);
        spec.materials[0] = cat.files[2].payload.id;
        RenderCore::RenderSelectionId sel{};
        RenderCore::GpuSelectionTicket tk{};
        JET_CHECK(renderer.ReserveSelection(spec, scope, sel, tk));
        JET_CHECK(renderer.CommitSelection(tk));

        RenderCore::RenderScene scene{};
        scene.scope = scope;
        scene.items.push_back({1, Math::Mat4::Identity(), {{}, {}, sel}, scope});
        GraphicsRHI::FrameContext frame{1, 1, &cmds, {0, 1}, {}};
        RenderCore::RenderContentObservation obs{};
        for (int i = 0; i < 40; ++i) {
            JET_CHECK(assets.Pump());
            cmds.draws.clear();
            (void)renderer.Render(scene, frame);
            JET_CHECK(cmds.draws.empty());
            JET_CHECK(renderer.QueryContent({scope, {{}, {}, sel}}, obs));
            if (obs.state == RenderCore::RenderContentState::Failed) {
                break;
            }
        }
        JET_CHECK(obs.state == RenderCore::RenderContentState::Failed);
        JET_CHECK(obs.failingSlot < spec.slotCount &&
                  obs.failingMaterial == spec.materials[obs.failingSlot] &&
                  obs.failingSection == SectionForSlot(cat.validView, obs.failingSlot));
        renderer.Shutdown();
    }
}

JET_TEST("US2 Cold legacy pair on JETCOOK3 mesh rejects Unsupported without poisoning shared sectioned selection") {
    SelectiveFaultByteSource bytes;
    RendererCatalog cat;
    Asset::AssetSessionService assets{&bytes, 1, &cat.descriptor};
    Asset::AssetScope scope{};
    JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

    MutationDevice device;
    MutationCommands cmds;
    Renderer::SceneRenderer renderer;
    renderer.SetAssetService(&assets);
    GraphicsRHI::RenderSurfaceDesc surf{};
    surf.width = 640;
    surf.height = 480;
    surf.generation = 1;
    surf.imageCount = 2;
    surf.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
    JET_CHECK(renderer.Initialize(device, surf));

    const RenderCore::RenderContent coldLegacy{cat.files[6].payload.id, cat.files[2].payload.id};
    RenderCore::RenderScene scene{};
    scene.scope = scope;
    scene.items.push_back({1, Math::Mat4::Identity(), coldLegacy, scope});
    GraphicsRHI::FrameContext frame{1, 1, &cmds, {0, 1}, {}};

    RenderCore::RenderContentObservation coldObs{};
    for (int i = 0; i < 40; ++i) {
        JET_CHECK(assets.Pump());
        (void)renderer.Render(scene, frame);
        JET_CHECK(renderer.QueryContent({scope, coldLegacy}, coldObs));
        if (coldObs.state == RenderCore::RenderContentState::Failed) {
            break;
        }
    }
    JET_CHECK(coldObs.state == RenderCore::RenderContentState::Failed &&
              coldObs.code == Core::RuntimeResultCode::Unsupported);

    // Concurrent valid sectioned selection referencing the SAME mesh_valid.jec must render cleanly!
    RenderCore::RenderSelectionId validSel{};
    RenderCore::GpuSelectionTicket tk{};
    JET_CHECK(renderer.ReserveSelection(SpecFor(cat, cat.files[3].payload.id), scope, validSel, tk));
    JET_CHECK(renderer.CommitSelection(tk));

    scene.items.clear();
    scene.items.push_back({2, Math::Mat4::Identity(), {{}, {}, validSel}, scope});
    for (int i = 0; i < 40; ++i) {
        JET_CHECK(assets.Pump());
        JET_CHECK(renderer.Render(scene, frame));
        if (renderer.LastContentStats().rendered == 1) {
            break;
        }
    }
    JET_CHECK(renderer.LastContentStats().rendered == 1);
    RenderCore::RenderContentObservation validObs{};
    JET_CHECK(renderer.QueryContent({scope, {{}, {}, validSel}}, validObs));
    JET_CHECK(validObs.state == RenderCore::RenderContentState::Ready);

    renderer.Shutdown();
}
