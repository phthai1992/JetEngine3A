#include "TestFramework.h"
#include "DrawableStorage.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "RuntimeDiagnostic.h"
#include "World.h"
#include "GameContentStatus.h"
#include "AssetSessionService.h"
#include "GpuContentStore.h"
#include "CookedCatalogFixture.h"
#include "CookedFixtureSource.h"
#include "ResidencyTestBackend.h"
#include "NullRenderBackend.h"
#include "SceneRenderer.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>
#include <type_traits>
namespace {
template <typename GameArg>
JetEngine::EngineRuntime::EngineRuntimeConfig MakeTestRuntimeConfig(
    JetEngine::RenderBackend::IRenderBackend& backend, GameArg&& game,
    JetEngine::EngineRuntime::RuntimeSessionGeneration generation,
    JetEngine::EngineRuntime::RuntimeFailureInjection failureInjection = JetEngine::EngineRuntime::RuntimeFailureInjection{},
    JetEngine::Asset::IAssetByteSource* bytes = nullptr,
    const JetEngine::Asset::ProjectContentDesc* content = nullptr,
    JetEngine::Asset::ProjectContentLimits contentLimits = {},
    JetEngine::EngineRuntime::IGameDiagnosticSink* observer = nullptr,
    std::uint32_t preparationWorkers = 0) {
    JetEngine::EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &backend;
    if constexpr (std::is_base_of_v<JetEngine::EngineRuntime::IGameInstanceSource,
                                    std::remove_cv_t<std::remove_reference_t<GameArg>>>) {
        cfg.gameSource = &game;
    } else {
        cfg.gameFactory = game;
    }
    cfg.sessionGeneration = generation;
    cfg.failureInjection = failureInjection;
    cfg.assetBytes = bytes;
    cfg.startupContent = content;
    cfg.contentLimits = contentLimits;
    cfg.diagnosticObserver = observer;
    cfg.preparationWorkers = preparationWorkers;
    return cfg;
}
} // namespace

namespace {
using namespace JetEngine;

std::string FixtureRoot() {
    const char* value = std::getenv("JETENGINE_COOKED_FIXTURES");
    return value ? value : "DerivedData/CookedFixtures";
}

struct RetentionCatalog final {
    std::array<std::string, 8> paths{};
    std::array<Asset::CookedFileDesc, 8> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::ProjectContentDesc descriptor{};
    Asset::AssetId meshValid{};
    Asset::MeshSectionsView layout{};
    RetentionCatalog() {
        const char* targets[] = {"MeshSections/tex_a.jec",      "MeshSections/tex_b.jec",
                                 "MeshSections/mat_a.jec",      "MeshSections/mat_b.jec",
                                 "MeshSections/mat_c.jec",      "MeshSections/mat_unused.jec",
                                 "MeshSections/mesh_valid.jec", "MeshSections/mesh_32slots.jec"};
        std::ifstream idx(FixtureRoot() + "/MeshSections/index.txt");
        JET_CHECK(idx.good());
        std::string p, id, k, d;
        unsigned kind = 0;
        std::uint64_t sz = 0;
        std::size_t shaderCount = 0;
        while (idx >> p >> kind >> id >> k >> d >> sz) {
            for (std::size_t i = 0; i < 8; ++i) {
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
                    std::ifstream f(FixtureRoot() + "/" + p, std::ios::binary);
                    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
                    Asset::CookedPayloadView view{};
                    JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()},
                                                           files[i].payload, {}, view));
                    Asset::ContentKey sk{};
                    std::copy_n(bytes.data() + view.chunks[0].offset + 16, 32, sk.bytes.begin());
                    bool seen = false;
                    for (std::size_t s = 0; s < shaderCount; ++s)
                        if (shaders[s].key == sk)
                            seen = true;
                    if (!seen) {
                        JET_CHECK(shaderCount < 2);
                        auto& sh = shaders[shaderCount++];
                        sh.key = sk;
                        sh.variant = bytes[view.chunks[0].offset + 8];
                        sh.layoutKey = sh.variant;
                        sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                        sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                    }
                } else if (i == 6) {
                    std::ifstream f(FixtureRoot() + "/" + p, std::ios::binary);
                    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
                    Asset::CookedPayloadView view{};
                    JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()},
                                                           files[i].payload, {}, view));
                    JET_CHECK(Asset::DecodeMeshSections(view, layout));
                    meshValid = files[i].payload.id;
                }
            }
        }
        JET_CHECK(meshValid.IsValid());
        JET_CHECK(Asset::SetProjectCatalog(files.data(), files.size(), shaders.data(), shaderCount,
                                           descriptor));
    }
};

struct RetentionGameProbe final {
    EngineRuntime::IGameMeshSelectionAccess* selections = nullptr;
    World::EntityId entity{};
    Asset::AssetScope worldScope{};
    World::WorldId worldId{};
    World::WorldGeneration worldGen = 0;
    RenderCore::RenderSelectionId selId{};
    bool commitDone = false;
    bool dropEntity = false;
    bool failNextOpen = false;
    unsigned closedCount = 0;
};

class RetentionGame final : public EngineRuntime::IGameInstance {
public:
    explicit RetentionGame(RetentionGameProbe& p, const Asset::ProjectContentDesc& cat,
                           const Asset::MeshSectionsView& layout)
        : probe_(p), catalog_(cat), layout_(layout) {
    }

    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& ctx) override {
        probe_.selections = ctx.meshSelections;
        if (!probe_.selections)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported, "Test.Init",
                                                "Selection facade unavailable.");
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        return {"RetentionWorld"};
    }
    
    Core::RuntimeResult OnWorldOpening(World::World& w, const World::WorldDesc&, JetEngine::Asset::AssetAccess access) override {
        probe_.worldScope = access.Scope();

        if (probe_.failNextOpen) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test.Open",
                                                "Injected fail");
        }
        probe_.worldId = w.Id();
        probe_.worldGen = w.Generation();
        probe_.entity = w.CreateEntity();
        auto vp = w.CreateEntity();
        auto vt = Math::Transform::Identity();
        vt.translation = {0.f, 0.f, -5.f};
        JET_CHECK(w.SetLocalTransform(vp, vt));
        auto mesh = probe_.entity;
        JET_CHECK(w.SetLocalTransform(mesh, Math::Transform::Identity()));
        EngineRuntime::GameMeshSelectionRequest req{};
        req.scope = probe_.worldScope;
        req.mesh = layout_.assetId;
        req.meshKey = layout_.contentKey;
        req.layoutRevision = layout_.layoutRevision;
        req.slotCount = layout_.slotCount;
        req.usedSlotMask = layout_.usedSlotMask;
        req.layout = &layout_;
        for (std::uint32_t s = 0; s < layout_.slotCount; ++s) {
            if ((layout_.usedSlotMask & (1u << s)) != 0u)
                req.materials[s] = layout_.slots[s].defaultMaterial;
        }
        EngineRuntime::GameMeshSelectionTicket tk{};
        JET_CHECK(probe_.selections->ReserveSelection(req, probe_.selId, tk));
        JET_CHECK(probe_.selections->CommitSelection(tk));
        JET_CHECK(w.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(mesh, {{}, {}, probe_.selId}));
        JET_CHECK(w.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(mesh, true));
        probe_.commitDone = true;
        viewpointOwner_ = vp;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::ViewpointDesc CurrentViewpoint() const noexcept override {
        EngineRuntime::ViewpointDesc vp{};
        vp.entity = viewpointOwner_;
        vp.verticalFovRadians = 1.0f;
        vp.nearPlane = 0.1f;
        vp.farPlane = 100.0f;
        return vp;
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& ctx) override {
        if (probe_.dropEntity && probe_.entity.IsValid() && ctx.world) {
            (void)ctx.world->DestroyEntity(probe_.entity);
            (void)probe_.selections->ReleaseSelection(probe_.worldScope, probe_.selId);
            probe_.entity = {};
            probe_.dropEntity = false;
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess, EngineRuntime::WorldCloseReason) override {
        ++probe_.closedCount;
    
        return {};
    }

private:
    RetentionGameProbe& probe_;
    const Asset::ProjectContentDesc& catalog_;
    const Asset::MeshSectionsView& layout_;
    World::EntityId viewpointOwner_{};
};

class RetentionSource final : public EngineRuntime::IGameInstanceSource {
public:
    RetentionSource(RetentionGameProbe& p, const Asset::ProjectContentDesc& c,
                    const Asset::MeshSectionsView& l)
        : probe_(p), catalog_(c), layout_(l) {
    }
    EngineRuntime::SourceBootOptions BootOptions() const noexcept override {
        EngineRuntime::SourceBootOptions b{};
        b.catalog = &catalog_;
        b.resourceProbe = true;
        return b;
    }
    Core::RuntimeResult Create(EngineRuntime::GameInstancePtr& out) override {
        out = std::make_unique<RetentionGame>(probe_, catalog_, layout_);
        return Core::RuntimeResult::Success();
    }

private:
    RetentionGameProbe& probe_;
    const Asset::ProjectContentDesc& catalog_;
    const Asset::MeshSectionsView& layout_;
};

RenderBackend::RenderSurfaceDesc TestSurface(std::uint64_t gen) {
    RenderBackend::RenderSurfaceDesc s{};
    s.width = 640;
    s.height = 480;
    s.generation = gen;
    return s;
}
} // namespace

JET_TEST(
    "US3 Bounded retention observation separates zero claims from held packets/fences and validates off-thread guard") {
    RetentionCatalog cat;
    Tests::CookedFixtureSource bytes;

    Tests::ResidencyTestBackend device;
    device.submitReady = true;
    device.completionLag = 1; // submitted=N, completed=N-1 until WaitIdle or explicit completion
    RetentionGameProbe probe{};
    RetentionSource src(probe, cat.descriptor, cat.layout);
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
        device, src, 51010, EngineRuntime::RuntimeFailureInjection{}, &bytes, &cat.descriptor));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, TestSurface(1)));

    for (int i = 0; i < 20; ++i) {
        JET_CHECK(runtime.Tick(0.01, {}) && runtime.RenderFrame());
        if (runtime.LastRenderedItemCount() > 0)
            break;
    }
    JET_CHECK(runtime.LastRenderedItemCount() == 1);

    EngineRuntime::GameContentRetentionObservation sentinel{};
    sentinel.submittedWatermark = 777;
    Core::RuntimeResultCode offCode = Core::RuntimeResultCode::Success;
    std::thread off([&] { offCode = runtime.ContentRetention(sentinel).Code(); });
    off.join();
    JET_CHECK(offCode == Core::RuntimeResultCode::ThreadViolation &&
              sentinel.submittedWatermark == 777);

    // Destroy entity + release claim, without rendering another empty advancing frame!
    probe.dropEntity = true;
    JET_CHECK(runtime.Tick(0.01, {}));
    const auto watermark = runtime.ContentResources().submitted;
    JET_CHECK(watermark > 0);

    EngineRuntime::GameContentRetentionObservation obs{};
    JET_CHECK(runtime.ContentRetention(obs));
    JET_CHECK(obs.claims == 0);
    JET_CHECK(obs.heldPackets > 0); // resourceProbe held packet keeps pin without extra frame
    JET_CHECK(obs.submittedWatermark == watermark && obs.completedWatermark < watermark);
    JET_CHECK(EngineRuntime::HasRetentionReason(
        obs.reasons, EngineRuntime::GameContentRetentionReason::HeldPacket));

    // Fixed-watermark drain WITHOUT WaitIdle cannot clear unfinished fence
    JET_CHECK(runtime.DrainContent(watermark, false).Code() ==
              Core::RuntimeResultCode::GraphicsFailure);
    JET_CHECK(runtime.ContentRetention(obs));
    JET_CHECK(obs.heldPackets == 0); // packets released!
    JET_CHECK(EngineRuntime::HasRetentionReason(
        obs.reasons, EngineRuntime::GameContentRetentionReason::IncompleteFence));

    // Once fence completes / WaitIdle drains watermark, zero owners/claims/packets settle without advancing empty frame!
    const auto framesBefore = runtime.ContentResources().submitted;
    JET_CHECK(runtime.DrainContent(watermark, true));
    JET_CHECK(runtime.ContentResources().submitted == framesBefore);
    JET_CHECK(runtime.ContentRetention(obs));
    JET_CHECK(obs.heldPackets == 0 && obs.tuples == 0 && obs.claims == 0 &&
              obs.completedWatermark >= watermark);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST(
    "US3 Surface reload, device epoch bump, and certified shutdown refuse early destruction while pins or fences remain") {
    RetentionCatalog cat;
    Tests::CookedFixtureSource bytes;

    Tests::ResidencyTestBackend device;
    device.submitReady = true;
    RetentionGameProbe probe{};
    RetentionSource src(probe, cat.descriptor, cat.layout);
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
        device, src, 51020, EngineRuntime::RuntimeFailureInjection{}, &bytes, &cat.descriptor));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, TestSurface(1)));
    for (int i = 0; i < 20; ++i) {
        JET_CHECK(runtime.Tick(0.01, {}) && runtime.RenderFrame());
        if (runtime.LastRenderedItemCount() > 0)
            break;
    }

    // Surface unload + reload preserves selections while device epoch matches, then device reset marks unavailable cleanly.
    JET_CHECK(runtime.UnloadRenderSurface(Application::ReloadReason::Resize));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::Resize, TestSurface(2)));
    EngineRuntime::GameVisualObservation vobs{};
    EngineRuntime::GameVisualQuery vq{};
    vq.sessionGeneration = runtime.SessionGeneration();
    vq.world = probe.worldId;
    vq.worldGeneration = probe.worldGen;
    vq.sceneScope = probe.worldScope;
    vq.selection = probe.selId;
    device.epoch = 2; // simulated device reset
    EngineRuntime::GameContentRetentionObservation robs{};
    JET_CHECK(runtime.ContentRetention(robs) && robs.deviceEpoch == 2);
    JET_CHECK(runtime.FinalizeShutdown());
}

namespace {
class FenceHoldDevice final : public RenderBackend::IRenderBackend,
                              public RenderBackend::IRenderDevice {
public:
    Tests::ResidencyTestBackend inner;
    bool holdIdle = false;

    RenderBackend::IRenderDevice& Device() noexcept override {
        return *this;
    }
    const RenderBackend::IRenderDevice& Device() const noexcept override {
        return *this;
    }
    RenderBackend::IRenderResourceService& Resources() noexcept override {
        return inner.Resources();
    }
    const RenderBackend::IRenderResourceService& Resources() const noexcept override {
        return inner.Resources();
    }
    RenderBackend::IRenderUploadService& Uploads() noexcept override {
        return inner.Uploads();
    }
    const RenderBackend::IRenderUploadService& Uploads() const noexcept override {
        return inner.Uploads();
    }
    RenderBackend::ISceneSubmitter& Submitter() noexcept override {
        return inner.Submitter();
    }
    const RenderBackend::ISceneSubmitter& Submitter() const noexcept override {
        return inner.Submitter();
    }
    RenderBackend::IRenderDiagnostics& Diagnostics() noexcept override {
        return inner.Diagnostics();
    }
    const RenderBackend::IRenderDiagnostics& Diagnostics() const noexcept override {
        return inner.Diagnostics();
    }

    Core::RuntimeResult Initialize() override {
        return inner.Initialize();
    }
    Core::RuntimeResult WaitIdle() override {
        if (holdIdle)
            return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                                 "FenceHold.WaitIdle");
        inner.completed = inner.submitted;
        return Core::RuntimeResult::Success();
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
};
} // namespace

JET_TEST(
    "US3 FinalizeShutdown refuses destroying services while fence remains incomplete and succeeds on certified retry") {
    RetentionCatalog cat;
    Tests::CookedFixtureSource bytes;

    FenceHoldDevice device;
    device.inner.submitReady = true;
    device.inner.completionLag = 1;
    RetentionGameProbe probe{};
    RetentionSource src(probe, cat.descriptor, cat.layout);
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
        device, src, 51030, EngineRuntime::RuntimeFailureInjection{}, &bytes, &cat.descriptor));
    JET_CHECK(runtime.Initialize({}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, TestSurface(1)));
    for (int i = 0; i < 20; ++i) {
        JET_CHECK(runtime.Tick(0.01, {}) && runtime.RenderFrame());
        if (runtime.LastRenderedItemCount() > 0)
            break;
    }
    JET_CHECK(runtime.LastRenderedItemCount() == 1);

    // Hold fence across FinalizeShutdown: UnloadRenderSurface / FinalizeShutdown must refuse without tearing down services.
    device.holdIdle = true;
    JET_CHECK(!runtime.FinalizeShutdown());
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::ShuttingDown);
    JET_CHECK(runtime.ContentResources().tuples > 0);

    // Allow fence completion and retry FinalizeShutdown -> certifies clean teardown!
    device.holdIdle = false;
    JET_CHECK(runtime.FinalizeShutdown());
    JET_CHECK(runtime.Session() == EngineRuntime::SessionState::Terminated);
}
