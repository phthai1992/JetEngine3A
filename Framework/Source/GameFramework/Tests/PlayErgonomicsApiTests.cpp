#include "GameFrameworkTestFixture.h"
#include "LevelManagerTestFixture.h"
#include "CookedFixtureSource.h"
#include "CameraComponent.h"
#include "PlayInputBindings.h"
#include "PlayLevelHelpers.h"
#include "PointLightComponent.h"
#include "StaticMeshComponent.h"
#include "TestFramework.h"
#include <cmath>
#include <type_traits>

namespace {
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;

static_assert(std::is_trivially_copyable<PlayLevelManager>::value,
              "PlayLevelManager must remain trivially copyable.");

class ErgonomicActor final : public PlayObject {
    JET_OBJECT_BODY(ErgonomicActor, PlayObject)
public:
    explicit ErgonomicActor(int* hits = nullptr) : hits_(hits) {
    }
    int Value() const noexcept {
        return value_;
    }
    void SetValue(int v) noexcept {
        value_ = v;
    }
    PlayComponentRef meshRef{};
    PlayComponentRef cameraRef{};
    PlayComponentRef lightRef{};
    bool inputChecked = false;
    bool inputFocusedOk = false;
    bool inputUnfocusedGated = false;

protected:
    Core::RuntimeResult OnCompose(ComponentBuilder& builder) override {
        auto mesh = builder.AddRoot<StaticMeshComponent>("mesh");
        if (!mesh)
            return mesh.result;
        meshRef = mesh.component;

        Math::Transform camLocal = Math::Transform::Identity();
        camLocal.translation = Math::Vec3{0.0f, 2.0f, 5.0f};
        auto cam = builder.AddToRoot<CameraComponent>("cam", camLocal);
        if (!cam)
            return cam.result;
        cameraRef = cam.component;

        Math::Transform lightLocal = Math::Transform::Identity();
        lightLocal.translation = Math::Vec3{0.0f, 1.0f, 0.0f};
        auto light = builder.AddChild<PointLightComponent>(meshRef, "lamp", lightLocal);
        if (!light)
            return light.result;
        lightRef = light.component;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnStart() override {
        if (hits_)
            ++(*hits_);
        // Verify WithComponent works with both void and RuntimeResult lambdas
        auto r1 = WithComponent<StaticMeshComponent>("mesh", [&](StaticMeshComponent& m) {
            (void)m;
            value_ += 10;
        });
        if (!r1)
            return r1;
        auto r2 = WithComponent<PointLightComponent>(lightRef, [&](PointLightComponent& l) {
            PointLightSettings settings{};
            settings.intensityLumens = 1500.0f;
            return l.SetSettings(settings);
        });
        if (!r2)
            return r2;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnUpdate(float) override {
        PlayInputBindings bindings;
        if (!bindings.BindAction("jump", Application::InputButton::Space))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test",
                                                "BindAction failed");
        if (!bindings.BindAction("jump", Application::InputButton::Enter))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test",
                                                "BindAction alt failed");
        if (!bindings.BindAxis("move_x", Application::InputButton::D, Application::InputButton::A))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test",
                                                "BindAxis X failed");
        if (!bindings.BindAxis("move_y", Application::InputButton::W, Application::InputButton::S))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test",
                                                "BindAxis Y failed");

        auto view = Input();
        Application::InputSnapshot snap{};
        if (!view.ReadSnapshot(snap))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test",
                                                "ReadSnapshot failed");

        if (snap.focused) {
            const bool pressed = bindings.ActionPressed("jump", view) &&
                                 view.WasPressed(Application::InputButton::Space);
            const float ax = bindings.Axis("move_x", view);
            const Math::Vec2 move = bindings.Axis2D("move_x", "move_y", view, true);
            const float len = move.Length();
            const Math::Vec2 delta = view.PointerDelta();
            inputFocusedOk = pressed && std::fabs(ax - 1.0f) < 1e-4f &&
                             std::fabs(len - 1.0f) < 1e-3f &&
                             std::fabs(delta.x - 3.5f) < 1e-4f &&
                             std::fabs(delta.y + 1.25f) < 1e-4f;
        } else {
            const bool gatedAction = !bindings.ActionPressed("jump", view, true) &&
                                     bindings.ActionPressed("jump", view, false);
            const bool gatedAxis = std::fabs(bindings.Axis("move_x", view, true)) < 1e-6f &&
                                   std::fabs(bindings.Axis("move_x", view, false) - 1.0f) < 1e-4f;
            const Math::Vec2 gatedDelta = view.PointerDelta(true);
            inputUnfocusedGated = gatedAction && gatedAxis &&
                                  std::fabs(gatedDelta.x) < 1e-6f &&
                                  std::fabs(gatedDelta.y) < 1e-6f;
        }
        inputChecked = true;
        return Core::RuntimeResult::Success();
    }

private:
    int* hits_ = nullptr;
    int value_ = 0;
};
JET_OBJECT_IMPL_NO_FACTORY(ErgonomicActor, PlayObject)

class BuiltInAutoRegisterGame final : public PlayGame {
public:
    PlayObjectRef actorRef{};
    int startHits = 0;
    bool voidWithOk = false;
    bool resultWithOk = false;
    bool failurePropagated = false;
    bool cameraByOwnerOk = false;
    bool inputFocusedOk = false;
    bool inputUnfocusedGated = false;

protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        // Deliberately register ONLY ErgonomicActor — NO built-in components!
        return types.Register<ErgonomicActor>();
    }

    Core::RuntimeResult OnLevelSetup(PlayWorld world) override {
        PlaySpawnDesc desc{};
        desc.updateEnabled = true;
        auto created = world.Create<ErgonomicActor>(desc, &startHits);
        if (!created)
            return created.result;
        actorRef = created.object;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnFrame(float) override {
        auto world = GetWorld();
        auto rVoid = world.With<ErgonomicActor>(actorRef, [&](ErgonomicActor& a) {
            a.SetValue(a.Value() + 5);
            voidWithOk = (a.Value() >= 15);
            inputFocusedOk = inputFocusedOk || a.inputFocusedOk;
            inputUnfocusedGated = inputUnfocusedGated || a.inputUnfocusedGated;
        });
        if (!rVoid)
            return rVoid;

        auto rRes = world.With<ErgonomicActor>(actorRef, [&](ErgonomicActor& a) {
            resultWithOk = a.meshRef.IsValid() && a.cameraRef.IsValid() && a.lightRef.IsValid();
            return Core::RuntimeResult::Success();
        });
        if (!rRes)
            return rRes;

        auto rFail = world.With<ErgonomicActor>(actorRef, [&](ErgonomicActor&) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument, "Test",
                                                "Expected failure");
        });
        failurePropagated = !rFail && rFail.Code() == Core::RuntimeResultCode::InvalidArgument;

        if (!cameraByOwnerOk) {
            cameraByOwnerOk = world.SetActiveCamera(actorRef).Succeeded();
        }
        return Core::RuntimeResult::Success();
    }
};

class SlotStreamingGame final : public PlayGame {
public:
    PlayStreamTracker tracker{};
    int phase = 0;
    bool loadReachedReady = false;
    bool visibilityToggled = false;
    bool unloadReachedReady = false;

protected:
    Core::RuntimeResult OnFrame(float) override {
        if (!GetWorld().IsOpen())
            return Core::RuntimeResult::Success();
        auto levels = Levels();
        if (phase == 0) {
            auto r = tracker.StartLoad(levels, "room_a");
            if (!r)
                return r.result;
            phase = 1;
            return Core::RuntimeResult::Success();
        }
        if (phase == 1) {
            PlayLevelStatus status{};
            auto poll = tracker.Poll(levels, true, &status);
            if (poll == PlayStreamPoll::Failed)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test",
                                                    "Load stream failed");
            if (poll == PlayStreamPoll::Ready) {
                loadReachedReady = levels.IsLevelReady("room_a", true);
                auto hide = levels.SetLevelVisible("room_a", false);
                auto show = levels.SetLevelVisible("room_a", true);
                visibilityToggled = hide.Succeeded() && show.Succeeded();
                auto unload = tracker.StartUnload(levels, "room_a");
                if (!unload)
                    return unload.result;
                phase = 2;
            }
            return Core::RuntimeResult::Success();
        }
        if (phase == 2) {
            auto poll = tracker.Poll(levels, true);
            if (poll == PlayStreamPoll::Failed)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Test",
                                                    "Unload stream failed");
            if (poll == PlayStreamPoll::Ready) {
                unloadReachedReady = !levels.IsLevelReady("room_a", true);
                phase = 3;
            }
        }
        return Core::RuntimeResult::Success();
    }
};

BuiltInAutoRegisterGame* gAutoGame = nullptr;
Core::Owned<PlayGame> MakeAutoRegisterGame() {
    auto g = std::make_unique<BuiltInAutoRegisterGame>();
    gAutoGame = g.get();
    return g;
}

SlotStreamingGame* gSlotGame = nullptr;
Core::Owned<PlayGame> MakeSlotStreamingGame() {
    auto g = std::make_unique<SlotStreamingGame>();
    gSlotGame = g.get();
    return g;
}

JET_TEST("WP4 auto-registers built-in components, With/WithComponent, ComponentBuilder, SetActiveCamera, and PlayInputBindings") {
    gAutoGame = nullptr;
    GameFrameworkFixture fixture;
    JET_CHECK(fixture.Open(&MakeAutoRegisterGame));

    Application::InputSnapshot focused{};
    focused.sampleSequence = 1;
    focused.focused = true;
    focused.pressed = Application::ToInputButtonMask(Application::InputButton::Space);
    focused.down = Application::ToInputButtonMask(Application::InputButton::D) |
                   Application::ToInputButtonMask(Application::InputButton::W);
    focused.pointerDeltaX = 3.5f;
    focused.pointerDeltaY = -1.25f;
    JET_CHECK(fixture.Host().Tick(0.016, focused));

    Application::InputSnapshot unfocused = focused;
    unfocused.sampleSequence = 2;
    unfocused.focused = false;
    JET_CHECK(fixture.Host().Tick(0.016, unfocused));

    unfocused.sampleSequence = 3;
    JET_CHECK(fixture.Host().Tick(0.016, unfocused));

    JET_CHECK(gAutoGame != nullptr);
    JET_CHECK(gAutoGame->startHits == 1);
    JET_CHECK(gAutoGame->voidWithOk);
    JET_CHECK(gAutoGame->resultWithOk);
    JET_CHECK(gAutoGame->failurePropagated);
    JET_CHECK(gAutoGame->cameraByOwnerOk);
    JET_CHECK(gAutoGame->inputFocusedOk);
    JET_CHECK(gAutoGame->inputUnfocusedGated);
    JET_CHECK(fixture.Close());
}

class SlotKeyProvider final : public IPlayLevelContentSession {
public:
    std::string_view WorldName() const noexcept override {
        return "WP4SlotTest";
    }
    EngineRuntime::InitialLevelSet InitialLevels() const noexcept override {
        EngineRuntime::InitialLevelSet set{};
        set.count = 2;
        std::strcpy(set.levels[0].key.data(), "persistent");
        set.levels[0].asset = ManagerAsset(1);
        set.levels[0].required = true;
        std::strcpy(set.levels[1].key.data(), "room_a");
        set.levels[1].asset = ManagerAsset(2);
        set.levels[1].required = false;
        return set;
    }
    Core::RuntimeResult PrepareOpening(const EngineRuntime::ContentOpeningRequest&,
                                       Asset::AssetAccess,
                                       EngineRuntime::LevelOperationStatus& status) override {
        status.actual = EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult FinishOpening(const EngineRuntime::ContentOpeningRequest&,
                                                   bool) override {
        return {};
    }
    Core::RuntimeResult PrepareLevel(const PlayContentAttempt&, Asset::AssetAccess,
                                     EngineRuntime::LevelOperationStatus& status) override {
        status.actual = EngineRuntime::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult ReleaseLevel(EngineRuntime::ContentOperationId) override {
        return {};
    }
    Core::RuntimeResult Populate(std::uint32_t, PlayLevel, PlayViewpoint&) override {
        return Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult CloseChecked() override {
        return {Core::RuntimeResult::Success(), true};
    }
};

class SlotKeyFactory final : public IPlayLevelContentFactory {
public:
    Core::RuntimeResult CreateSession(PlayPlanStorage,
                                      Core::Owned<IPlayLevelContentSession>& out) override {
        out = std::make_unique<SlotKeyProvider>();
        return Core::RuntimeResult::Success();
    }
};

JET_TEST("WP4 PlayLevelManager slotKey streaming and PlayStreamTracker work end-to-end") {
    ManagerProbe probe{};
    gSlotGame = nullptr;

    Core::Owned<EngineRuntime::IGameInstanceSource> source;
    JET_CHECK(CreatePlayApplication(&MakeSlotStreamingGame, {}, std::make_unique<SlotKeyFactory>(),
                                    probe.boot, source));
    JetEngine::Tests::NullRenderBackend graphics;
    JetEngine::Tests::CookedFixtureSource bytes;
    EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &graphics;
    cfg.gameSource = source.get();
    cfg.sessionGeneration = 24900;
    cfg.assetBytes = &bytes;
    cfg.startupContent = &probe.catalog;
    EngineRuntime::EngineRuntime runtime(std::move(cfg));
    JET_CHECK(runtime.Initialize({}));

    for (int i = 0; i < 64 && (!gSlotGame || gSlotGame->phase < 3); ++i) {
        JET_CHECK(runtime.Tick(0.016, {}));
    }

    JET_CHECK(gSlotGame != nullptr);
    JET_CHECK(gSlotGame->phase == 3);
    JET_CHECK(gSlotGame->loadReachedReady);
    JET_CHECK(gSlotGame->visibilityToggled);
    JET_CHECK(gSlotGame->unloadReachedReady);
    JET_CHECK(runtime.FinalizeShutdown());
}

class AxisIdempotencyActor final : public PlayObject {
    JET_OBJECT_BODY(AxisIdempotencyActor, PlayObject)
public:
    PlayInputBindings bindings{};
    bool repeatedBindOk = false;
    bool accumulatedClampedPosOk = false;
    bool updatedScaleOk = false;
    bool accumulatedClampedNegOk = false;
    int frameIndex = 0;

protected:
    Core::RuntimeResult OnStart() override {
        using Btn = Application::InputButton;
        auto r1 = bindings.BindAxis("MoveForward", Btn::W, Btn::S, 1.0f);
        auto r2 = bindings.BindAxis("MoveForward", Btn::Up, Btn::Down, 1.0f);
        bool allOk = r1.Succeeded() && r2.Succeeded();
        for (std::size_t i = 0; i < PlayInputBindings::kMaxAxisBindings + 4; ++i) {
            if (!bindings.BindAxis("MoveForward", Btn::W, Btn::S, 0.5f).Succeeded()) {
                allOk = false;
                break;
            }
        }
        repeatedBindOk = allOk;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnUpdate(float) override {
        const float val = bindings.Axis("MoveForward", Input());
        if (frameIndex == 0) {
            accumulatedClampedPosOk = std::fabs(val - 1.0f) < 1e-4f;
        } else if (frameIndex == 1) {
            updatedScaleOk = std::fabs(val - 0.5f) < 1e-4f;
        } else if (frameIndex == 2) {
            accumulatedClampedNegOk = std::fabs(val + 1.0f) < 1e-4f;
        }
        ++frameIndex;
        return Core::RuntimeResult::Success();
    }
};
JET_OBJECT_IMPL_NO_FACTORY(AxisIdempotencyActor, PlayObject)

class AxisIdempotencyGame final : public PlayGame {
public:
    PlayObjectRef actorRef{};
    bool repeatedBindOk = false;
    bool accumulatedClampedPosOk = false;
    bool updatedScaleOk = false;
    bool accumulatedClampedNegOk = false;

protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        return types.Register<AxisIdempotencyActor>();
    }

    Core::RuntimeResult OnLevelSetup(PlayWorld world) override {
        PlaySpawnDesc desc{};
        desc.updateEnabled = true;
        auto created = world.Create<AxisIdempotencyActor>(desc);
        if (!created)
            return created.result;
        actorRef = created.object;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnFrame(float) override {
        return GetWorld().With<AxisIdempotencyActor>(actorRef, [&](AxisIdempotencyActor& a) {
            repeatedBindOk = a.repeatedBindOk;
            accumulatedClampedPosOk = a.accumulatedClampedPosOk;
            updatedScaleOk = a.updatedScaleOk;
            accumulatedClampedNegOk = a.accumulatedClampedNegOk;
        });
    }
};

AxisIdempotencyGame* gAxisGame = nullptr;
Core::Owned<PlayGame> MakeAxisIdempotencyGame() {
    auto g = std::make_unique<AxisIdempotencyGame>();
    gAxisGame = g.get();
    return g;
}

JET_TEST("WP5.1 PlayInputBindings::BindAxis is idempotent per button pair and clamps distinct pairs") {
    gAxisGame = nullptr;
    GameFrameworkFixture fixture;
    JET_CHECK(fixture.Open(&MakeAxisIdempotencyGame));

    using Btn = Application::InputButton;
    Application::InputSnapshot snap{};
    snap.focused = true;

    snap.sampleSequence = 1;
    snap.down = Application::ToInputButtonMask(Btn::W) | Application::ToInputButtonMask(Btn::Up);
    JET_CHECK(fixture.Host().Tick(0.016, snap));

    snap.sampleSequence = 2;
    snap.down = Application::ToInputButtonMask(Btn::W);
    JET_CHECK(fixture.Host().Tick(0.016, snap));

    snap.sampleSequence = 3;
    snap.down = Application::ToInputButtonMask(Btn::S) | Application::ToInputButtonMask(Btn::Down);
    JET_CHECK(fixture.Host().Tick(0.016, snap));

    snap.sampleSequence = 4;
    JET_CHECK(fixture.Host().Tick(0.016, snap));

    JET_CHECK(gAxisGame != nullptr);
    JET_CHECK(gAxisGame->repeatedBindOk);
    JET_CHECK(gAxisGame->accumulatedClampedPosOk);
    JET_CHECK(gAxisGame->updatedScaleOk);
    JET_CHECK(gAxisGame->accumulatedClampedNegOk);
    JET_CHECK(fixture.Close());
}

} // namespace
