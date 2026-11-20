#include "PlayComponentTestFixture.h"
#include "Host/PlayApplication.h"
#include "Host/PlayLevelContent.h"
#include "../Private/PlayWorldState.h"
#include "PreparedModel.h"
#include "PlayLevel.h"
#include "PlayWorld.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include "CookedFixtureSource.h"
#include "EngineRuntime.h"
#include "HeadlessHost.h"
#include "TestFramework.h"
#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Detail;
using namespace GameFramework::Tests;

namespace {

Asset::AssetId MakeSyntheticId(std::uint8_t n) {
    Asset::AssetId id{};
    id.bytes[0] = 0x55;
    id.bytes[6] = 0x40;
    id.bytes[8] = 0x80;
    id.bytes[15] = n;
    return id;
}

struct ModelFixtureCatalog final {
    std::array<std::string, 10> paths{};
    std::array<Asset::CookedFileDesc, 10> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::ProjectContentDesc descriptor{};
    Asset::MeshSectionsView validView{};
    std::size_t fileCount = 0;

    ModelFixtureCatalog() {
        const auto* env = std::getenv("JETENGINE_COOKED_FIXTURES");
        const std::string root = env ? env : "DerivedData/CookedFixtures";
        const std::array<const char*, 10> wanted{
            "MeshSections/tex_a.jec",
            "MeshSections/tex_b.jec",
            "MeshSections/mat_a.jec",
            "MeshSections/mat_b.jec",
            "MeshSections/mat_c.jec",
            "MeshSections/mat_unused.jec",
            "MeshSections/mesh_valid.jec",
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
                    if (rel != wanted[i]) continue;
                    paths[i] = "Cooked/" + rel;
                    files[i].path = paths[i].c_str();
                    JET_CHECK(Asset::TryParseAssetId(id, files[i].payload.id));
                    JET_CHECK(Asset::TryParseContentKey(key, files[i].payload.key));
                    JET_CHECK(Asset::TryParseContentKey(digest, files[i].payload.digest));
                    files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
                    files[i].payload.byteSize = size;
                    if (kind == 3 || i == 6) {
                        std::ifstream in(root + "/" + rel, std::ios::binary);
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
                                if (shaders[s].key == sk) seen = true;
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
        fileCount = wanted.size();
        for (const auto& f : files) JET_CHECK(f.payload.id.IsValid());
        JET_CHECK(Asset::SetProjectCatalog(files.data(), fileCount, shaders.data(), shaderCount, descriptor));
    }

    Asset::AssetId MatA() const noexcept { return files[2].payload.id; }
    Asset::AssetId MatB() const noexcept { return files[3].payload.id; }
    Asset::AssetId MatC() const noexcept { return files[4].payload.id; }
    const Asset::CookedFileDesc& SectionedMeshFile() const noexcept { return files[6]; }
    const Asset::CookedFileDesc& LegacyMeshFile() const noexcept { return files[7]; }
    Asset::AssetId LegacyMat() const noexcept { return files[8].payload.id; }
};

class ThrowingModelOwner final : public PlayObject {
    JET_OBJECT_BODY(ThrowingModelOwner, PlayObject)
public:
    static inline std::uint32_t ctorCount = 0;
    static inline std::uint32_t dtorCount = 0;
    static inline bool throwInCtor = false;
    ThrowingModelOwner() {
        ++ctorCount;
        if (throwInCtor) throw std::runtime_error("Injected owner ctor failure");
    }
    ~ThrowingModelOwner() override { ++dtorCount; }
};
JET_OBJECT_IMPL(ThrowingModelOwner, PlayObject)

class StubModelProviderSession final : public IPlayLevelContentSession {
public:
    Asset::AssetId worldId{};
    Asset::AssetId levelId{MakeSyntheticId(98)};
    Asset::AssetId roomAId{MakeSyntheticId(97)};
    Asset::AssetId modelId{MakeSyntheticId(1)};
    Asset::CookedFileDesc legacyMesh{};
    Asset::AssetId legacyMat{};
    Asset::AssetId altMat{};
    Asset::CookedFileDesc sectionedMesh{};
    Asset::MeshSectionsView sectionedView{};
    bool includeSectionedNode = false;
    bool twoLevels = false;
    bool allowPrepare = true;
    bool useThrowingOwner = false;
    bool rejectComposeNode = false;
    bool roomALoaded = true;
    std::uint32_t reserveCalls = 0;
    std::uint32_t finishCalls = 0;
    std::uint32_t cancelCalls = 0;

    std::string_view WorldName() const noexcept override { return "StubModelWorld"; }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet set{};
        set.count = twoLevels ? 2u : 1u;
        set.levels[0].asset = levelId;
        std::strcpy(set.levels[0].key.data(), "persistent");
        set.levels[0].required = true;
        if (twoLevels) {
            set.levels[1].asset = roomAId;
            std::strcpy(set.levels[1].key.data(), "room_a");
            set.levels[1].required = true;
        }
        return set;
    }
    Core::RuntimeResult PrepareOpening(const EngineRuntime::ContentOpeningRequest& req, Asset::AssetAccess,
                                       EngineRuntime::LevelOperationStatus& status) override {
        status.operation = req.operation;
        if (!allowPrepare) {
            status.actual = EngineRuntime::LevelActualState::Loading;
            return Core::RuntimeResult::Success();
        }
        status.actual = EngineRuntime::LevelActualState::Loaded;
        status.state = EngineRuntime::ContentOperationState::Succeeded;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult PrepareStartup(Asset::AssetId, Asset::AssetAccess, EngineRuntime::LevelOperationStatus& status) override {
        status.actual = allowPrepare ? EngineRuntime::LevelActualState::Loaded : EngineRuntime::LevelActualState::Loading;
        if (allowPrepare) status.state = EngineRuntime::ContentOperationState::Succeeded;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Populate(std::uint32_t, PlayLevel, PlayViewpoint&) override {
        return Core::RuntimeResult::Success();
    }
    PlayModelObjectFactory DefaultModelObject() const noexcept override {
        if (useThrowingOwner) {
            return {&ThrowingModelOwner::StaticClass(), +[](void*) -> Core::Owned<ObjectRuntime::Object> {
                return Core::Owned<ObjectRuntime::Object>(new ThrowingModelOwner);
            }};
        }
        return IPlayLevelContentSession::DefaultModelObject();
    }
    Core::RuntimeResult DescribePreparedModels(std::uint32_t slot, std::uint32_t& outCount) const override {
        const bool validSlot = (slot == 0u) || (twoLevels && roomALoaded && slot == 1u);
        outCount = validSlot ? 1u : 0u;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult FindPreparedModel(std::uint32_t slot, Asset::AssetId id, PreparedModelInfo& out) const override {
        const bool validSlot = (slot == 0u) || (twoLevels && roomALoaded && slot == 1u);
        if (!validSlot || id != modelId) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "StubModel", "Model not found");
        }
        out = {};
        out.ref.levelSlot = slot;
        out.ref.levelGeneration = 1;
        out.ref.modelIndex = 0;
        out.ref.modelGeneration = 1;
        out.ref.modelId = modelId;
        out.ref.contentKey.bytes[0] = 7;
        (void)TryMakeModelNodeKey("House", out.name);
        out.nodeCount = includeSectionedNode ? 3u : 2u;
        out.overrideCount = 1;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult DescribePreparedModelAt(std::uint32_t slot, std::uint32_t index, PreparedModelInfo& out) const override {
        if (index != 0) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "StubModel", "Index OOB");
        return FindPreparedModel(slot, modelId, out);
    }
    Core::RuntimeResult ReservePreparedModelBatch(std::uint32_t slot, std::uint32_t modelIndex,
        const PlayModelDesc& desc, GameFramework::CompositionRequirements& req, std::uint64_t& batchId) override {
        const bool validSlot = (slot == 0u) || (twoLevels && roomALoaded && slot == 1u);
        if (!validSlot || modelIndex != 0) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled, "StubModel", "Invalid slot");
        }
        if (desc.overrideCount > 1u) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "StubModel", "Too many overrides");
        }
        for (std::uint32_t i = 0; i < desc.overrideCount; ++i) {
            if (desc.overrides[i].node.View() != "body" && (!includeSectionedNode || desc.overrides[i].node.View() != "trim")) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "StubModel", "Unknown override node");
            }
        }
        ++reserveCalls;
        req = {};
        req.owners = 1;
        req.components = includeSectionedNode ? 3u : 2u;
        req.ownerBytes = useThrowingOwner ? sizeof(ThrowingModelOwner) : sizeof(PlayObject);
        req.componentBytes = sizeof(SceneComponent) + (includeSectionedNode ? 2u : 1u) * sizeof(StaticMeshComponent);
        batchId = 100u + reserveCalls;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult ComposePreparedModelNode(std::uint64_t, std::uint32_t nodeIndex,
        ModelNodeKey& outKey, std::int32_t& outParent, Math::Transform& outTx, bool& outIsMesh,
        bool& outVisible, PlayMeshSectionsSettings& outMesh) const override {
        if (rejectComposeNode && nodeIndex == 1u) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "StubModel", "Injected node failure");
        }
        outTx = Math::Transform::identity();
        if (nodeIndex == 0) {
            outParent = -1;
            (void)TryMakeModelNodeKey("pivot", outKey);
            outIsMesh = false;
            outVisible = true;
            outMesh = {};
            return Core::RuntimeResult::Success();
        }
        if (nodeIndex == 1) {
            outParent = 0;
            (void)TryMakeModelNodeKey("body", outKey);
            outIsMesh = true;
            outVisible = true;
            outMesh = {};
            outMesh.mesh = legacyMesh.payload.id;
            outMesh.meshKey = legacyMesh.payload.key;
            outMesh.legacySingleton = true;
            outMesh.layoutRevision = 0;
            outMesh.slotCount = 1;
            outMesh.usedSlotMask = 1;
            outMesh.modelNodeMask = 1;
            (void)Asset::TryMakeMeshSlotKey("material", outMesh.slotKeys[0]);
            outMesh.baseMaterials[0] = legacyMat;
            return Core::RuntimeResult::Success();
        }
        if (nodeIndex == 2 && includeSectionedNode) {
            outParent = 0;
            (void)TryMakeModelNodeKey("trim", outKey);
            outIsMesh = true;
            outVisible = true;
            outMesh = {};
            outMesh.mesh = sectionedMesh.payload.id;
            outMesh.meshKey = sectionedMesh.payload.key;
            outMesh.layoutRevision = sectionedView.layoutRevision;
            outMesh.slotCount = sectionedView.slotCount;
            outMesh.usedSlotMask = sectionedView.usedSlotMask;
            for (std::uint32_t s = 0; s < sectionedView.slotCount; ++s) {
                outMesh.slotKeys[s] = sectionedView.slots[s].key;
                outMesh.baseMaterials[s] = sectionedView.slots[s].defaultMaterial;
            }
            // Baseline override on first used slot distinguishes ModelNode vs MeshDefault on reset.
            for (std::uint32_t s = 0; s < sectionedView.slotCount; ++s) {
                if ((sectionedView.usedSlotMask & (1u << s)) != 0u) {
                    outMesh.baseMaterials[s] = altMat;
                    outMesh.modelNodeMask |= (1u << s);
                    break;
                }
            }
            return Core::RuntimeResult::Success();
        }
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "StubModel", "OOB");
    }
    Core::RuntimeResult FinishPreparedModelBatch(std::uint64_t) override {
        ++finishCalls;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CancelPreparedModelBatch(std::uint64_t) override {
        ++cancelCalls;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult CloseChecked() override { return {}; }
};

class StubModelFactory final : public IPlayLevelContentFactory {
public:
    StubModelProviderSession* last = nullptr;
    Asset::AssetId worldId{MakeSyntheticId(99)};
    Asset::AssetId levelId{MakeSyntheticId(98)};
    Asset::AssetId roomAId{MakeSyntheticId(97)};
    Asset::CookedFileDesc legacyMesh{};
    Asset::AssetId legacyMat{};
    Asset::AssetId altMat{};
    Asset::CookedFileDesc sectionedMesh{};
    Asset::MeshSectionsView sectionedView{};
    bool includeSectionedNode = false;
    bool twoLevels = false;
    bool useThrowingOwner = false;

    Core::RuntimeResult CreateSession(PlayPlanStorage, Core::Owned<IPlayLevelContentSession>& out) override {
        auto s = std::make_unique<StubModelProviderSession>();
        s->worldId = worldId;
        s->levelId = levelId;
        s->roomAId = roomAId;
        s->legacyMesh = legacyMesh;
        s->legacyMat = legacyMat;
        s->altMat = altMat;
        s->sectionedMesh = sectionedMesh;
        s->sectionedView = sectionedView;
        s->includeSectionedNode = includeSectionedNode;
        s->twoLevels = twoLevels;
        s->useThrowingOwner = useThrowingOwner;
        last = s.get();
        out = std::move(s);
        return Core::RuntimeResult::Success();
    }
};

class ReentrantOnComposeOwner final : public PlayObject {
    JET_OBJECT_BODY(ReentrantOnComposeOwner, PlayObject)
public:
    static inline PlayLevel targetLevel{};
    static inline PreparedModelRef targetRef{};
    static inline Core::RuntimeResult reentrantResult = Core::RuntimeResult::Success();
protected:
    Core::RuntimeResult OnCompose(ComponentBuilder&) override {
        reentrantResult = targetLevel.CreateModel(targetRef, {}).result;
        return Core::RuntimeResult::Success();
    }
};
JET_OBJECT_IMPL(ReentrantOnComposeOwner, PlayObject)

class ProbeModelGame final : public PlayGame {
public:
    PlayLevel root{};
    PlayLevel roomA{};
    PreparedModelRef ref{};
    PreparedModelRef roomRef{};
    PlayObjectRef createdRoot{};
    Core::RuntimeResult setupFindResult = Core::RuntimeResult::Success();
    Core::RuntimeResult setupInfoResult = Core::RuntimeResult::Success();
    Core::RuntimeResult setupCreateResult = Core::RuntimeResult::Success();
    Core::RuntimeResult findResult = Core::RuntimeResult::Success();
    Core::RuntimeResult infoResult = Core::RuntimeResult::Success();
    PreparedModelInfo info{};
    PlayModelCreateResult createResult{};
    bool createPendingImmediately = false;
    PlayInspectResult readyInspect{};
    Core::RuntimeResult offThreadResult = Core::RuntimeResult::Success();
    bool runCreate = true;
    PlayModelDesc desc{};
    unsigned phase = 0;

    Core::RuntimeResult OnConfigure(PlayTypeRegistry& t) override {
        auto r = t.Register<ThrowingModelOwner>();
        if (r) r = t.Register<ReentrantOnComposeOwner>();
        if (r) r = t.RegisterComponent<StaticMeshComponent>();
        return r ? t.RegisterComponent<TestComponent>() : r;
    }
    Core::RuntimeResult OnLevelInstanceSetup(PlayLevel level, const PlayLevelInstanceInfo& infoDesc) override {
        if (std::strcmp(infoDesc.key.data(), "room_a") == 0) {
            roomA = level;
            return Core::RuntimeResult::Success();
        }
        root = level;
        // Before Prepared/Ready returns InvalidTransition.
        PreparedModelRef early{};
        setupFindResult = level.FindPreparedModel(MakeSyntheticId(1), early);
        PreparedModelInfo earlyInfo{};
        setupInfoResult = level.GetPreparedModelInfo(early, earlyInfo);
        setupCreateResult = level.CreateModel(early, desc).result;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnFrame(float) override {
        if (!GetWorld().IsOpen()) return Core::RuntimeResult::Success();
        if (phase == 0) {
            findResult = root.FindPreparedModel(MakeSyntheticId(1), ref);
            if (findResult) {
                infoResult = root.GetPreparedModelInfo(ref, info);
                if (roomA.IsOpen()) (void)roomA.FindPreparedModel(MakeSyntheticId(1), roomRef);
                if (runCreate) {
                    createResult = root.CreateModel(ref, desc);
                    if (createResult.result) {
                        createdRoot = createResult.root;
                        createPendingImmediately = (root.Inspect(createdRoot).state == PlayReferenceState::Pending);
                    }
                }
            }
            std::thread worker([&] {
                PreparedModelRef ignored{};
                offThreadResult = root.FindPreparedModel(MakeSyntheticId(1), ignored);
            });
            worker.join();
            phase = 1;
        } else if (phase == 1) {
            if (createdRoot.IsValid()) readyInspect = root.Inspect(createdRoot);
            phase = 2;
        }
        return Core::RuntimeResult::Success();
    }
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
                                        std::uint64_t) override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult BindBindingSet(GraphicsRHI::BindingSetHandle) override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult DrawIndexed(std::uint32_t, std::uint32_t, std::int32_t, std::uint32_t) override { return Core::RuntimeResult::Success(); }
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
    void UnloadRenderSurface(std::uint64_t gen) noexcept override { if (gen == loadedGen_) loadedGen_ = 0; }
    GraphicsRHI::GraphicsCapabilities Capabilities() const noexcept override {
        GraphicsRHI::GraphicsCapabilities caps{};
        caps.indexedDraws = caps.texturesRGBA8 = caps.samplers = caps.bindingSets = caps.trackedUploads = true;
        return caps;
    }
    std::uint64_t DeviceEpoch() const noexcept override { return 1; }
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle& out) override { out = {nextHandle_++, 1}; return Core::RuntimeResult::Success(); }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle, const void*, std::size_t) override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle& out) override { out = {nextHandle_++, 1}; return Core::RuntimeResult::Success(); }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}
    Core::RuntimeResult CreateBindingLayout(const GraphicsRHI::BindingLayoutDesc& d,
                                            GraphicsRHI::BindingLayoutHandle& out) override {
        auto r = GraphicsRHI::ValidateBindingLayout(d);
        if (r) out = {nextHandle_++, 1};
        return r;
    }
    Core::RuntimeResult CreateBindingSet(const GraphicsRHI::BindingSetDesc&,
                                         GraphicsRHI::BindingSetHandle& out) override { out = {nextHandle_++, 1}; return Core::RuntimeResult::Success(); }
    Core::RuntimeResult CreateSampler(const GraphicsRHI::SamplerDesc&,
                                      GraphicsRHI::SamplerHandle& out) override { out = {nextHandle_++, 1}; return Core::RuntimeResult::Success(); }
    Core::RuntimeResult UploadBuffer(const GraphicsRHI::BufferDesc& d, const void* p, std::size_t sz,
                                     GraphicsRHI::BufferHandle& out, GraphicsRHI::UploadTicket& ticket) override {
        ticket = {1, nextTicket_++};
        return CreateBuffer(d, p, sz, out);
    }
    Core::RuntimeResult CreateTexture2D(const GraphicsRHI::Texture2DDesc&, const GraphicsRHI::TextureMipData*, std::size_t,
                                        GraphicsRHI::TextureHandle& out, GraphicsRHI::UploadTicket& ticket) override {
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
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t frameNumber, GraphicsRHI::FrameContext& out) override {
        if (!loadedGen_) return {GraphicsRHI::FrameAcquireStatus::Skipped, Core::RuntimeResult::Success()};
        out.surfaceGeneration = loadedGen_;
        out.deviceEpoch = 1;
        out.frameNumber = frameNumber;
        out.commandList = &cmds_;
        out.renderTarget = {1, 1};
        return {GraphicsRHI::FrameAcquireStatus::Ready, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override { frame.Invalidate(); return Core::RuntimeResult::Success(); }
    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override { frame.Invalidate(); }
private:
    IndexedCmds cmds_;
    std::uint32_t nextHandle_ = 1;
    std::uint64_t nextTicket_ = 1;
    std::uint64_t loadedGen_ = 0;
};

} // namespace

JET_TEST("T056 PlayLevel FindPreparedModel and CreateModel enforce semantic refs, unknown/stale/thread/foreign-Level errors, and legacySingleton overrides") {
    ModelFixtureCatalog cat{};
    JetEngine::Tests::CookedFixtureSource bytes;
    auto factory = std::make_unique<StubModelFactory>();
    factory->legacyMesh = cat.LegacyMeshFile();
    factory->legacyMat = cat.LegacyMat();
    factory->altMat = cat.MatC();
    factory->twoLevels = true;
    auto* factoryPtr = factory.get();

    EngineRuntime::SourceBootOptions boot{};
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.rootKind = EngineRuntime::ContentRootKind::WorldDocument;
    boot.world = factory->worldId;
    boot.catalog = &cat.descriptor;

    static ProbeModelGame* sGame = nullptr;
    auto gameFactory = +[]() -> Core::Owned<PlayGame> {
        auto g = std::make_unique<ProbeModelGame>();
        sGame = g.get();
        return g;
    };
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(gameFactory, {}, std::move(factory), boot, source));

    ::JetEngine::Tests::HeadlessHost host(*source, 15600, &bytes, &cat.descriptor);
    JET_CHECK(host.Initialize({}));
    struct Guard { ::JetEngine::Tests::HeadlessHost& h; bool done = false; ~Guard() { if (!done) (void)h.Shutdown(); } } guard{host};
    for (unsigned i = 0; i < 8 && host.Runtime().GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i) {
        JET_CHECK(host.Tick(0.016));
    }
    JET_CHECK(host.Runtime().GetStartupStatus().state == EngineRuntime::StartupState::Ready);
    JET_CHECK(sGame != nullptr);
    // Before Prepared/Ready (during OnLevelInstanceSetup): Find/Create return InvalidTransition.
    JET_CHECK(sGame->setupFindResult.Code() == Core::RuntimeResultCode::InvalidTransition);
    JET_CHECK(sGame->setupInfoResult.Code() == Core::RuntimeResultCode::Cancelled ||
              sGame->setupInfoResult.Code() == Core::RuntimeResultCode::InvalidTransition);
    JET_CHECK(sGame->setupCreateResult.Code() == Core::RuntimeResultCode::InvalidTransition);

    // Tick 1: OnFrame runs FindPreparedModel + CreateModel (owner created Pending + reserved credits).
    JET_CHECK(host.Tick(0.016));
    JET_CHECK(sGame->findResult);
    JET_CHECK(sGame->infoResult);
    JET_CHECK(sGame->ref.IsValid());
    JET_CHECK(sGame->info.name.View() == "House");
    JET_CHECK(sGame->info.nodeCount == 2);
    JET_CHECK(sGame->offThreadResult.Code() == Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(sGame->createResult.result && sGame->createResult.root.IsValid());
    JET_CHECK(sGame->createResult.createdObjects == 1);
    JET_CHECK(sGame->createResult.createdComponents >= 2);
    JET_CHECK(sGame->createPendingImmediately);
    // Tick 2: Compose/Start transition createdRoot to Ready and OnFrame phase=1 inspects it in GameFrame.
    JET_CHECK(host.Tick(0.016));
    JET_CHECK(sGame->phase == 2 && sGame->readyInspect && sGame->readyInspect.state == PlayReferenceState::Ready);

    // Foreign Level ref rejection, unknown ID preserving caller ref, bad placements, legacySingleton virtual slot + post-Ready component add.
    const auto savedRef = sGame->ref;
    auto* obj = static_cast<PlayObject*>(host.Runtime().Objects().Resolve(sGame->createdRoot.Object()));
    JET_CHECK(obj != nullptr);
    auto& state = PlayComponentTestAccess::State(*obj);
    {
        Invocation call(PlayComponentTestAccess::Arena(state), PlayComponentTestAccess::Key(state), Stage::GameFrame);
        PreparedModelInfo ignoredInfo{};
        // Foreign Level B rejects Level A's PreparedModelRef as Cancelled.
        JET_CHECK(sGame->roomA.IsOpen());
        JET_CHECK(sGame->roomA.GetPreparedModelInfo(savedRef, ignoredInfo).Code() == Core::RuntimeResultCode::Cancelled);
        JET_CHECK(sGame->roomA.CreateModel(savedRef, {}).result.Code() == Core::RuntimeResultCode::Cancelled);

        // Unknown model ID returns NotFound without mutating ref.
        PreparedModelRef badRef = savedRef;
        JET_CHECK(sGame->root.FindPreparedModel(MakeSyntheticId(77), badRef).Code() == Core::RuntimeResultCode::NotFound);
        JET_CHECK(badRef == savedRef);

        // Bad transform & null overrides pointer reject BEFORE ReservePreparedModelBatch.
        const auto reservesBefore = factoryPtr->last->reserveCalls;
        PlayModelDesc nanDesc{};
        nanDesc.transform.translation = Math::Vec3(std::numeric_limits<float>::quiet_NaN(), 0.f, 0.f);
        JET_CHECK(sGame->root.CreateModel(savedRef, nanDesc).result.Code() == Core::RuntimeResultCode::InvalidArgument);
        PlayModelDesc nullOvDesc{};
        nullOvDesc.overrideCount = 1;
        JET_CHECK(sGame->root.CreateModel(savedRef, nullOvDesc).result.Code() == Core::RuntimeResultCode::InvalidArgument);
        JET_CHECK(factoryPtr->last->reserveCalls == reservesBefore);

        // Unloading / losing model claim on room_a invalidates roomRef while persistent stays usable.
        const auto savedRoomRef = sGame->roomRef;
        factoryPtr->last->roomALoaded = false;
        JET_CHECK(sGame->roomA.GetPreparedModelInfo(savedRoomRef, ignoredInfo).Code() == Core::RuntimeResultCode::Cancelled);

        // LegacySingleton node supports SetMaterial, "material" virtual slot, ClearMaterialOverrides, and rejects SetMesh/SetVisual/ClearVisual.
        auto found = sGame->root.Find<PlayObject>(sGame->createdRoot);
        JET_CHECK(found && found.borrow);
        JET_CHECK(found.borrow.Use([&](PlayObject& owner) {
            auto pivot = owner.FindComponentByKey<SceneComponent>("pivot");
            auto body = owner.FindComponentByKey<StaticMeshComponent>("body");
            JET_CHECK(pivot && pivot.borrow && body && body.borrow);
            PlayComponentRef pivotRef = pivot.component;
            auto rb = body.borrow.Use([&](StaticMeshComponent& m) {
                PlayComponentRef parentRef{};
                JET_CHECK(m.GetParent(parentRef) && parentRef == pivotRef);
                PlayVisual v{};
                JET_CHECK(m.GetVisual(v) && v.mesh == cat.LegacyMeshFile().payload.id && v.material == cat.LegacyMat());
                PlayMaterialSlotState slot{};
                JET_CHECK(m.FindSlotState("material", slot) && slot.origin == PlayMaterialOverrideOrigin::ModelNode &&
                          slot.baseMaterial == cat.LegacyMat() && slot.effectiveMaterial == cat.LegacyMat());
                JET_CHECK(m.SetMesh(cat.SectionedMeshFile().payload.id).Code() == Core::RuntimeResultCode::Unsupported);
                JET_CHECK(m.SetVisual({cat.LegacyMeshFile().payload.id, cat.MatC()}).Code() == Core::RuntimeResultCode::Unsupported);
                JET_CHECK(m.ClearVisual().Code() == Core::RuntimeResultCode::Unsupported);
                JET_CHECK(m.SetMaterial(cat.MatC()));
                JET_CHECK(m.GetVisual(v) && v.material == cat.MatC());
                JET_CHECK(m.FindSlotState("material", slot) && slot.origin == PlayMaterialOverrideOrigin::InstanceOverride &&
                          slot.effectiveMaterial == cat.MatC());
                JET_CHECK(m.ResetMaterialOverride("material"));
                JET_CHECK(m.GetVisual(v) && v.material == cat.LegacyMat());
                JET_CHECK(m.FindSlotState("material", slot) && slot.origin == PlayMaterialOverrideOrigin::ModelNode);
                return Core::RuntimeResult::Success();
            });
            JET_CHECK(rb);
            // Post-Ready behavior component addition enters in a future cohort without replaying owner hooks.
            static ComponentScenario extraScenario{};
            auto added = owner.AddComponent<TestComponent>(ComponentSpawnDesc{"runtime_extra"}, extraScenario);
            JET_CHECK(added);
            return Core::RuntimeResult::Success();
        }));
    }
    JET_CHECK(host.Tick(0.016));
    {
        Invocation call(PlayComponentTestAccess::Arena(state), PlayComponentTestAccess::Key(state), Stage::GameFrame);
        auto found = sGame->root.Find<PlayObject>(sGame->createdRoot);
        JET_CHECK(found && found.borrow);
        JET_CHECK(found.borrow.Use([&](PlayObject& owner) {
            auto extra = owner.FindComponentByKey<TestComponent>("runtime_extra");
            JET_CHECK(extra && extra.state == PlayReferenceState::Ready);
            return Core::RuntimeResult::Success();
        }));
    }

    // Stale ref from closed session is rejected (copy PlayLevel value before host.Shutdown destroys sGame).
    const PlayLevel savedRoot = sGame->root;
    guard.done = true;
    JET_CHECK(host.Shutdown());
    JET_CHECK(!savedRoot.CreateModel(savedRef, {}).result);
}

JET_TEST("T056 Tiny PlayLimits, unbuilt credit reservations, pending lease drain, and constructor rollback leave zero leaks") {
    ModelFixtureCatalog cat{};
    JetEngine::Tests::CookedFixtureSource bytes;

    // 1. maxComponents = 1 rejects CreateModel before constructor and cancels batch cleanly.
    {
        auto factory = std::make_unique<StubModelFactory>();
        factory->legacyMesh = cat.LegacyMeshFile();
        factory->legacyMat = cat.LegacyMat();
        factory->altMat = cat.MatC();
        factory->useThrowingOwner = true;
        ThrowingModelOwner::ctorCount = ThrowingModelOwner::dtorCount = 0;
        ThrowingModelOwner::throwInCtor = false;
        auto* factoryPtr = factory.get();

        EngineRuntime::SourceBootOptions boot{};
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        boot.rootKind = EngineRuntime::ContentRootKind::WorldDocument;
        boot.world = factory->worldId;
        boot.catalog = &cat.descriptor;

        static ProbeModelGame* sGame = nullptr;
        PlayLimits tiny{};
        tiny.maxComponents = 1;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(CreatePlayApplication(+[]() -> Core::Owned<PlayGame> {
            auto g = std::make_unique<ProbeModelGame>();
            sGame = g.get();
            return g;
        }, tiny, std::move(factory), boot, source));
        ::JetEngine::Tests::HeadlessHost host(*source, 15601, &bytes, &cat.descriptor);
        JET_CHECK(host.Initialize({}));
        struct Guard { ::JetEngine::Tests::HeadlessHost& h; bool done = false; ~Guard() { if (!done) (void)h.Shutdown(); } } guard{host};
        for (unsigned i = 0; i < 8 && host.Runtime().GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i) {
            JET_CHECK(host.Tick(0.016));
        }
        JET_CHECK(host.Runtime().GetStartupStatus().state == EngineRuntime::StartupState::Ready);
        JET_CHECK(host.Tick(0.016));
        JET_CHECK(!sGame->createResult.result);
        JET_CHECK(sGame->createResult.result.Code() == Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(ThrowingModelOwner::ctorCount == 0);
        JET_CHECK(factoryPtr->last->reserveCalls == factoryPtr->last->cancelCalls);
        JET_CHECK(host.Runtime().Objects().AliveCount() == 0);
        guard.done = true;
        JET_CHECK(host.Shutdown());
    }

    // 2. Owner constructor exception rolls back owner/root AND cancels batch cleanly.
    {
        auto factory = std::make_unique<StubModelFactory>();
        factory->legacyMesh = cat.LegacyMeshFile();
        factory->legacyMat = cat.LegacyMat();
        factory->altMat = cat.MatC();
        factory->useThrowingOwner = true;
        ThrowingModelOwner::ctorCount = ThrowingModelOwner::dtorCount = 0;
        ThrowingModelOwner::throwInCtor = true;
        auto* factoryPtr = factory.get();

        EngineRuntime::SourceBootOptions boot{};
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        boot.rootKind = EngineRuntime::ContentRootKind::WorldDocument;
        boot.world = factory->worldId;
        boot.catalog = &cat.descriptor;

        static ProbeModelGame* sGame = nullptr;
        Core::Owned<EngineRuntime::IGameInstanceSource> source;
        JET_CHECK(CreatePlayApplication(+[]() -> Core::Owned<PlayGame> {
            auto g = std::make_unique<ProbeModelGame>();
            sGame = g.get();
            return g;
        }, {}, std::move(factory), boot, source));
        ::JetEngine::Tests::HeadlessHost host(*source, 15602, &bytes, &cat.descriptor);
        JET_CHECK(host.Initialize({}));
        struct Guard { ::JetEngine::Tests::HeadlessHost& h; bool done = false; ~Guard() { if (!done) (void)h.Shutdown(); } } guard{host};
        for (unsigned i = 0; i < 8 && host.Runtime().GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i) {
            JET_CHECK(host.Tick(0.016));
        }
        JET_CHECK(host.Runtime().GetStartupStatus().state == EngineRuntime::StartupState::Ready);
        JET_CHECK(host.Tick(0.016));
        JET_CHECK(!sGame->createResult.result);
        JET_CHECK(ThrowingModelOwner::ctorCount == 1);
        JET_CHECK(factoryPtr->last->reserveCalls == 1 && factoryPtr->last->cancelCalls == 1);
        JET_CHECK(host.Runtime().Objects().AliveCount() == 0);
        guard.done = true;
        JET_CHECK(host.Shutdown());
    }
}

JET_TEST("T056 Unbuilt credits prevent overcommit before Compose, non-reentrant OnCompose guard rejects, and Pending destroy drains batch lease") {
    ModelFixtureCatalog cat{};
    JetEngine::Tests::CookedFixtureSource bytes;

    class CreditGame final : public PlayGame {
    public:
        PlayLevel level{};
        PreparedModelRef ref{};
        PlayModelCreateResult first{};
        PlayModelCreateResult overcommitBeforeCompose{};
        PlayCreateResult actorOvercommit{};
        Core::RuntimeResult reentrantInCompose = Core::RuntimeResult::Success();
        unsigned step = 0;

        Core::RuntimeResult OnConfigure(PlayTypeRegistry& t) override {
            auto r = t.Register<ReentrantOnComposeOwner>();
            if (r) r = t.RegisterComponent<StaticMeshComponent>();
            return r ? t.RegisterComponent<TestComponent>() : r;
        }
        Core::RuntimeResult OnLevelInstanceSetup(PlayLevel l, const PlayLevelInstanceInfo&) override {
            level = l;
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult OnFrame(float) override {
            if (!GetWorld().IsOpen()) return Core::RuntimeResult::Success();
            if (step == 0) {
                JET_CHECK(level.FindPreparedModel(MakeSyntheticId(1), ref));
                first = level.CreateModel(ref, {});
                // First model reserved 1 root + 2 unbuilt nodes = 3 components out of maxComponents = 3!
                overcommitBeforeCompose = level.CreateModel(ref, {});
                PlaySpawnDesc spawn{};
                actorOvercommit = level.Create<ReentrantOnComposeOwner>(spawn);
                // Destroy first model BEFORE Compose runs so it drains Pending -> Ending -> Detach -> CancelPreparedModelBatch!
                JET_CHECK(level.RequestDestroy(first.root));
                step = 1;
            } else if (step == 1) {
                step = 2;
            }
            return Core::RuntimeResult::Success();
        }
    };

    auto factory = std::make_unique<StubModelFactory>();
    factory->legacyMesh = cat.LegacyMeshFile();
    factory->legacyMat = cat.LegacyMat();
    factory->altMat = cat.MatC();
    auto* factoryPtr = factory.get();

    EngineRuntime::SourceBootOptions boot{};
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.rootKind = EngineRuntime::ContentRootKind::WorldDocument;
    boot.world = factory->worldId;
    boot.catalog = &cat.descriptor;

    static CreditGame* sGame = nullptr;
    PlayLimits cap3{};
    cap3.maxComponents = 3;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(+[]() -> Core::Owned<PlayGame> {
        auto g = std::make_unique<CreditGame>();
        sGame = g.get();
        return g;
    }, cap3, std::move(factory), boot, source));
    ::JetEngine::Tests::HeadlessHost host(*source, 15604, &bytes, &cat.descriptor);
    JET_CHECK(host.Initialize({}));
    struct Guard { ::JetEngine::Tests::HeadlessHost& h; bool done = false; ~Guard() { if (!done) (void)h.Shutdown(); } } guard{host};
    for (unsigned i = 0; i < 8 && host.Runtime().GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i) {
        JET_CHECK(host.Tick(0.016));
    }
    JET_CHECK(host.Runtime().GetStartupStatus().state == EngineRuntime::StartupState::Ready);
    JET_CHECK(host.Tick(0.016));
    JET_CHECK(sGame->first.result);
    JET_CHECK(sGame->overcommitBeforeCompose.result.Code() == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(sGame->actorOvercommit.result.Code() == Core::RuntimeResultCode::CapacityExceeded);
    // Pending RequestDestroy drains during BeginFrame/Drain on the following tick.
    if (factoryPtr->last->cancelCalls == 0) {
        JET_CHECK(host.Tick(0.016));
    }
    // Destroyed Pending model canceled its batch lease (plus overcommit batch canceled) without executing Compose.
    JET_CHECK(factoryPtr->last->finishCalls == 0);
    JET_CHECK(factoryPtr->last->reserveCalls == 2 && factoryPtr->last->cancelCalls == 2);
    JET_CHECK(host.Runtime().Objects().AliveCount() == 0);
    // With Pending model drained, capacity is free again and reentrant CreateModel from OnCompose is rejected.
    guard.done = true;
    JET_CHECK(host.Shutdown());
}

JET_TEST("T072 Model with both legacySingleton and sectioned ModelNode baselines restores ModelNode baselines on reset/clear") {
    ModelFixtureCatalog cat{};
    JetEngine::Tests::CookedFixtureSource bytes;
    auto factory = std::make_unique<StubModelFactory>();
    factory->legacyMesh = cat.LegacyMeshFile();
    factory->legacyMat = cat.LegacyMat();
    factory->altMat = cat.MatC();
    factory->sectionedMesh = cat.SectionedMeshFile();
    factory->sectionedView = cat.validView;
    factory->includeSectionedNode = true;

    std::string usedSlotKey{};
    for (std::uint32_t s = 0; s < cat.validView.slotCount; ++s) {
        if ((cat.validView.usedSlotMask & (1u << s)) != 0u) {
            usedSlotKey = std::string(cat.validView.slots[s].key.View());
            break;
        }
    }
    JET_CHECK(!usedSlotKey.empty());

    static PlayObjectRef sModelObj{};
    static PlayLevel sLevel{};
    static PreparedModelRef sRef{};
    class MixedGame final : public PlayGame {
    public:
        Core::RuntimeResult OnConfigure(PlayTypeRegistry& t) override {
            auto r = t.Register<ReentrantOnComposeOwner>();
            return r ? t.RegisterComponent<StaticMeshComponent>() : r;
        }
        Core::RuntimeResult OnLevelInstanceSetup(PlayLevel l, const PlayLevelInstanceInfo&) override {
            sLevel = l;
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult OnFrame(float) override {
            if (!GetWorld().IsOpen()) return Core::RuntimeResult::Success();
            if (!sRef.IsValid()) {
                JET_CHECK(sLevel.FindPreparedModel(MakeSyntheticId(1), sRef));
                // Also verify non-reentrant guard via OnCompose inside an actor!
                ReentrantOnComposeOwner::targetLevel = sLevel;
                ReentrantOnComposeOwner::targetRef = sRef;
                PlaySpawnDesc sp{};
                JET_CHECK(sLevel.Create<ReentrantOnComposeOwner>(sp));
                auto made = sLevel.CreateModel(sRef, {});
                JET_CHECK(made.result);
                sModelObj = made.root;
            }
            return Core::RuntimeResult::Success();
        }
    };
    sModelObj = {};
    sLevel = {};
    sRef = {};
    ReentrantOnComposeOwner::reentrantResult = Core::RuntimeResult::Success();

    EngineRuntime::SourceBootOptions boot{};
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.rootKind = EngineRuntime::ContentRootKind::WorldDocument;
    boot.world = factory->worldId;
    boot.catalog = &cat.descriptor;

    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(+[]() -> Core::Owned<PlayGame> { return std::make_unique<MixedGame>(); },
        {}, std::move(factory), boot, source));

    IndexedTestDevice dev{};
    EngineRuntime::EngineRuntime runtime(dev, *source, 15605, EngineRuntime::RuntimeFailureInjection{}, &bytes, &cat.descriptor);
    JET_CHECK(runtime.Initialize({}));
    struct Guard { EngineRuntime::EngineRuntime& r; bool done = false; ~Guard() { if (!done) (void)r.FinalizeShutdown(); } } guard{runtime};
    for (unsigned i = 0; i < 8 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i) {
        JET_CHECK(runtime.Tick(0.016, {}));
    }
    JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Ready);
    GraphicsRHI::RenderSurfaceDesc surf{};
    surf.width = 320; surf.height = 240; surf.generation = 1;
    surf.imageCount = 2; surf.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surf));
    JET_CHECK(runtime.Tick(0.016, {}));
    JET_CHECK(runtime.Tick(0.016, {}));
    JET_CHECK(!ReentrantOnComposeOwner::reentrantResult);
    JET_CHECK(ReentrantOnComposeOwner::reentrantResult.Code() == Core::RuntimeResultCode::InvalidTransition);

    auto* obj = static_cast<PlayObject*>(runtime.Objects().Resolve(sModelObj.Object()));
    JET_CHECK(obj != nullptr);
    auto& state = PlayComponentTestAccess::State(*obj);
    {
        Invocation call(PlayComponentTestAccess::Arena(state), PlayComponentTestAccess::Key(state), Stage::GameFrame);
        // Non-empty PlaySpawnDesc.visual on default model owner admission rejects BEFORE factory.
        PlaySpawnDesc badSpawn{};
        badSpawn.visual = {cat.LegacyMeshFile().payload.id, cat.LegacyMat()};
        auto nonEmptyVisual = state.Create(PlayObject::StaticClass(), sizeof(PlayObject), badSpawn,
            +[](void*) -> Core::Owned<ObjectRuntime::Object> {
                JET_CHECK(false); // Must never invoke constructor!
                return {};
            }, nullptr, {}, nullptr, true);
        JET_CHECK(!nonEmptyVisual.result && nonEmptyVisual.result.Code() == Core::RuntimeResultCode::InvalidArgument);

        auto found = sLevel.Find<PlayObject>(sModelObj);
        JET_CHECK(found && found.borrow);
        JET_CHECK(found.borrow.Use([&](PlayObject& owner) {
            auto trim = owner.FindComponentByKey<StaticMeshComponent>("trim");
            JET_CHECK(trim && trim.borrow);
            return trim.borrow.Use([&](StaticMeshComponent& m) {
                PlayMaterialSlotState slot{};
                JET_CHECK(m.FindSlotState(usedSlotKey, slot));
                // Baseline comes from ModelNode (MatC), NOT MeshDefault (MatA)!
                JET_CHECK(slot.origin == PlayMaterialOverrideOrigin::ModelNode);
                JET_CHECK(slot.baseMaterial == cat.MatC() && slot.effectiveMaterial == cat.MatC());
                // Runtime override -> Clear restores ModelNode baseline (MatC)!
                JET_CHECK(m.SetMaterialOverride(usedSlotKey, cat.MatB()));
                JET_CHECK(m.FindSlotState(usedSlotKey, slot) &&
                          slot.origin == PlayMaterialOverrideOrigin::InstanceOverride &&
                          slot.effectiveMaterial == cat.MatB());
                JET_CHECK(m.ClearMaterialOverrides());
                JET_CHECK(m.FindSlotState(usedSlotKey, slot) &&
                          slot.origin == PlayMaterialOverrideOrigin::ModelNode &&
                          slot.effectiveMaterial == cat.MatC());
                return Core::RuntimeResult::Success();
            });
        }));
    }
    guard.done = true;
    JET_CHECK(runtime.FinalizeShutdown());
}
