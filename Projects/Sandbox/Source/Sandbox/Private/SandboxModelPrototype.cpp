#include "SandboxComponents.h"
#include "PlayGame.h"
#include "CameraComponent.h"
#include "StaticMeshComponent.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace JetEngine::Sandbox {
namespace {
using namespace GameFramework;

struct HouseNodeSpecs final {
    Asset::AssetId bodyMesh{}, roofMesh{};
    Asset::AssetId shellMat{}, roofMat{}, porchMat{}, altMat{};
};

class SandboxModelCamera final : public PlayObject {
    JET_OBJECT_BODY(SandboxModelCamera, PlayObject)
protected:
    Core::RuntimeResult OnCompose(ComponentBuilder& b) override {
        return b.AddRoot<CameraComponent>("camera").result;
    }
};
JET_OBJECT_IMPL(SandboxModelCamera, PlayObject)

class SandboxModelHouse final : public PlayObject {
    JET_OBJECT_BODY(SandboxModelHouse, PlayObject)
public:
    explicit SandboxModelHouse(const HouseNodeSpecs& specs = {}) : specs_(specs) {
    }

protected:
    Core::RuntimeResult OnCompose(ComponentBuilder& b) override {
        auto pivot = b.AddRoot<SceneComponent>("pivot");
        if (!pivot)
            return pivot.result;

        auto shell = b.AddChild<StaticMeshComponent>(
            pivot.component, "shell", Math::Transform::Identity(),
            StaticMeshSettings{{specs_.bodyMesh, specs_.shellMat}, true});
        if (!shell)
            return shell.result;

        Math::Transform roofLocal = Math::Transform::Identity();
        roofLocal.translation = Math::Vec3(0.f, 1.5f, 0.f);
        auto roof = b.AddChild<StaticMeshComponent>(
            pivot.component, "roof", roofLocal,
            StaticMeshSettings{{specs_.roofMesh, specs_.roofMat}, true});
        if (!roof)
            return roof.result;

        Math::Transform porchLocal = Math::Transform::Identity();
        porchLocal.translation = Math::Vec3(2.f, 0.f, 0.f);
        return b
            .AddToRoot<StaticMeshComponent>(
                "porch", porchLocal, StaticMeshSettings{{specs_.bodyMesh, specs_.porchMat}, true})
            .result;
    }

private:
    HouseNodeSpecs specs_;
};
JET_OBJECT_IMPL_NO_FACTORY(SandboxModelHouse, PlayObject)

class SandboxModelPrototypeGame final : public PlayGame {
protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto r = RegisterSandboxComponents(types);
        if (r)
            r = types.Register<SandboxModelCamera>();
        return r ? types.Register<SandboxModelHouse>() : r;
    }
    Core::RuntimeResult OnLevelInstanceSetup(PlayLevel level,
                                             const PlayLevelInstanceInfo& info) override {
        const bool isMain = info.mainLevelAsset.IsValid()
                                ? (info.levelAsset == info.mainLevelAsset)
                                : (std::strcmp(info.key.data(), "persistent") == 0);
        if (!isMain)
            return Core::RuntimeResult::Success();

        PlayVisualChoices choices{};
        auto r = level.AvailableVisuals(choices);
        if (!r)
            return r;
        if (choices.meshCount < 2 || choices.materialCount < 4) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Sandbox.ModelPrototype",
                                                "Need at least 2 legacy meshes and 4 materials.");
        }
        specs_ = {choices.meshes[0],    choices.meshes[1],    choices.materials[0],
                  choices.materials[1], choices.materials[2], choices.materials[3]};

        PlaySpawnDesc camSpawn{};
        camSpawn.transform.translation = Math::Vec3(0.f, 2.f, 8.f);
        auto camOwner = level.Create<SandboxModelCamera>(camSpawn);
        if (!camOwner)
            return camOwner.result;
        cameraOwner_ = camOwner.object;

        for (std::size_t i = 0; i < 3; ++i) {
            PlaySpawnDesc spawn{};
            spawn.visible = true;
            spawn.transform.translation = Math::Vec3(static_cast<float>(i) * 5.f, 0.f, 0.f);
            auto made = level.Create<SandboxModelHouse>(spawn, specs_);
            if (!made)
                return made.result;
            houses_[i] = made.object;
        }
        return RecordDiagnostic("Sandbox.ModelPrototype", "event=setup;instances=3;nodesPerModel=4",
                                true);
    }
    Core::RuntimeResult StepWaitReady(PlayWorld world) {
        if (!cameraSet_) {
            if (world.Inspect(cameraOwner_).state != PlayReferenceState::Ready)
                return Core::RuntimeResult::Success();
            if (auto sr = world.SetActiveCamera(cameraOwner_); !sr)
                return sr;
            cameraSet_ = true;
            return Core::RuntimeResult::Success();
        }
        for (std::size_t i = 0; i < 3; ++i) {
            if (world.Inspect(houses_[i]).state != PlayReferenceState::Ready)
                return Core::RuntimeResult::Success();
            bool ready = true;
            auto r = world.With<SandboxModelHouse>(houses_[i], [&](SandboxModelHouse& owner) {
                for (const char* key : {"shell", "roof", "porch"}) {
                    auto pr = owner.WithComponent<StaticMeshComponent>(
                        key, [&](StaticMeshComponent& c) {
                            PlayVisualStatus vs{};
                            if (auto gr = c.GetVisualStatus(vs); !gr)
                                return gr;
                            if (vs.state == PlayVisualState::Failed) {
                                return Core::RuntimeResult::Failure(
                                    Core::RuntimeResultCode::DataInvalid, "Sandbox.ModelPrototype",
                                    "House part visual failed");
                            }
                            if (vs.state != PlayVisualState::Ready)
                                ready = false;
                            return Core::RuntimeResult::Success();
                        });
                    if (!pr)
                        return pr;
                }
                return Core::RuntimeResult::Success();
            });
            if (!r)
                return r;
            if (!ready)
                return Core::RuntimeResult::Success();
        }
        step_ = 1;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult StepApplyOverride(PlayWorld world) {
        if (world.Inspect(houses_[1]).state != PlayReferenceState::Ready)
            return Core::RuntimeResult::Success();
        auto r = world.With<SandboxModelHouse>(houses_[1], [&](SandboxModelHouse& owner) {
            auto mr = owner.WithComponent<StaticMeshComponent>(
                "porch", [&](StaticMeshComponent& c) { return c.SetMaterial(specs_.altMat); });
            if (!mr)
                return mr;
            return owner.WithComponent<StaticMeshComponent>("roof", [&](StaticMeshComponent& c) {
                Math::Transform t = Math::Transform::Identity();
                t.translation = Math::Vec3(0.f, 2.25f, 0.f);
                auto tr = c.SetLocalTransform(t);
                return tr ? c.SetVisible(false) : tr;
            });
        });
        if (!r)
            return r;
        step_ = 2;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult StepVerifyOverrides(PlayWorld world) {
        bool h1Ready = false;
        auto r1 = world.With<SandboxModelHouse>(houses_[1], [&](SandboxModelHouse& owner) {
            return owner.WithComponent<StaticMeshComponent>("porch", [&](StaticMeshComponent& c) {
                PlayVisualStatus vs{};
                if (auto gr = c.GetVisualStatus(vs); !gr)
                    return gr;
                if (vs.state == PlayVisualState::Failed)
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                        "Sandbox.ModelPrototype",
                                                        "Overridden porch failed");
                h1Ready = vs.state == PlayVisualState::Ready;
                PlayVisual v{};
                if (auto vr = c.GetVisual(v); !vr)
                    return vr;
                if (v.material != specs_.altMat)
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                        "Sandbox.ModelPrototype",
                                                        "Override material mismatch");
                return Core::RuntimeResult::Success();
            });
        });
        if (!r1)
            return r1;
        if (!h1Ready)
            return Core::RuntimeResult::Success();

        for (std::size_t i : {std::size_t(0), std::size_t(2)}) {
            auto r = world.With<SandboxModelHouse>(houses_[i], [&](SandboxModelHouse& owner) {
                auto rp = owner.WithComponent<StaticMeshComponent>(
                    "porch", [&](StaticMeshComponent& c) {
                        PlayVisual v{};
                        if (auto gr = c.GetVisual(v); !gr)
                            return gr;
                        if (v.material != specs_.porchMat || v.mesh != specs_.bodyMesh) {
                            return Core::RuntimeResult::Failure(
                                Core::RuntimeResultCode::DataInvalid, "Sandbox.ModelPrototype",
                                "Sibling material leaked");
                        }
                        return Core::RuntimeResult::Success();
                    });
                if (!rp)
                    return rp;
                return owner.WithComponent<StaticMeshComponent>(
                    "roof", [&](StaticMeshComponent& c) {
                        Math::Transform lt{};
                        if (auto gr = c.GetLocalTransform(lt); !gr)
                            return gr;
                        if (float(lt.translation[1]) != 1.5f) {
                            return Core::RuntimeResult::Failure(
                                Core::RuntimeResultCode::DataInvalid, "Sandbox.ModelPrototype",
                                "Sibling transform leaked");
                        }
                        return Core::RuntimeResult::Success();
                    });
            });
            if (!r)
                return r;
        }
        PlayContentStatistics stats{};
        auto sr = Levels().ContentStatistics(stats);
        if (!sr)
            return sr;
        if (stats.meshes < 2 || stats.materials < 4) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Sandbox.ModelPrototype",
                                                "Expected >=2 meshes and >=4 materials");
        }
        char buf[160]{};
        std::snprintf(buf, sizeof(buf),
                      "event=verified;meshes=%u;materials=%u;tuples=%u;components=%u",
                      stats.meshes, stats.materials, stats.tuples, stats.components);
        auto dr = RecordDiagnostic("Sandbox.ModelPrototype", buf, true);
        if (!dr)
            return dr;
        if (auto rem = world.RequestDestroy(houses_[2]); !rem)
            return rem.result;
        step_ = 3;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult StepVerifyCleanup(PlayWorld world) {
        if (world.Inspect(houses_[2]).state != PlayReferenceState::Expired)
            return Core::RuntimeResult::Success();
        if (world.Inspect(houses_[0]).state != PlayReferenceState::Ready ||
            world.Inspect(houses_[1]).state != PlayReferenceState::Ready) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                "Sandbox.ModelPrototype",
                                                "Sibling died on destroy");
        }
        PlayContentStatistics stats{};
        if (auto sr = Levels().ContentStatistics(stats); !sr)
            return sr;
        char buf[160]{};
        std::snprintf(buf, sizeof(buf),
                      "event=done;meshes=%u;materials=%u;components=%u;native=%llu", stats.meshes,
                      stats.materials, stats.components, (unsigned long long)stats.nativeRequested);
        step_ = 4;
        return RecordDiagnostic("Sandbox.ModelPrototype", buf, true);
    }
    Core::RuntimeResult OnFrame(float) override {
        auto world = GetWorld();
        if (!world.IsOpen())
            return Core::RuntimeResult::Success();
        if (step_ == 0)
            return StepWaitReady(world);
        if (step_ == 1)
            return StepApplyOverride(world);
        if (step_ == 2)
            return StepVerifyOverrides(world);
        if (step_ == 3)
            return StepVerifyCleanup(world);
        return Core::RuntimeResult::Success();
    }

private:
    HouseNodeSpecs specs_{};
    PlayObjectRef cameraOwner_{};
    std::array<PlayObjectRef, 3> houses_{};
    unsigned step_ = 0;
    bool cameraSet_ = false;
};
} // namespace

Core::Owned<GameFramework::PlayGame> CreateSandboxModelPrototypeGame() {
    return std::make_unique<SandboxModelPrototypeGame>();
}
} // namespace JetEngine::Sandbox
