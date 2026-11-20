#include "CookedFixtureSource.h"
#include "EngineRuntime.h"
#include "GameFrameworkTestFixture.h"
#include "MeshSections.h"
#include "PlayComponentTestFixture.h"
#include "PlayLevel.h"
#include "StaticMeshComponent.h"
#include "TestFramework.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;

struct OverrideFixtureCatalog final {
    std::array<std::string, 11> paths{};
    std::array<Asset::CookedFileDesc, 11> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::ProjectContentDesc descriptor{};
    Asset::MeshSectionsView validView{};
    Asset::MeshSectionsView mesh32View{};

    OverrideFixtureCatalog() {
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
        const auto parseIndex = [&](const std::string& indexPath) {
            std::ifstream idx(indexPath);
            std::string rel, id, key, digest;
            unsigned kind = 0;
            std::uint64_t size = 0;
            while (idx >> rel >> kind >> id >> key >> digest >> size) {
                for (std::size_t i = 0; i < wanted.size(); ++i) {
                    if (rel != wanted[i]) {
                        continue;
                    }
                    paths[i] = "Cooked/" + rel;
                    files[i].path = paths[i].c_str();
                    JET_CHECK(Asset::TryParseAssetId(id, files[i].payload.id));
                    JET_CHECK(Asset::TryParseContentKey(key, files[i].payload.key));
                    JET_CHECK(Asset::TryParseContentKey(digest, files[i].payload.digest));
                    files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
                    files[i].payload.byteSize = size;
                    if (kind == 3 || i == 6 || i == 7) {
                        std::ifstream in(root + "/" + rel, std::ios::binary);
                        std::vector<std::uint8_t> raw{std::istreambuf_iterator<char>(in), {}};
                        Asset::CookedPayloadView view{};
                        JET_CHECK(Asset::ValidateCookedPayload(
                            {raw.data(), raw.size()}, files[i].payload, {}, view));
                        if (i == 6) {
                            JET_CHECK(Asset::DecodeMeshSections(view, validView));
                        } else if (i == 7) {
                            JET_CHECK(Asset::DecodeMeshSections(view, mesh32View));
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
        parseIndex(root + "/MeshSections/index.txt");
        parseIndex(root + "/index.txt");
        for (const auto& f : files) {
            JET_CHECK(f.payload.id.IsValid());
        }
        JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), shaders.data(), shaderCount, descriptor));
    }

    Asset::AssetId TexA() const noexcept { return files[0].payload.id; }
    Asset::AssetId TexB() const noexcept { return files[1].payload.id; }
    Asset::AssetId MatA() const noexcept { return files[2].payload.id; }
    Asset::AssetId MatB() const noexcept { return files[3].payload.id; }
    Asset::AssetId MatC() const noexcept { return files[4].payload.id; }
    Asset::AssetId MatUnused() const noexcept { return files[5].payload.id; }
    Asset::AssetId MeshValid() const noexcept { return files[6].payload.id; }
    Asset::AssetId Mesh32() const noexcept { return files[7].payload.id; }
    Asset::AssetId LegacyMesh() const noexcept { return files[8].payload.id; }
    Asset::AssetId LegacyMat() const noexcept { return files[9].payload.id; }
    const char* MatBPath() const noexcept { return files[3].path; }
};

PlayMeshSectionsSettings BuildSettings(const Asset::CookedFileDesc& meshFile,
                                       const Asset::MeshSectionsView& view,
                                       bool setModelNode = false,
                                       Asset::AssetId modelMat = {}) {
    PlayMeshSectionsSettings s{};
    s.mesh = meshFile.payload.id;
    s.meshKey = meshFile.payload.key;
    s.layoutRevision = view.layoutRevision;
    s.slotCount = view.slotCount;
    s.usedSlotMask = view.usedSlotMask;
    for (std::uint32_t i = 0; i < view.slotCount; ++i) {
        s.slotKeys[i] = view.slots[i].key;
        s.baseMaterials[i] = view.slots[i].defaultMaterial;
    }
    if (setModelNode && view.slotCount > 0) {
        s.modelNodeMask = 1u;
        s.baseMaterials[0] = modelMat;
    }
    return s;
}

class FaultyByteSource final : public Asset::IAssetByteSource {
public:
    std::string failRelativePath;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc, Asset::ByteReadTicket& output) override {
        if (!failRelativePath.empty() && desc.relativePath && failRelativePath == desc.relativePath) {
            failTicket_ = nextTicket_++;
            output = MakeTicket(failTicket_, 1);
            return Core::RuntimeResult::Success();
        }
        Asset::ByteReadTicket inner{};
        auto r = inner_.BeginRead(desc, inner);
        if (!r) {
            return r;
        }
        output = inner;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket ticket, Asset::ByteReadCompletion& output) override {
        if (failTicket_ && ticket.Value() == failTicket_) {
            output.state = Asset::ByteReadState::Failed;
            output.result = Core::RuntimeResult::Failure(
                Core::RuntimeResultCode::IoFailure, "Fixture.FaultySource", "Injected read failure.");
            output.bytes = {};
            return Core::RuntimeResult::Success();
        }
        return inner_.Poll(ticket, output);
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket ticket) override {
        if (failTicket_ && ticket.Value() == failTicket_) {
            return Core::RuntimeResult::Success();
        }
        return inner_.Cancel(ticket);
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket ticket) override {
        if (failTicket_ && ticket.Value() == failTicket_) {
            failTicket_ = 0;
            return Core::RuntimeResult::Success();
        }
        return inner_.Release(ticket);
    }

private:
    JetEngine::Tests::CookedFixtureSource inner_;
    std::uint64_t nextTicket_ = 100;
    std::uint64_t failTicket_ = 0;
};

class IndexedCmds final : public GraphicsRHI::ICommandList {
public:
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
    Core::RuntimeResult DrawIndexed(std::uint32_t, std::uint32_t, std::int32_t, std::uint32_t) override {
        return Core::RuntimeResult::Success();
    }
};

class IndexedTestDevice final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        surface.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        loadedGen_ = surface.generation;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t gen) noexcept override {
        if (gen == loadedGen_) {
            loadedGen_ = 0;
        }
    }
    GraphicsRHI::GraphicsCapabilities Capabilities() const noexcept override {
        GraphicsRHI::GraphicsCapabilities caps{};
        caps.indexedDraws = caps.texturesRGBA8 = caps.samplers = caps.bindingSets = caps.trackedUploads = true;
        return caps;
    }
    std::uint64_t DeviceEpoch() const noexcept override { return 1; }
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle& out) override {
        out = {nextHandle_++, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle, const void*, std::size_t) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle& out) override {
        out = {nextHandle_++, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}
    Core::RuntimeResult CreateBindingLayout(const GraphicsRHI::BindingLayoutDesc& d,
                                            GraphicsRHI::BindingLayoutHandle& out) override {
        auto r = GraphicsRHI::ValidateBindingLayout(d);
        if (r) {
            out = {nextHandle_++, 1};
        }
        return r;
    }
    Core::RuntimeResult CreateBindingSet(const GraphicsRHI::BindingSetDesc&,
                                         GraphicsRHI::BindingSetHandle& out) override {
        out = {nextHandle_++, 1};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CreateSampler(const GraphicsRHI::SamplerDesc&,
                                      GraphicsRHI::SamplerHandle& out) override {
        out = {nextHandle_++, 1};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult UploadBuffer(const GraphicsRHI::BufferDesc& d, const void* p, std::size_t sz,
                                     GraphicsRHI::BufferHandle& out,
                                     GraphicsRHI::UploadTicket& ticket) override {
        ticket = {1, nextTicket_++};
        return CreateBuffer(d, p, sz, out);
    }
    Core::RuntimeResult CreateTexture2D(const GraphicsRHI::Texture2DDesc&,
                                        const GraphicsRHI::TextureMipData*, std::size_t,
                                        GraphicsRHI::TextureHandle& out,
                                        GraphicsRHI::UploadTicket& ticket) override {
        out = {nextHandle_++, 1};
        ticket = {1, nextTicket_++};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult PollUpload(GraphicsRHI::UploadTicket, GraphicsRHI::UploadStatus& out) override {
        out.state = GraphicsRHI::UploadState::Completed;
        out.result = Core::RuntimeResult::Success();
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CancelUpload(GraphicsRHI::UploadTicket) override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult ReleaseUpload(GraphicsRHI::UploadTicket) override { return Core::RuntimeResult::Success(); }
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t frameNumber,
                                                  GraphicsRHI::FrameContext& out) override {
        if (!loadedGen_) {
            return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
        }
        out.surfaceGeneration = loadedGen_;
        out.deviceEpoch = 1;
        out.frameNumber = frameNumber;
        out.commandList = &cmds_;
        out.renderTarget = {1, 1};
        return {GraphicsRHI::FrameAcquireStatus::Ready, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        frame.Invalidate();
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override { frame.Invalidate(); }

private:
    IndexedCmds cmds_;
    std::uint32_t nextHandle_ = 1;
    std::uint64_t nextTicket_ = 1;
    std::uint64_t loadedGen_ = 0;
};

struct IndexedHarness final {
    IndexedTestDevice device;
    ComponentScenario s;
    Core::Owned<EngineRuntime::IGameInstanceSource> appSource;
    std::unique_ptr<EngineRuntime::EngineRuntime> runtime;

    ~IndexedHarness() {
        if (runtime) {
            (void)runtime->FinalizeShutdown();
        }
    }

    Core::RuntimeResult Open(Asset::IAssetByteSource& bytes,
                             const Asset::ProjectContentDesc& content,
                             const PlayLimits& limits = {},
                             std::uint64_t session = 9200) {
        componentSeed = &s;
        s.configure = +[](PlayTypeRegistry& t) { return t.RegisterComponent<StaticMeshComponent>(); };
        auto r = CreatePlayApplication(&MakeComponentGame, limits, appSource);
        if (!r) {
            return r;
        }
        runtime = std::make_unique<EngineRuntime::EngineRuntime>(
            device, *appSource, session, EngineRuntime::RuntimeFailureInjection{}, &bytes, &content);
        r = runtime->Initialize({});
        if (!r) {
            return r;
        }
        GraphicsRHI::RenderSurfaceDesc surf{};
        surf.width = 640;
        surf.height = 480;
        surf.generation = 1;
        surf.imageCount = 2;
        surf.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        return runtime->LoadRenderSurface(Application::ReloadReason::InitialLoad, surf);
    }

    Core::RuntimeResult StepAndRender() {
        auto r = runtime->Tick(0.016, {});
        if (!r) {
            return r;
        }
        return runtime->RenderFrame();
    }

    Core::RuntimeResult Close() {
        return runtime ? runtime->FinalizeShutdown() : Core::RuntimeResult::Success();
    }
};

template <class Fn>
void WithMesh(PlayObject& owner, PlayComponentRef ref, Fn&& fn) {
    auto found = owner.FindComponent<StaticMeshComponent>(ref);
    JET_CHECK(found && found.borrow);
    JET_CHECK(found.borrow.Use([&](StaticMeshComponent& mesh) -> Core::RuntimeResult {
        fn(mesh);
        return Core::RuntimeResult::Success();
    }));
}

std::uint32_t FindUnusedSlot(const Asset::MeshSectionsView& v) {
    for (std::uint32_t i = 0; i < v.slotCount; ++i) {
        if ((v.usedSlotMask & (1u << i)) == 0u) {
            return i;
        }
    }
    return Asset::kMaxMeshSlots;
}

std::uint32_t FindFirstUsedSlot(const Asset::MeshSectionsView& v, std::uint32_t nth = 0) {
    std::uint32_t seen = 0;
    for (std::uint32_t i = 0; i < v.slotCount; ++i) {
        if ((v.usedSlotMask & (1u << i)) != 0u) {
            if (seen == nth) {
                return i;
            }
            ++seen;
        }
    }
    return Asset::kMaxMeshSlots;
}

std::uint32_t FindFirstSectionForSlot(const Asset::MeshSectionsView& v, std::uint32_t slotIndex) {
    for (std::uint32_t i = 0; i < v.sectionCount; ++i) {
        if (v.sections[i].slotIndex == slotIndex) {
            return i;
        }
    }
    return Asset::kMaxMeshSections;
}

} // namespace

JET_TEST("US2 GetSlotStates enforces bounded copy semantics and leaves rejected buffers untouched") {
    JetEngine::Tests::CookedFixtureSource bytes;
    OverrideFixtureCatalog cat;
    IndexedHarness h;
    auto settings = BuildSettings(cat.files[6], cat.validView, true, cat.MatC());
    struct Ctx {
        PlayMeshSectionsSettings settings;
        OverrideFixtureCatalog* cat;
        bool verified = false;
    } ctx{settings, &cat, false};
    h.s.context = &ctx;
    h.s.compose = +[](ComponentBuilder& b, ComponentScenario& sc) {
        auto* c = static_cast<Ctx*>(sc.context);
        auto empty = b.AddComponent<StaticMeshComponent>({"empty"});
        if (!empty) {
            return empty.result;
        }
        sc.b = empty.component;
        auto sec = b.AddComponent<StaticMeshComponent>({"sec"}, c->settings);
        sc.a = sec.component;
        return sec.result;
    };
    h.s.start = +[](PlayObject& owner, ComponentScenario& sc) {
        auto* c = static_cast<Ctx*>(sc.context);
        WithMesh(owner, sc.b, [&](StaticMeshComponent& empty) {
            const auto res = empty.GetSlotStates(nullptr, 0);
            JET_CHECK(res && res.required == 0 && res.written == 0);
        });
        const std::uint32_t slotCount = c->cat->validView.slotCount;
        JET_CHECK(slotCount >= 2);
        WithMesh(owner, sc.a, [&](StaticMeshComponent& sec) {
            const auto badPtr = sec.GetSlotStates(nullptr, 1);
            JET_CHECK(!badPtr && badPtr.result.Code() == Core::RuntimeResultCode::InvalidArgument &&
                      badPtr.written == 0);

            const auto probe = sec.GetSlotStates(nullptr, 0);
            JET_CHECK(!probe && probe.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                      probe.required == slotCount && probe.written == 0);

            std::array<PlayMaterialSlotState, Asset::kMaxMeshSlots> small{};
            small[0].origin = PlayMaterialOverrideOrigin::InstanceOverride;
            small[0].baseMaterial = c->cat->MatUnused();
            small[0].used = true;
            const auto undersized = sec.GetSlotStates(small.data(), 1);
            JET_CHECK(!undersized &&
                      undersized.result.Code() == Core::RuntimeResultCode::CapacityExceeded &&
                      undersized.required == slotCount && undersized.written == 0);
            JET_CHECK(small[0].origin == PlayMaterialOverrideOrigin::InstanceOverride &&
                      small[0].baseMaterial == c->cat->MatUnused());

            std::array<PlayMaterialSlotState, Asset::kMaxMeshSlots> full{};
            const auto ok = sec.GetSlotStates(full.data(), slotCount);
            JET_CHECK(ok && ok.required == slotCount && ok.written == slotCount);
            for (std::uint32_t i = 0; i < slotCount; ++i) {
                PlayMaterialSlotState single{};
                JET_CHECK(sec.GetSlotState(i, single));
                JET_CHECK(full[i].key == single.key &&
                          full[i].baseMaterial == single.baseMaterial &&
                          full[i].effectiveMaterial == single.effectiveMaterial &&
                          full[i].origin == single.origin &&
                          full[i].used == single.used);
            }
            JET_CHECK(full[0].origin == PlayMaterialOverrideOrigin::ModelNode &&
                      full[0].effectiveMaterial == c->cat->MatC());
            JET_CHECK(full[1].origin == PlayMaterialOverrideOrigin::MeshDefault);

            // Wrong thread read leaves output untouched.
            std::thread([&] {
                PlayMaterialSlotState untouched{};
                untouched.baseMaterial = c->cat->MatUnused();
                const auto thr = sec.GetSlotStates(&untouched, 1);
                JET_CHECK(!thr && thr.result.Code() == Core::RuntimeResultCode::ThreadViolation &&
                          thr.written == 0 && untouched.baseMaterial == c->cat->MatUnused());
            }).join();
        });
        c->verified = true;
        return Core::RuntimeResult::Success();
    };

    JET_CHECK(h.Open(bytes, cat.descriptor));
    JET_CHECK(h.StepAndRender());
    JET_CHECK(ctx.verified);
    JET_CHECK(h.Close());
}

JET_TEST("US2 Slot override, batch atomicity, reset origin, and clear restore exact baselines") {
    JetEngine::Tests::CookedFixtureSource bytes;
    OverrideFixtureCatalog cat;
    IndexedHarness h;
    auto settings = BuildSettings(cat.files[6], cat.validView, true, cat.MatB());
    struct Ctx {
        PlayMeshSectionsSettings settings;
        OverrideFixtureCatalog* cat;
        bool verified = false;
    } ctx{settings, &cat, false};
    h.s.context = &ctx;
    h.s.compose = +[](ComponentBuilder& b, ComponentScenario& sc) {
        auto* c = static_cast<Ctx*>(sc.context);
        auto sec = b.AddComponent<StaticMeshComponent>({"sec"}, c->settings);
        sc.a = sec.component;
        return sec.result;
    };
    h.s.start = +[](PlayObject& owner, ComponentScenario& sc) {
        auto* c = static_cast<Ctx*>(sc.context);
        const std::uint32_t s0 = FindFirstUsedSlot(c->cat->validView, 0);
        const std::uint32_t s1 = FindFirstUsedSlot(c->cat->validView, 1);
        JET_CHECK(s0 != Asset::kMaxMeshSlots && s1 != Asset::kMaxMeshSlots);
        const auto key0 = c->cat->validView.slots[s0].key;
        const auto key1 = c->cat->validView.slots[s1].key;

        WithMesh(owner, sc.a, [&](StaticMeshComponent& sec) {
            PlayMeshSectionsStatus st0{};
            JET_CHECK(sec.GetSectionedMeshStatus(st0) && st0.selection.IsValid());

            const auto badSlot = sec.SetMaterialOverride("missing_slot_xyz", c->cat->MatC());
            JET_CHECK(!badSlot && badSlot.Code() == Core::RuntimeResultCode::NotFound);

            Asset::AssetId notCatalog{};
            notCatalog.bytes[0] = 0xAA;
            const auto badMat = sec.SetMaterialOverride(key0.View(), notCatalog);
            JET_CHECK(!badMat);

            PlayMeshSectionsStatus st1{};
            JET_CHECK(sec.GetSectionedMeshStatus(st1) && st1.selection == st0.selection &&
                      st1.instanceOverrideMask == 0u);

            PlayMaterialOverrideBatch dupBatch{};
            dupBatch.entries[0] = {key0, c->cat->MatC()};
            dupBatch.entries[1] = {key0, c->cat->MatA()};
            dupBatch.count = 2;
            JET_CHECK(!sec.SetMaterialOverrides(dupBatch));

            PlayMaterialOverrideBatch unkBatch{};
            unkBatch.entries[0] = {key0, c->cat->MatC()};
            JET_CHECK(Asset::TryMakeMeshSlotKey("no_such_slot", unkBatch.entries[1].key));
            unkBatch.entries[1].material = c->cat->MatC();
            unkBatch.count = 2;
            JET_CHECK(!sec.SetMaterialOverrides(unkBatch));

            std::array<PlayMaterialSlotState, Asset::kMaxMeshSlots> states{};
            const auto list0 = sec.GetSlotStates(states.data(), states.size());
            JET_CHECK(list0 && list0.written == c->cat->validView.slotCount);
            JET_CHECK(states[s0].origin == PlayMaterialOverrideOrigin::ModelNode &&
                      states[s0].effectiveMaterial == c->cat->MatB());

            PlayMaterialOverrideBatch okBatch{};
            okBatch.entries[0] = {key0, c->cat->MatC()};
            okBatch.entries[1] = {key1, c->cat->MatUnused()};
            okBatch.count = 2;
            JET_CHECK(sec.SetMaterialOverrides(okBatch));

            const auto list1 = sec.GetSlotStates(states.data(), states.size());
            JET_CHECK(list1);
            JET_CHECK(states[s0].origin == PlayMaterialOverrideOrigin::InstanceOverride &&
                      states[s0].effectiveMaterial == c->cat->MatC() &&
                      states[s0].baseMaterial == c->cat->MatB());
            JET_CHECK(states[s1].origin == PlayMaterialOverrideOrigin::InstanceOverride &&
                      states[s1].effectiveMaterial == c->cat->MatUnused());

            JET_CHECK(!sec.ResetMaterialOverride("missing_slot_xyz"));
            JET_CHECK(sec.FindSlotState(key0.View(), states[0]) &&
                      states[0].origin == PlayMaterialOverrideOrigin::InstanceOverride);

            JET_CHECK(sec.ResetMaterialOverride(key0.View()));
            JET_CHECK(sec.FindSlotState(key0.View(), states[0]) &&
                      states[0].origin == PlayMaterialOverrideOrigin::ModelNode &&
                      states[0].effectiveMaterial == c->cat->MatB());
            JET_CHECK(sec.FindSlotState(key1.View(), states[0]) &&
                      states[0].origin == PlayMaterialOverrideOrigin::InstanceOverride &&
                      states[0].effectiveMaterial == c->cat->MatUnused());

            JET_CHECK(sec.ClearMaterialOverrides());
            const auto list2 = sec.GetSlotStates(states.data(), states.size());
            JET_CHECK(list2);
            JET_CHECK(states[s0].origin == PlayMaterialOverrideOrigin::ModelNode &&
                      states[s0].effectiveMaterial == c->cat->MatB());
            JET_CHECK(states[s1].origin == PlayMaterialOverrideOrigin::MeshDefault &&
                      states[s1].effectiveMaterial == c->cat->validView.slots[s1].defaultMaterial);
        });
        c->verified = true;
        return Core::RuntimeResult::Success();
    };

    JET_CHECK(h.Open(bytes, cat.descriptor));
    JET_CHECK(h.StepAndRender());
    JET_CHECK(ctx.verified);
    JET_CHECK(h.Close());
}

JET_TEST("US2 64-tuple logical cap includes prepared, hidden, Ending, and ignores identical tuples") {
    JetEngine::Tests::CookedFixtureSource bytes;
    OverrideFixtureCatalog cat;
    // Part A: Initial prepared 65th distinct tuple at startup rejects CapacityExceeded in PrepareAdapter.
    {
        struct PreparedCapGame final : PlayGame {
            const OverrideFixtureCatalog* cat = nullptr;
            unsigned* ownerIdx = nullptr;
            PreparedCapGame(const OverrideFixtureCatalog* c, unsigned* o) : cat(c), ownerIdx(o) {}
            Core::RuntimeResult OnConfigure(PlayTypeRegistry& t) override {
                auto r = t.Register<ComponentOwner>();
                return r ? t.RegisterComponent<StaticMeshComponent>() : r;
            }
            Core::RuntimeResult OnLevelSetup(PlayWorld w) override {
                for (int o = 0; o < 3; ++o) {
                    auto made = w.Create<ComponentOwner>({}, *componentSeed);
                    if (!made) return made.result;
                }
                return Core::RuntimeResult::Success();
            }
        };
        static const OverrideFixtureCatalog* gCapCat = nullptr;
        static unsigned gOwnerIdx = 0;
        gCapCat = &cat;
        gOwnerIdx = 0;

        ComponentScenario sPrep;
        sPrep.compose = +[](ComponentBuilder& b, ComponentScenario&) {
            const std::array<Asset::AssetId, 2> mats{gCapCat->MatA(), gCapCat->MatB()};
            std::uint32_t probeSlot = 6;
            while (probeSlot < gCapCat->mesh32View.slotCount &&
                   (gCapCat->mesh32View.usedSlotMask & (1u << probeSlot)) == 0u) {
                ++probeSlot;
            }
            const Asset::AssetId altSlot =
                (gCapCat->mesh32View.slots[probeSlot].defaultMaterial == gCapCat->MatC())
                    ? gCapCat->MatB()
                    : gCapCat->MatC();
            const unsigned idx = gOwnerIdx++;
            const std::uint32_t start = idx * 32u;
            const std::uint32_t count = (idx < 2) ? 32u : 1u;
            for (std::uint32_t k = 0; k < count; ++k) {
                const std::uint32_t tupleId = start + k;
                auto sec = BuildSettings(gCapCat->files[7], gCapCat->mesh32View);
                for (std::uint32_t bit = 0; bit < 6; ++bit) {
                    sec.baseMaterials[bit] = mats[((tupleId < 64 ? tupleId : 0u) >> bit) & 1u];
                }
                if (tupleId >= 64) {
                    sec.baseMaterials[probeSlot] = altSlot;
                }
                auto made = b.AddComponent<StaticMeshComponent>({"p_" + std::to_string(tupleId)}, sec);
                if (!made) return made.result;
            }
            return Core::RuntimeResult::Success();
        };
        componentSeed = &sPrep;
        Core::Owned<EngineRuntime::IGameInstanceSource> src;
        auto makePrepGame = +[]() -> Core::Owned<PlayGame> {
            return std::make_unique<PreparedCapGame>(gCapCat, &gOwnerIdx);
        };
        JET_CHECK(CreatePlayApplication(makePrepGame, {}, src));
        IndexedTestDevice dev;
        EngineRuntime::EngineRuntime rt(
            dev, *src, 9299, EngineRuntime::RuntimeFailureInjection{}, &bytes, &cat.descriptor);
        const auto initRes = rt.Initialize({});
        JET_CHECK(!initRes && initRes.Code() == Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(rt.FinalizeShutdown());
    }

    IndexedHarness h;
    struct CapCtx {
        const OverrideFixtureCatalog* cat = nullptr;
        unsigned ownerIndex = 0;
        PlayObjectRef owner1{};
        PlayObjectRef owner2{};
        PlayObjectRef owner3{};
        PlayComponentRef firstComp{};
        PlayComponentRef hiddenComp{};
        bool made2Ok = false;
        bool owner3Rejected = false;
        bool fail65RejectedCap = false;
        Core::RuntimeResultCode fail65Code = Core::RuntimeResultCode::Success;
        bool matchedExistingOk = false;
        bool shownOk = false;
        bool afterRetireOk = false;
        bool verified = false;
    } ctx{&cat, 0, {}, {}, {}, {}, {}, false, false, false,
          Core::RuntimeResultCode::Success, false, false, false, false};
    h.s.context = &ctx;
    h.s.compose = +[](ComponentBuilder& b, ComponentScenario& sc) {
        auto* c = static_cast<CapCtx*>(sc.context);
        const std::array<Asset::AssetId, 2> mats{c->cat->MatA(), c->cat->MatB()};
        std::uint32_t probeSlot = 6;
        while (probeSlot < c->cat->mesh32View.slotCount &&
               (c->cat->mesh32View.usedSlotMask & (1u << probeSlot)) == 0u) {
            ++probeSlot;
        }
        const Asset::AssetId altSlot =
            (c->cat->mesh32View.slots[probeSlot].defaultMaterial == c->cat->MatC())
                ? c->cat->MatB()
                : c->cat->MatC();
        const unsigned idx = c->ownerIndex++;
        const std::uint32_t start = idx * 32u;
        const std::uint32_t count = (idx == 0) ? 33u : (idx == 1 ? 32u : 1u);
        for (std::uint32_t k = 0; k < count; ++k) {
            const std::uint32_t rawId = (idx == 0 && k == 32) ? 0u : (start + k);
            const std::uint32_t tupleId = rawId;
            auto sec = BuildSettings(c->cat->files[7], c->cat->mesh32View);
            for (std::uint32_t bit = 0; bit < 6; ++bit) {
                sec.baseMaterials[bit] = mats[((tupleId < 64 ? tupleId : 0u) >> bit) & 1u];
            }
            if (tupleId >= 64) {
                sec.baseMaterials[probeSlot] = altSlot;
            }
            const std::string key = (idx == 0 && k == 32)
                                        ? std::string("c_dup0")
                                        : ("c_" + std::to_string(tupleId));
            auto made = b.AddComponent<StaticMeshComponent>({key}, sec);
            if (!made) {
                return made.result;
            }
            if (idx == 0 && k == 0) {
                c->firstComp = made.component;
            }
            if (idx == 0 && k == 1) {
                c->hiddenComp = made.component;
            }
        }
        return Core::RuntimeResult::Success();
    };
    h.s.frame = +[](ComponentScenario& sc) {
        auto* c = static_cast<CapCtx*>(sc.context);
        if (sc.frames == 1) {
            c->owner1 = sc.owner;
            auto made2 = sc.world.Create<ComponentOwner>({}, sc);
            c->made2Ok = static_cast<bool>(made2);
            c->owner2 = made2.object;
            return made2.result;
        }
        if (sc.frames == 2) {
            auto made3 = sc.world.Create<ComponentOwner>({}, sc);
            c->owner3 = made3.object;
            return made3.result;
        }
        if (sc.frames == 3) {
            // Frame 2 boundary prepared owner3 -> rejected without starting owner3!
            auto f3 = sc.world.Find<ComponentOwner>(c->owner3);
            c->owner3Rejected = (!f3 || !f3.borrow);

            auto borrow1 = sc.world.Find<ComponentOwner>(c->owner1);
            if (!borrow1 || !borrow1.borrow) return borrow1.result;
            auto br = borrow1.borrow.Use([&](ComponentOwner& o1) -> Core::RuntimeResult {
                auto bh = o1.FindComponent<StaticMeshComponent>(c->hiddenComp);
                if (!bh || !bh.borrow) return bh.result;
                if (auto r = bh.borrow.Use([&](StaticMeshComponent& m) { return m.SetVisible(false); }); !r) return r;

                auto bf = o1.FindComponent<StaticMeshComponent>(c->firstComp);
                if (!bf || !bf.borrow) return bf.result;
                if (auto r = bf.borrow.Use([&](StaticMeshComponent& m) -> Core::RuntimeResult {
                    std::uint32_t probeSlot = 6;
                    while (probeSlot < c->cat->mesh32View.slotCount &&
                           (c->cat->mesh32View.usedSlotMask & (1u << probeSlot)) == 0u) {
                        ++probeSlot;
                    }
                    const Asset::AssetId altSlot =
                        (c->cat->mesh32View.slots[probeSlot].defaultMaterial == c->cat->MatC())
                            ? c->cat->MatB()
                            : c->cat->MatC();
                    const auto fail65 = m.SetMaterialOverride(
                        c->cat->mesh32View.slots[probeSlot].key.View(), altSlot);
                    c->fail65Code = fail65.Code();
                    c->fail65RejectedCap = !fail65 && fail65.Code() == Core::RuntimeResultCode::CapacityExceeded;
                    const auto matchRes = m.SetMaterialOverride(
                        c->cat->mesh32View.slots[0].key.View(), c->cat->MatB());
                    c->matchedExistingOk = static_cast<bool>(matchRes);
                    return Core::RuntimeResult::Success();
                }); !r) return r;

                if (auto r = bh.borrow.Use([&](StaticMeshComponent& m) -> Core::RuntimeResult {
                    auto sr = m.SetVisible(true);
                    PlayMeshSectionsStatus st{};
                    auto gr = m.GetSectionedMeshStatus(st);
                    c->shownOk = static_cast<bool>(sr) && static_cast<bool>(gr) && st.selection.IsValid();
                    return Core::RuntimeResult::Success();
                }); !r) return r;
                // Removing c_dup0 frees tuple #0 only after c_dup0 retires!
                auto bDup = o1.FindComponentByKey<StaticMeshComponent>("c_dup0");
                if (!bDup || !bDup.borrow) return bDup.result;
                if (auto r = o1.RequestRemoveComponent(bDup.component); !r) return r.result;
                return Core::RuntimeResult::Success();
            });
            c->verified = br.Succeeded();
            return br;
        }
        if (sc.frames == 4) {
            // c_dup0 retired at boundary 3 -> restore firstComp from #1 back to #0 (leaving 64), or test Ending component tuple release!
            auto borrow1 = sc.world.Find<ComponentOwner>(c->owner1);
            if (!borrow1 || !borrow1.borrow) return borrow1.result;
            auto br = borrow1.borrow.Use([&](ComponentOwner& o1) -> Core::RuntimeResult {
                auto bf = o1.FindComponent<StaticMeshComponent>(c->firstComp);
                if (!bf || !bf.borrow) return bf.result;
                return bf.borrow.Use([&](StaticMeshComponent& m) {
                    // Since #0 now has NO other holder (c_dup0 retired!), mutating firstComp to altSlot frees #0 -> 63 + 1 = 64 -> SUCCEEDS!
                    std::uint32_t probeSlot = 6;
                    while (probeSlot < c->cat->mesh32View.slotCount &&
                           (c->cat->mesh32View.usedSlotMask & (1u << probeSlot)) == 0u) {
                        ++probeSlot;
                    }
                    const Asset::AssetId altSlot =
                        (c->cat->mesh32View.slots[probeSlot].defaultMaterial == c->cat->MatC())
                            ? c->cat->MatB()
                            : c->cat->MatC();
                    c->afterRetireOk = static_cast<bool>(m.SetMaterialOverride(
                        c->cat->mesh32View.slots[probeSlot].key.View(), altSlot));
                    return Core::RuntimeResult::Success();
                });
            });
            c->verified = c->verified && br.Succeeded();
            return br;
        }
        return Core::RuntimeResult::Success();
    };

    JET_CHECK(h.Open(bytes, cat.descriptor));
    JET_CHECK(h.StepAndRender());
    JET_CHECK(ctx.made2Ok);
    JET_CHECK(h.StepAndRender());
    JET_CHECK(h.StepAndRender());
    JET_CHECK(h.StepAndRender());
    JET_CHECK(ctx.owner3Rejected);
    JET_CHECK(ctx.fail65RejectedCap);
    JET_CHECK(ctx.matchedExistingOk);
    JET_CHECK(ctx.shownOk);
    JET_CHECK(ctx.afterRetireOk);
    JET_CHECK(ctx.verified);
    JET_CHECK(h.Close());
}

JET_TEST("US2 Unused slot override shares logical tuple and does not allocate new selection") {
    JetEngine::Tests::CookedFixtureSource bytes;
    OverrideFixtureCatalog cat;
    const std::uint32_t unusedSlot = FindUnusedSlot(cat.validView);
    JET_CHECK(unusedSlot != Asset::kMaxMeshSlots);

    IndexedHarness h;
    auto settings = BuildSettings(cat.files[6], cat.validView);
    struct Ctx {
        PlayMeshSectionsSettings settings;
        OverrideFixtureCatalog* cat;
        std::uint32_t unusedSlot;
        bool verified = false;
    } ctx{settings, &cat, unusedSlot, false};
    h.s.context = &ctx;
    h.s.compose = +[](ComponentBuilder& b, ComponentScenario& sc) {
        auto* c = static_cast<Ctx*>(sc.context);
        auto made = b.AddComponent<StaticMeshComponent>({"sec"}, c->settings);
        sc.a = made.component;
        return made.result;
    };
    h.s.start = +[](PlayObject& owner, ComponentScenario& sc) {
        auto* c = static_cast<Ctx*>(sc.context);
        if (auto r = sc.world.SetViewpoint({sc.owner}); !r) return r;
        WithMesh(owner, sc.a, [&](StaticMeshComponent& sec) {
            PlayMeshSectionsStatus before{};
            JET_CHECK(sec.GetSectionedMeshStatus(before) && before.selection.IsValid());
            JET_CHECK(sec.SetMaterialOverride(
                c->cat->validView.slots[c->unusedSlot].key.View(), c->cat->MatUnused()));
            PlayMeshSectionsStatus after{};
            JET_CHECK(sec.GetSectionedMeshStatus(after) && after.selection == before.selection);
            PlayMaterialSlotState st{};
            JET_CHECK(sec.GetSlotState(c->unusedSlot, st) && !st.used &&
                      st.effectiveMaterial == c->cat->MatUnused() &&
                      st.origin == PlayMaterialOverrideOrigin::InstanceOverride);
        });
        c->verified = true;
        return Core::RuntimeResult::Success();
    };

    JET_CHECK(h.Open(bytes, cat.descriptor));
    JET_CHECK(h.StepAndRender());
    JET_CHECK(ctx.verified);
    JET_CHECK(h.Close());
}

JET_TEST("US2 Legacy and sectioned lanes remain isolated and reject cross-mode mutation") {
    JetEngine::Tests::CookedFixtureSource bytes;
    OverrideFixtureCatalog cat;
    IndexedHarness h;
    auto settings = BuildSettings(cat.files[6], cat.validView);
    struct Ctx {
        PlayMeshSectionsSettings settings;
        OverrideFixtureCatalog* cat;
        bool startedVerified = false;
        bool coldFailed = false;
    } ctx{settings, &cat, false, false};
    h.s.context = &ctx;
    h.s.compose = +[](ComponentBuilder& b, ComponentScenario& sc) {
        auto* c = static_cast<Ctx*>(sc.context);
        auto sec = b.AddComponent<StaticMeshComponent>({"prepared_sec"}, c->settings);
        if (!sec) {
            return sec.result;
        }
        sc.a = sec.component;
        auto leg = b.AddComponent<StaticMeshComponent>({"legacy_or_cold"});
        sc.b = leg.component;
        return leg.result;
    };
    h.s.start = +[](PlayObject& owner, ComponentScenario& sc) {
        auto* c = static_cast<Ctx*>(sc.context);
        if (auto r = sc.world.SetViewpoint({sc.owner}); !r) return r;
        WithMesh(owner, sc.a, [&](StaticMeshComponent& sec) {
            PlayMeshSectionsStatus st0{};
            JET_CHECK(sec.GetSectionedMeshStatus(st0) && st0.mode == PlayMeshVisualMode::SectionedMesh);
            JET_CHECK(!sec.SetVisual({c->cat->LegacyMesh(), c->cat->LegacyMat()}));
            JET_CHECK(!sec.SetMesh(c->cat->LegacyMesh()));
            JET_CHECK(!sec.SetMaterial(c->cat->LegacyMat()));
            JET_CHECK(!sec.ClearVisual());
            PlayMeshSectionsStatus st1{};
            JET_CHECK(sec.GetSectionedMeshStatus(st1) &&
                      st1.mode == PlayMeshVisualMode::SectionedMesh &&
                      st1.selection == st0.selection);
        });
        WithMesh(owner, sc.b, [&](StaticMeshComponent& leg) {
            JET_CHECK(leg.SetVisual({c->cat->LegacyMesh(), c->cat->LegacyMat()}));
            JET_CHECK(leg.ClearVisual());
            PlayVisual empty{};
            JET_CHECK(leg.GetVisual(empty) && !empty.mesh.IsValid());
            JET_CHECK(leg.SetVisual({c->cat->MeshValid(), c->cat->MatA()}));
        });
        c->startedVerified = true;
        return Core::RuntimeResult::Success();
    };
    h.s.frame = +[](ComponentScenario& sc) {
        auto* c = static_cast<Ctx*>(sc.context);
        if (sc.receiver) {
            WithMesh(*sc.receiver, sc.b, [&](StaticMeshComponent& leg) {
                PlayVisualStatus st{};
                if (leg.GetVisualStatus(st) && st.state == PlayVisualState::Failed &&
                    st.code == Core::RuntimeResultCode::Unsupported) {
                    c->coldFailed = true;
                }
            });
        }
        return Core::RuntimeResult::Success();
    };

    JET_CHECK(h.Open(bytes, cat.descriptor));
    for (int i = 0; i < 32 && !ctx.coldFailed; ++i) {
        JET_CHECK(h.runtime->Tick(0.016, {}));
        (void)h.runtime->RenderFrame();
    }
    JET_CHECK(ctx.startedVerified && ctx.coldFailed);
    JET_CHECK(h.Close());
}

JET_TEST("US2 Failing used slot material propagates failingSlot, failingSection, failingMaterial, and failingOrigin end-to-end") {
    OverrideFixtureCatalog cat;
    FaultyByteSource bytes;
    bytes.failRelativePath = cat.files[5].path; // mat_unused is referenced ONLY via slot s1 InstanceOverride!

    const std::uint32_t s1 = FindFirstUsedSlot(cat.validView, 1);
    JET_CHECK(s1 != Asset::kMaxMeshSlots);
    const std::uint32_t sec1 = FindFirstSectionForSlot(cat.validView, s1);
    JET_CHECK(sec1 != Asset::kMaxMeshSections);

    IndexedHarness h;
    struct FailCtx {
        PlayMeshSectionsSettings settings;
        OverrideFixtureCatalog* cat;
        std::uint32_t s1;
        PlayVisualStatus vs{};
        PlayMeshSectionsStatus ss{};
    } ctx{BuildSettings(cat.files[6], cat.validView), &cat, s1, {}, {}};
    h.s.context = &ctx;
    h.s.compose = +[](ComponentBuilder& b, ComponentScenario& sc) {
        auto* c = static_cast<FailCtx*>(sc.context);
        auto made = b.AddComponent<StaticMeshComponent>({"sec"}, c->settings);
        sc.a = made.component;
        return made.result;
    };
    h.s.start = +[](PlayObject& owner, ComponentScenario& sc) {
        auto* c = static_cast<FailCtx*>(sc.context);
        if (auto r = sc.world.SetViewpoint({sc.owner}); !r) return r;
        WithMesh(owner, sc.a, [&](StaticMeshComponent& sec) {
            JET_CHECK(sec.SetMaterialOverride(
                c->cat->validView.slots[c->s1].key.View(), c->cat->MatUnused()));
        });
        return Core::RuntimeResult::Success();
    };
    h.s.frame = +[](ComponentScenario& sc) {
        auto* c = static_cast<FailCtx*>(sc.context);
        if (sc.receiver) {
            WithMesh(*sc.receiver, sc.a, [&](StaticMeshComponent& sec) {
                JET_CHECK(sec.GetVisualStatus(c->vs));
                JET_CHECK(sec.GetSectionedMeshStatus(c->ss));
            });
        }
        return Core::RuntimeResult::Success();
    };

    JET_CHECK(h.Open(bytes, cat.descriptor));
    for (int i = 0; i < 40 && ctx.vs.state != PlayVisualState::Failed; ++i) {
        JET_CHECK(h.runtime->Tick(0.016, {}));
        (void)h.runtime->RenderFrame();
    }
    JET_CHECK(ctx.vs.state == PlayVisualState::Failed);
    JET_CHECK(ctx.vs.failingSlot == s1);
    JET_CHECK(ctx.vs.failingSection == sec1);
    JET_CHECK(ctx.vs.failingMaterial == cat.MatUnused());
    JET_CHECK(ctx.vs.failingOrigin == PlayMaterialOverrideOrigin::InstanceOverride);
    JET_CHECK(ctx.ss.visual.state == PlayVisualState::Failed &&
              ctx.ss.visual.failingSlot == s1 &&
              ctx.ss.visual.failingSection == sec1 &&
              ctx.ss.visual.failingMaterial == cat.MatUnused() &&
              ctx.ss.visual.failingOrigin == PlayMaterialOverrideOrigin::InstanceOverride);
    JET_CHECK(h.Close());
}

JET_TEST("US2 Three-instance oracle leaves sibling A/C and untargeted slots unchanged with shared mesh geometry") {
    JetEngine::Tests::CookedFixtureSource bytes;
    OverrideFixtureCatalog cat;
    IndexedHarness h;
    auto settings = BuildSettings(cat.files[6], cat.validView, true, cat.MatB());
    struct ThreeCtx {
        PlayMeshSectionsSettings settings;
        OverrideFixtureCatalog* cat;
        PlayComponentRef c{};
        std::uint32_t s0 = 0, s1 = 0;
        bool verified = false;
    } ctx{settings, &cat, {}, FindFirstUsedSlot(cat.validView, 0), FindFirstUsedSlot(cat.validView, 1), false};
    JET_CHECK(ctx.s0 != Asset::kMaxMeshSlots && ctx.s1 != Asset::kMaxMeshSlots);
    h.s.context = &ctx;
    h.s.compose = +[](ComponentBuilder& b, ComponentScenario& sc) {
        auto* c = static_cast<ThreeCtx*>(sc.context);
        auto ma = b.AddComponent<StaticMeshComponent>({"comp_a"}, c->settings);
        if (!ma) return ma.result;
        sc.a = ma.component;
        auto mb = b.AddComponent<StaticMeshComponent>({"comp_b"}, c->settings);
        if (!mb) return mb.result;
        sc.b = mb.component;
        auto mc = b.AddComponent<StaticMeshComponent>({"comp_c"}, c->settings);
        if (!mc) return mc.result;
        c->c = mc.component;
        return Core::RuntimeResult::Success();
    };
    h.s.start = +[](PlayObject& owner, ComponentScenario& sc) {
        auto* c = static_cast<ThreeCtx*>(sc.context);
        if (auto r = sc.world.SetViewpoint({sc.owner}); !r) return r;
        WithMesh(owner, sc.b, [&](StaticMeshComponent& b) {
            JET_CHECK(b.SetMaterialOverride(
                c->cat->validView.slots[c->s1].key.View(), c->cat->MatUnused()));
        });
        WithMesh(owner, sc.a, [&](StaticMeshComponent& a) {
            std::array<PlayMaterialSlotState, Asset::kMaxMeshSlots> sa{};
            const auto la = a.GetSlotStates(sa.data(), sa.size());
            JET_CHECK(la && sa[c->s0].origin == PlayMaterialOverrideOrigin::ModelNode &&
                      sa[c->s1].origin == PlayMaterialOverrideOrigin::MeshDefault &&
                      sa[c->s1].effectiveMaterial == c->cat->validView.slots[c->s1].defaultMaterial);
        });
        WithMesh(owner, sc.b, [&](StaticMeshComponent& b) {
            std::array<PlayMaterialSlotState, Asset::kMaxMeshSlots> sb{};
            const auto lb = b.GetSlotStates(sb.data(), sb.size());
            JET_CHECK(lb && sb[c->s0].origin == PlayMaterialOverrideOrigin::ModelNode &&
                      sb[c->s0].effectiveMaterial == c->cat->MatB() &&
                      sb[c->s1].origin == PlayMaterialOverrideOrigin::InstanceOverride &&
                      sb[c->s1].effectiveMaterial == c->cat->MatUnused());
        });
        WithMesh(owner, c->c, [&](StaticMeshComponent& compC) {
            std::array<PlayMaterialSlotState, Asset::kMaxMeshSlots> scStates{};
            const auto lc = compC.GetSlotStates(scStates.data(), scStates.size());
            JET_CHECK(lc && scStates[c->s0].origin == PlayMaterialOverrideOrigin::ModelNode &&
                      scStates[c->s1].origin == PlayMaterialOverrideOrigin::MeshDefault &&
                      scStates[c->s1].effectiveMaterial == c->cat->validView.slots[c->s1].defaultMaterial);
        });
        c->verified = true;
        return Core::RuntimeResult::Success();
    };

    JET_CHECK(h.Open(bytes, cat.descriptor));
    for (int i = 0; i < 20; ++i) {
        JET_CHECK(h.StepAndRender());
        const auto stats = h.runtime->ContentResources();
        if (stats.meshes == 1 && stats.tuples == 2) break;
    }
    const auto finalStats = h.runtime->ContentResources();
    JET_CHECK(ctx.verified && finalStats.meshes == 1 && finalStats.tuples == 2);
    JET_CHECK(h.Close());
}
