#include "SandboxComponents.h"
#include "PlayLevelManager.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include <cmath>
#include <cstdio>
#include "SandboxLevelStreamingApplication.h"
#include "Host/LevelStreamingApplication.h"
namespace JetEngine::Sandbox {
Core::Owned<GameFramework::PlayGame> CreateSandboxLevelStreamingGame();
Core::Owned<GameFramework::PlayGame> CreateSandboxLevelStreamingProbeGame();
Core::Owned<GameFramework::PlayGame> CreateSandboxComponentProbeGame();
Core::Owned<GameFramework::PlayGame> CreateSandboxMeshModelProbeGame();
Core::Owned<GameFramework::PlayGame> CreateSandboxModelPrototypeGame();
namespace {
struct MoverConfig {
    float speed = 0;
};
class SavedMover final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(SavedMover, GameFramework::PlayObject)
public:
    explicit SavedMover(const MoverConfig& config) : speed_(config.speed) {
    }

private:
    Core::RuntimeResult OnPrepare() override {
        return GetTransform(initial_);
    }
    Core::RuntimeResult OnUpdate(float delta) override {
        Math::Transform t = Math::Transform::Identity();
        auto r = GetTransform(t);
        if (!r)
            return r;
        t.translation += Math::Vec3(speed_ * delta, 0, 0);
        return SetTransform(t);
    }
    float speed_ = 0;
    Math::Transform initial_ = Math::Transform::Identity();
};
JET_OBJECT_IMPL_NO_FACTORY(SavedMover, GameFramework::PlayObject)
Core::RuntimeResult DecodeMover(SceneFramework::WorldValue data,
                                SceneFramework::PlanDecodeContext& context, const void*& out) {
    double speed = 0;
    if (data.Kind() != SceneFramework::WorldValueKind::Table || data.Size() != 1 ||
        !data.Get("speed").Number(speed) || !std::isfinite(speed) || speed < -10 || speed > 10)
        return SceneFramework::DocumentError("sandbox.saved_mover speed");
    MoverConfig* config = nullptr;
    auto r = context.Create(config, MoverConfig{static_cast<float>(speed)});
    if (r)
        out = config;
    return r;
}
Core::RuntimeResult Dependencies(SceneFramework::WorldValue, const void*,
                                 SceneFramework::CodecDependencies& out) {
    out = {};
    return Core::RuntimeResult::Success();
}
GameFramework::PlayCreateResult ConstructMover(GameFramework::PlayLevel level,
                                               const GameFramework::PlaySpawnDesc& spawn,
                                               const void* config) {
    return level.Create<SavedMover>(spawn, *static_cast<const MoverConfig*>(config));
}

Core::RuntimeResult DecodeComponent(SceneFramework::WorldValue data,
                                    SceneFramework::PlanDecodeContext& context, const void*& out) {
    std::int64_t value = 0;
    if (data.Kind() != SceneFramework::WorldValueKind::Table || data.Size() != 1 ||
        !data.Get("maximum").Integer(value) || value < 1 || value > 10000)
        return SceneFramework::DocumentError("sandbox.health maximum");
    int* settings = nullptr;
    auto r = context.Create(settings, static_cast<int>(value));
    if (r)
        out = settings;
    return r;
}
GameFramework::PlayComponentCreateResult
ConstructComponent(GameFramework::ComponentBuilder& builder,
                   const GameFramework::ComponentSpawnDesc& spawn, const void* config) {
    return builder.AddComponent<SandboxHealthComponent>(spawn, *static_cast<const int*>(config));
}
SceneFramework::ComponentTypeCodec ComponentCodec() {
    return {
        "sandbox.health",  1, &SandboxHealthComponent::StaticClass(), DecodeComponent, Dependencies,
        ConstructComponent};
}

Asset::AssetId ParseId(const char* text) {
    Asset::AssetId id;
    (void)Asset::TryParseAssetId(text, id);
    return id;
}
bool HasVisualId(const Asset::AssetId* items, std::uint32_t count, Asset::AssetId id) {
    for (std::uint32_t i = 0; i < count; ++i)
        if (items[i] == id)
            return true;
    return false;
}
class SandboxMeshSectionsGame final : public GameFramework::PlayGame {
    Core::RuntimeResult OnConfigure(GameFramework::PlayTypeRegistry& types) override {
        auto r = RegisterSandboxComponents(types);
        if (r)
            r = types.RegisterComponent<GameFramework::StaticMeshComponent>();
        return r ? types.RegisterComponent<GameFramework::CameraComponent>() : r;
    }
    Core::RuntimeResult OnLevelInstanceSetup(GameFramework::PlayLevel level,
                                             const GameFramework::PlayLevelInstanceInfo&) override {
        GameFramework::PlayVisualChoices choices;
        auto r = level.AvailableVisuals(choices);
        if (!r)
            return r;
        const auto mesh = ParseId("71b70d5a-30b8-49dc-bb48-97cc3c310401"),
                   wall = ParseId("71b70d5a-30b8-49dc-bb48-97cc3c310103"),
                   roof = ParseId("71b70d5a-30b8-49dc-bb48-97cc3c310203"),
                   glass = ParseId("71b70d5a-30b8-49dc-bb48-97cc3c310303");
        if (!HasVisualId(choices.meshes.data(), choices.meshCount, mesh) ||
            !HasVisualId(choices.materials.data(), choices.materialCount, wall) ||
            !HasVisualId(choices.materials.data(), choices.materialCount, roof) ||
            !HasVisualId(choices.materials.data(), choices.materialCount, glass)) {
            return SceneFramework::DocumentError(
                "Sandbox MeshSectionsEntry missing HouseShell/material catalog entries");
        }
        return RecordDiagnostic("Sandbox.MeshSections",
                                "event=setup;mesh=HouseShell;usedSlots=3;unusedSlots=2", true);
    }
    Core::RuntimeResult OnFrame(float) override {
        auto world = GetWorld();
        if (!world.IsOpen())
            return Core::RuntimeResult::Success();
        GameFramework::PlayContentStatistics stats{};
        auto r = GetLevelManager().ContentStatistics(stats);
        if (!r)
            return r;
        if (!settled_) {
            if (++frames_ > 36000)
                return SceneFramework::DocumentError("Sandbox MeshSectionsEntry residency timeout",
                                                     Core::RuntimeResultCode::GameFailure);
            if (stats.pending || !stats.gpuAllocated || stats.meshes != 1 || stats.materials != 3 ||
                stats.textures != 3 || stats.claims != 1)
                return Core::RuntimeResult::Success();
            settled_ = true;
            char text[192]{};
            std::snprintf(
                text, sizeof(text),
                "event=settled;meshes=%u;materials=%u;textures=%u;claims=%u;unusedResidency=0;gpu=%llu",
                stats.meshes, stats.materials, stats.textures, stats.claims,
                (unsigned long long)stats.gpuAllocated);
            return RecordDiagnostic("Sandbox.MeshSections", text, true);
        }
        if (!stats.pending && (stats.meshes != 1 || stats.materials != 3 || stats.textures != 3))
            return SceneFramework::DocumentError(
                "Sandbox MeshSectionsEntry leaked unused slot residency");
        return Core::RuntimeResult::Success();
    }
    bool settled_ = false;
    unsigned frames_ = 0;
};
Core::Owned<GameFramework::PlayGame> CreateSandboxMeshSectionsGame() {
    return std::make_unique<SandboxMeshSectionsGame>();
}

class SandboxMeshModelGame final : public GameFramework::PlayGame {
    Core::RuntimeResult OnConfigure(GameFramework::PlayTypeRegistry& types) override {
        auto r = RegisterSandboxComponents(types);
        if (r)
            r = types.RegisterComponent<GameFramework::StaticMeshComponent>();
        return r ? types.RegisterComponent<GameFramework::CameraComponent>() : r;
    }
    Core::RuntimeResult OnLevelInstanceReady(GameFramework::PlayLevel level,
                                             const GameFramework::PlayLevelInstanceInfo&) override {
        level_ = level;
        const auto houseModel = ParseId("71b70d5a-30b8-49dc-bb48-97cc3c320101");
        auto r = level.FindPreparedModel(houseModel, houseRef_);
        if (!r)
            return r;
        GameFramework::PreparedModelInfo info{};
        r = level.GetPreparedModelInfo(houseRef_, info);
        if (!r)
            return r;
        if (info.nodeCount != 4)
            return SceneFramework::DocumentError("Sandbox House.jetmodel node count mismatch");
        return RecordDiagnostic("Sandbox.MeshModel", "event=ready;model=House;nodes=4", true);
    }
    Core::RuntimeResult OnFrame(float) override {
        auto world = GetWorld();
        if (!world.IsOpen() || spawned_)
            return Core::RuntimeResult::Success();
        spawned_ = true;
        GameFramework::PlayModelDesc desc{};
        desc.transform.translation = Math::Vec3(-5.0f, 0.0f, 4.0f);
        auto made = level_.CreateModel(houseRef_, desc);
        if (!made.result)
            return made.result;
        return RecordDiagnostic("Sandbox.MeshModel", "event=spawned;runtimeInstances=1", true);
    }
    GameFramework::PlayLevel level_{};
    GameFramework::PreparedModelRef houseRef_{};
    bool spawned_ = false;
};
Core::Owned<GameFramework::PlayGame> CreateSandboxMeshModelGame() {
    return std::make_unique<SandboxMeshModelGame>();
}

Core::RuntimeResult CreateAppWithGame(GameFramework::PlayGameFactory game,
                                      const EngineRuntime::SourceBootOptions& boot,
                                      Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    if (!boot.catalog)
        return SceneFramework::DocumentError("Sandbox immutable catalog missing",
                                             Core::RuntimeResultCode::InvalidArgument);
    SceneFramework::WorldTypeCodec codec{
        "sandbox.saved_mover", 1, &SavedMover::StaticClass(), DecodeMover, Dependencies,
        ConstructMover};
    auto component = ComponentCodec();
    return SceneFramework::CreateLevelStreamingApplication(game, {}, *boot.catalog, boot, &codec, 1,
                                                           &component, 1, out);
}
}
Core::RuntimeResult RegisterSandboxContentTypes(SceneFramework::WorldTypeRegistry& registry) {
    SceneFramework::WorldTypeCodec codec{
        "sandbox.saved_mover", 1, &SavedMover::StaticClass(), DecodeMover, Dependencies,
        ConstructMover};
    auto r = registry.RegisterSceneObject();
    if (r)
        r = registry.RegisterBuiltinComponents();
    if (r)
        r = registry.Register(codec);
    return r ? registry.RegisterComponent(ComponentCodec()) : r;
}
Core::RuntimeResult
CreateSandboxLevelStreamingApplication(const EngineRuntime::SourceBootOptions& boot,
                                       Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    if ((boot.resourceProbe ? 1 : 0) + (boot.componentProbe ? 1 : 0) +
            (boot.meshModelProbe ? 1 : 0) >
        1)
        return SceneFramework::DocumentError(
            "Resource, component, and mesh-model probes are mutually exclusive",
            Core::RuntimeResultCode::InvalidArgument);
    // Level-root boot never borrows an authored World identity.
    if (boot.rootKind == EngineRuntime::ContentRootKind::LevelDocument && boot.world.IsValid())
        return SceneFramework::DocumentError("Mixed Level/World boot identity",
                                             Core::RuntimeResultCode::InvalidArgument);
    auto selected = boot;
    if (boot.componentProbe) {
        if (boot.rootKind != EngineRuntime::ContentRootKind::LevelDocument)
            return SceneFramework::DocumentError("Component probe requires Level-root composition",
                                                 Core::RuntimeResultCode::InvalidArgument);
        (void)Asset::TryParseAssetId("52e884c6-8a87-4284-975e-d1cf8031f086", selected.level);
    } else if (boot.meshModelProbe) {
#if !(JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS)
        return SceneFramework::DocumentError(
            "Debug-only mesh-model probe is unavailable in Release",
            Core::RuntimeResultCode::Unsupported);
#else
        if (boot.rootKind != EngineRuntime::ContentRootKind::LevelDocument)
            return SceneFramework::DocumentError("MeshModel probe requires Level-root composition",
                                                 Core::RuntimeResultCode::InvalidArgument);
        (void)Asset::TryParseAssetId("71b70d5a-30b8-49dc-bb48-97cc3c320401", selected.level);
#endif
    }
    const auto meshSectionsId = ParseId("435840de-a068-4f83-b173-22f4af7622a7");
    const auto meshModelId = ParseId("71b70d5a-30b8-49dc-bb48-97cc3c320201");
    const auto modelsEntryId = ParseId("71b70d5a-30b8-49dc-bb48-97cc3c320401");
    const bool anyProbe = boot.componentProbe || boot.resourceProbe || boot.meshModelProbe;
    const bool meshSectionsMode = !anyProbe &&
                                  boot.rootKind == EngineRuntime::ContentRootKind::LevelDocument &&
                                  selected.level == meshSectionsId;
    const bool meshModelMode = !anyProbe &&
                               boot.rootKind == EngineRuntime::ContentRootKind::LevelDocument &&
                               (selected.level == meshModelId || selected.level == modelsEntryId);
    auto game = boot.meshModelProbe   ? CreateSandboxMeshModelProbeGame
                : boot.componentProbe ? CreateSandboxComponentProbeGame
                : boot.resourceProbe  ? CreateSandboxLevelStreamingProbeGame
                : meshModelMode       ? CreateSandboxMeshModelGame
                : meshSectionsMode    ? CreateSandboxMeshSectionsGame
                                      : CreateSandboxLevelStreamingGame;
    return CreateAppWithGame(game, selected, out);
}
Core::RuntimeResult
CreateSandboxModelPrototypeApplication(const EngineRuntime::SourceBootOptions& boot,
                                       Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    return CreateAppWithGame(CreateSandboxModelPrototypeGame, boot, out);
}
}
