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
        ComponentSpawnDesc d{};
        d.key = "camera";
        d.scene = ScenePlacementDesc{};
        return b.AddComponent<CameraComponent>(d).result;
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
        ComponentSpawnDesc pivotDesc{};
        pivotDesc.key = "pivot";
        pivotDesc.scene = ScenePlacementDesc{};
        auto pivot = b.AddComponent<SceneComponent>(pivotDesc);
        if (!pivot)
            return pivot.result;

        ComponentSpawnDesc shellDesc{};
        shellDesc.key = "shell";
        shellDesc.scene = ScenePlacementDesc{pivot.component, Math::Transform::Identity()};
        auto shell = b.AddComponent<StaticMeshComponent>(
            shellDesc, StaticMeshSettings{{specs_.bodyMesh, specs_.shellMat}, true});
        if (!shell)
            return shell.result;

        ComponentSpawnDesc roofDesc{};
        roofDesc.key = "roof";
        ScenePlacementDesc roofPlace{pivot.component, Math::Transform::Identity()};
        roofPlace.local.translation = Math::Vec3(0.f, 1.5f, 0.f);
        roofDesc.scene = roofPlace;
        auto roof = b.AddComponent<StaticMeshComponent>(
            roofDesc, StaticMeshSettings{{specs_.roofMesh, specs_.roofMat}, true});
        if (!roof)
            return roof.result;

        ComponentSpawnDesc porchDesc{};
        porchDesc.key = "porch";
        ScenePlacementDesc porchPlace{b.Root(), Math::Transform::Identity()};
        porchPlace.local.translation = Math::Vec3(2.f, 0.f, 0.f);
        porchDesc.scene = porchPlace;
        return b
            .AddComponent<StaticMeshComponent>(
                porchDesc, StaticMeshSettings{{specs_.bodyMesh, specs_.porchMat}, true})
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
        if (r)
            r = types.Register<SandboxModelHouse>();
        if (r)
            r = types.RegisterComponent<StaticMeshComponent>();
        return r ? types.RegisterComponent<CameraComponent>() : r;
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
    Core::RuntimeResult OnFrame(float) override {
        auto world = GetWorld();
        if (!world.IsOpen())
            return Core::RuntimeResult::Success();
        if (step_ == 0) {
            auto cam = world.Find<SandboxModelCamera>(cameraOwner_);
            if (!cam || !cam.borrow)
                return Core::RuntimeResult::Success();
            if (!cameraSet_) {
                PlayComponentRef camComp{};
                auto cr = cam.borrow.Use([&](SandboxModelCamera& owner) {
                    auto found = owner.FindComponentByKey<CameraComponent>("camera");
                    if (!found)
                        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                                            "Sandbox.ModelPrototype",
                                                            "Missing camera");
                    camComp = found.component;
                    return Core::RuntimeResult::Success();
                });
                if (!cr)
                    return cr;
                if (auto sr = world.SetCamera(camComp); !sr)
                    return sr;
                cameraSet_ = true;
                return Core::RuntimeResult::Success();
            }
            for (std::size_t i = 0; i < 3; ++i) {
                auto h = world.Find<SandboxModelHouse>(houses_[i]);
                if (!h || !h.borrow)
                    return Core::RuntimeResult::Success();
                bool ready = true;
                auto r = h.borrow.Use([&](SandboxModelHouse& owner) {
                    for (const char* key : {"shell", "roof", "porch"}) {
                        auto part = owner.FindComponentByKey<StaticMeshComponent>(key);
                        if (!part || !part.borrow)
                            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                                                "Sandbox.ModelPrototype",
                                                                "Missing part");
                        auto pr = part.borrow.Use([&](StaticMeshComponent& c) {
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
        if (step_ == 1) {
            auto h1 = world.Find<SandboxModelHouse>(houses_[1]);
            if (!h1 || !h1.borrow)
                return Core::RuntimeResult::Success();
            auto r = h1.borrow.Use([&](SandboxModelHouse& owner) {
                auto porch = owner.FindComponentByKey<StaticMeshComponent>("porch");
                if (!porch || !porch.borrow) {
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                                        "Sandbox.ModelPrototype", "Missing porch");
                }
                if (auto mr = porch.borrow.Use(
                        [&](StaticMeshComponent& c) { return c.SetMaterial(specs_.altMat); });
                    !mr)
                    return mr;
                auto roof = owner.FindComponentByKey<StaticMeshComponent>("roof");
                if (!roof || !roof.borrow)
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                                        "Sandbox.ModelPrototype", "Missing roof");
                return roof.borrow.Use([&](StaticMeshComponent& c) {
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
        if (step_ == 2) {
            bool h1Ready = false;
            auto h1 = world.Find<SandboxModelHouse>(houses_[1]);
            if (!h1 || !h1.borrow)
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                                    "Sandbox.ModelPrototype", "Missing house 1");
            if (auto r1 = h1.borrow.Use([&](SandboxModelHouse& owner) {
                    auto porch = owner.FindComponentByKey<StaticMeshComponent>("porch");
                    if (!porch || !porch.borrow)
                        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                                            "Sandbox.ModelPrototype",
                                                            "Missing h1 porch");
                    return porch.borrow.Use([&](StaticMeshComponent& c) {
                        PlayVisualStatus vs{};
                        if (auto gr = c.GetVisualStatus(vs); !gr)
                            return gr;
                        if (vs.state == PlayVisualState::Failed)
                            return Core::RuntimeResult::Failure(
                                Core::RuntimeResultCode::DataInvalid, "Sandbox.ModelPrototype",
                                "Overridden porch failed");
                        h1Ready = vs.state == PlayVisualState::Ready;
                        PlayVisual v{};
                        if (auto vr = c.GetVisual(v); !vr)
                            return vr;
                        if (v.material != specs_.altMat)
                            return Core::RuntimeResult::Failure(
                                Core::RuntimeResultCode::DataInvalid, "Sandbox.ModelPrototype",
                                "Override material mismatch");
                        return Core::RuntimeResult::Success();
                    });
                });
                !r1)
                return r1;
            if (!h1Ready)
                return Core::RuntimeResult::Success();

            for (std::size_t i : {std::size_t(0), std::size_t(2)}) {
                auto h = world.Find<SandboxModelHouse>(houses_[i]);
                if (!h || !h.borrow)
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound,
                                                        "Sandbox.ModelPrototype",
                                                        "Missing sibling");
                auto r = h.borrow.Use([&](SandboxModelHouse& owner) {
                    auto porch = owner.FindComponentByKey<StaticMeshComponent>("porch");
                    auto rp = porch.borrow.Use([&](StaticMeshComponent& c) {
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
                    auto roof = owner.FindComponentByKey<StaticMeshComponent>("roof");
                    return roof.borrow.Use([&](StaticMeshComponent& c) {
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
            auto sr = GetLevelManager().ContentStatistics(stats);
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
        if (step_ == 3) {
            if (world.Inspect(houses_[2]).state == PlayReferenceState::Expired) {
                if (world.Inspect(houses_[0]).state != PlayReferenceState::Ready ||
                    world.Inspect(houses_[1]).state != PlayReferenceState::Ready) {
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                                        "Sandbox.ModelPrototype",
                                                        "Sibling died on destroy");
                }
                PlayContentStatistics stats{};
                if (auto sr = GetLevelManager().ContentStatistics(stats); !sr)
                    return sr;
                char buf[160]{};
                std::snprintf(buf, sizeof(buf),
                              "event=done;meshes=%u;materials=%u;components=%u;native=%llu",
                              stats.meshes, stats.materials, stats.components,
                              (unsigned long long)stats.nativeRequested);
                step_ = 4;
                return RecordDiagnostic("Sandbox.ModelPrototype", buf, true);
            }
        }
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
