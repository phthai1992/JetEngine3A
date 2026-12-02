#pragma once
// Explicit lower-seat fixture: no semantic codec/package behavior is inferred.
#include "Host/PlayApplication.h"
#include "PlayLevelManager.h"
#include "PlayObject.h"
#include "ComponentBuilder.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "CookedFixtureSource.h"
#include "TestFramework.h"
namespace JetEngine::GameFramework::Tests {
inline Asset::AssetId ManagerAsset(unsigned value) {
    Asset::AssetId id;
    id.bytes[0] = static_cast<std::uint8_t>(value);
    return id;
}
enum class ManagerPhase {
    Configure,
    Setup,
    Prepare,
    Start,
    Ready,
    Frame,
    Update,
    Closing,
    Stop,
    Release,
    Shutdown,
    Constructor
};
struct ManagerProbe {
    using Action = Core::RuntimeResult (*)(PlayLevelManager, ManagerProbe&, ManagerPhase,
                                           Asset::AssetId);
    Action action = nullptr;
    PlayGame* game = nullptr;
    bool failStartup = false, failCandidate = false, finished = false, objectIssuer = false;
    std::string failure;
    Core::RuntimeResult (*configure)(PlayTypeRegistry&) = nullptr;
    Core::RuntimeResult (*compose)(ComponentBuilder&, Asset::AssetId) = nullptr;
    bool retainProvider = false;
    unsigned providerCloses = 0, providerDestroyed = 0;
    unsigned phase = 0, calls = 0, initialRequired = 1;
    Core::RuntimeResultCode configureCode = Core::RuntimeResultCode::Success;
    std::array<unsigned, 8> prepares{}, populates{}, stops{}, releases{};
    PlayContentRequestId load{}, preload{}, unload{}, opened{}, command{}, startup{};
    PlayLevelStatus observation{};
    PlayLevelManager retained{}, constructorManager{};
    Core::RuntimeResultCode constructorCode = Core::RuntimeResultCode::Success,
                            constructorOwnCode = Core::RuntimeResultCode::Success;
    ManagerPhase commandPhase = ManagerPhase::Ready;
    unsigned commandKind = 0;
    bool issued = false;
    bool visualPair = false;
    PlayVisual visual{};
    PlayObjectRef visibleMember{}, hiddenMember{};
    std::array<unsigned, 8> updates{};
    std::array<Asset::CookedFileDesc, 9> files{};
    Asset::ProjectContentDesc catalog{};
    EngineRuntime::SourceBootOptions boot{};
    ManagerProbe() {
        static const char* paths[] = {"Cooked/manager-main.jec",       "Cooked/manager-peer.jec",
                                      "Cooked/manager-candidate.jec",  "Cooked/manager-spare.jec",
                                      "Cooked/manager-unadmitted.jec", "Cooked/manager-world.jec"};
        for (unsigned i = 0; i < 6; ++i) {
            auto& f = files[i];
            f.path = paths[i];
            f.payload.id = ManagerAsset(i + 1);
            f.payload.key.bytes[0] = static_cast<std::uint8_t>(i + 1);
            f.payload.digest.bytes[0] = static_cast<std::uint8_t>(i + 1);
            f.payload.kind =
                i == 5 ? Asset::AssetKind::WorldDocument : Asset::AssetKind::LevelDocument;
            f.payload.byteSize = 165;
        }
        JET_CHECK(Asset::SetProjectCatalog(files.data(), 6, nullptr, 0, catalog));
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
        boot.level = ManagerAsset(1);
        boot.catalog = &catalog;
    }
    Core::RuntimeResult Call(PlayLevelManager manager, ManagerPhase stage,
                             Asset::AssetId asset = {}) {
        try {
            return action ? action(manager, *this, stage, asset) : Core::RuntimeResult::Success();
        } catch (const std::exception& e) {
            failure = e.what();
            throw;
        }
    }
};
extern ManagerProbe* activeManagerProbe;
class ManagerActor final : public PlayObject {
    JET_OBJECT_BODY(ManagerActor, PlayObject)
public:
    explicit ManagerActor(Asset::AssetId asset) : asset_(asset) {
        auto& p = *activeManagerProbe;
        PlayContentStatistics stats;
        p.constructorManager = p.game->GetLevelManager();
        p.constructorCode = p.constructorManager.ContentStatistics(stats).Code();
        p.constructorOwnCode = GetLevelManager().ContentStatistics(stats).Code();
        (void)p.Call({}, ManagerPhase::Constructor, asset_);
    }

private:
    Core::RuntimeResult OnCompose(ComponentBuilder& b) override {
        return activeManagerProbe->compose ? activeManagerProbe->compose(b, asset_)
                                           : Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnPrepare() override {
        return activeManagerProbe->Call(GetLevelManager(), ManagerPhase::Prepare, asset_);
    }
    Core::RuntimeResult OnStart() override {
        return activeManagerProbe->Call(GetLevelManager(), ManagerPhase::Start, asset_);
    }
    Core::RuntimeResult OnUpdate(float) override {
        ++activeManagerProbe->updates[asset_.bytes[0]];
        return activeManagerProbe->Call(GetLevelManager(), ManagerPhase::Update, asset_);
    }
    Core::RuntimeResult OnStop(PlayEndReason) override {
        ++activeManagerProbe->stops[asset_.bytes[0]];
        return activeManagerProbe->Call(GetLevelManager(), ManagerPhase::Stop, asset_);
    }
    Core::RuntimeResult OnRelease() override {
        ++activeManagerProbe->releases[asset_.bytes[0]];
        return activeManagerProbe->Call(GetLevelManager(), ManagerPhase::Release, asset_);
    }
    Asset::AssetId asset_{};
};
class ManagerGame final : public PlayGame {
public:
    explicit ManagerGame(ManagerProbe& p) : p_(p) {
        p_.game = this;
    }

private:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto r = types.RegisterClass(ManagerActor::StaticClass());
        if (r && p_.configure)
            r = p_.configure(types);
        return r ? p_.Call(GetLevelManager(), ManagerPhase::Configure) : r;
    }
    Core::RuntimeResult OnLevelInstanceSetup(PlayLevel,
                                             const PlayLevelInstanceInfo& info) override {
        return p_.Call(GetLevelManager(), ManagerPhase::Setup, info.levelAsset);
    }
    Core::RuntimeResult OnLevelInstanceReady(PlayLevel,
                                             const PlayLevelInstanceInfo& info) override {
        auto r = p_.Call(GetLevelManager(), ManagerPhase::Ready, info.levelAsset);
        if (r && p_.failCandidate && info.levelAsset == ManagerAsset(3))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Manager.Fixture.Ready", "Rollback",
                                                Core::RuntimeResultSeverity::Recoverable);
        return r;
    }
    Core::RuntimeResult OnFrame(float) override {
        return p_.Call(GetLevelManager(), ManagerPhase::Frame);
    }
    Core::RuntimeResult OnLevelClosing(PlayEndReason) override {
        return p_.Call(GetLevelManager(), ManagerPhase::Closing);
    }
    Core::RuntimeResult OnShutdown() override {
        return p_.Call(GetLevelManager(), ManagerPhase::Shutdown);
    }
    ManagerProbe& p_;
};
inline Core::Owned<PlayGame> MakeManagerGame() {
    return std::make_unique<ManagerGame>(*activeManagerProbe);
}
class ManagerProvider final : public IPlayLevelContentSession {
public:
    explicit ManagerProvider(ManagerProbe& p) : p_(p) {
    }
    ~ManagerProvider() override {
        ++p_.providerDestroyed;
    }
    std::string_view WorldName() const noexcept override {
        return "Explicit manager lower seats";
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet set;
        set.count = 4;
        for (unsigned i = 0; i < 4; ++i) {
            set.levels[i].asset = ManagerAsset(i + 1);
            set.levels[i].required = i < p_.initialRequired;
        }
        return set;
    }
    Core::RuntimeResult PrepareOpening(const EngineRuntime::ContentOpeningRequest& request,
                                       Asset::AssetAccess,
                                       EngineRuntime::LevelOperationStatus& status) override {
        auto id = request.operation;
        p_.startup = {id.domain, id.world, id.attempt, id.slot, id.generation};
        if (p_.failStartup)
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Manager.Fixture.Startup", "Worldless",
                                                Core::RuntimeResultSeverity::Recoverable);
        status.actual = EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult FinishOpening(const EngineRuntime::ContentOpeningRequest&,
                                                   bool) override {
        return {};
    }
    Core::RuntimeResult PrepareLevel(const PlayContentAttempt& request, Asset::AssetAccess,
                                     EngineRuntime::LevelOperationStatus& status) override {
        assets_[request.operation.slot] = request.level;
        ++p_.prepares[request.level.bytes[0]];
        status.actual = EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult ReleaseLevel(EngineRuntime::ContentOperationId) override {
        return {};
    }
    Core::RuntimeResult Populate(std::uint32_t slot, PlayLevel level, PlayViewpoint&) override {
        const auto asset = assets_[slot].IsValid() ? assets_[slot] : ManagerAsset(slot + 1);
        ++p_.populates[asset.bytes[0]];
        PlaySpawnDesc spawn;
        spawn.updateEnabled = true;
        if (p_.visualPair && asset == ManagerAsset(5))
            spawn.visual = p_.visual;
        auto made = level.Create<ManagerActor>(spawn, asset);
        if (!made)
            return made.result;
        if (p_.visualPair && asset == ManagerAsset(5)) {
            p_.visibleMember = made.object;
            spawn.visible = false;
            made = level.Create<ManagerActor>(spawn, asset);
            if (!made)
                return made.result;
            p_.hiddenMember = made.object;
        }
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult CloseChecked() override {
        ++p_.providerCloses;
        return {Core::RuntimeResult::Success(), !p_.retainProvider};
    }

private:
    ManagerProbe& p_;
    std::array<Asset::AssetId, 16> assets_{};
};
class ManagerFactory final : public IPlayLevelContentFactory {
public:
    explicit ManagerFactory(ManagerProbe& p) : p_(p) {
    }
    Core::RuntimeResult CreateSession(PlayPlanStorage,
                                      Core::Owned<IPlayLevelContentSession>& out) override {
        out = std::make_unique<ManagerProvider>(p_);
        return Core::RuntimeResult::Success();
    }

private:
    ManagerProbe& p_;
};
class ManagerFixture final {
public:
    ~ManagerFixture() {
        if (runtime)
            (void)runtime->FinalizeShutdown();
        runtime.reset();
        source.reset();
    }
    Core::RuntimeResult Open(ManagerProbe& probe) {
        activeManagerProbe = &probe;
        if (probe.visualPair) {
            visualContent = std::make_unique<JetEngine::Tests::FixtureProjectRecords>("Sandbox");
            for (unsigned i = 0; i < 3; ++i)
                probe.files[i + 6] = visualContent->descriptor.files[i];
            probe.visual = {probe.files[6].payload.id, probe.files[8].payload.id};
            JET_CHECK(Asset::SetProjectCatalog(
                probe.files.data(), 9, visualContent->descriptor.shaders.data(),
                visualContent->descriptor.shaderCount, probe.catalog));
        }
        auto r = CreatePlayApplication(MakeManagerGame, {}, std::make_unique<ManagerFactory>(probe),
                                       probe.boot, source);
        if (!r)
            return r;
        EngineRuntime::EngineRuntimeConfig cfg{};
        cfg.renderBackend = &graphics;
        cfg.gameSource = source.get();
        cfg.sessionGeneration = 23900;
        cfg.assetBytes = &bytes;
        cfg.startupContent = &probe.catalog;
        runtime = std::make_unique<EngineRuntime::EngineRuntime>(std::move(cfg));
        return runtime->Initialize({});
    }
    Core::RuntimeResult Tick() {
        return runtime->Tick(.01, {});
    }
    void Ready() {
        for (unsigned i = 0;
             i < 8 && runtime->GetStartupStatus().state == EngineRuntime::StartupState::Preparing;
             ++i)
            JET_CHECK(Tick());
        JET_CHECK(runtime->GetStartupStatus().state == EngineRuntime::StartupState::Ready);
    }
    JetEngine::Tests::NullRenderBackend graphics;
    JetEngine::Tests::CookedFixtureSource bytes;
    Core::Owned<JetEngine::Tests::FixtureProjectRecords> visualContent;
    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    Core::Owned<EngineRuntime::EngineRuntime> runtime;
};
}
