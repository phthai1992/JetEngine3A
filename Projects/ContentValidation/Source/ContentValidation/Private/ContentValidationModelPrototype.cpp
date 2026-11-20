#include "ContentValidationComponents.h"
#include "PlayGame.h"
#include "CameraComponent.h"
#include "StaticMeshComponent.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace JetEngine::ContentValidation {
namespace {
using namespace GameFramework;

struct AssemblyNodeSpecs final {
    Asset::AssetId mastMesh{}, beaconMesh{};
    Asset::AssetId mastMat{}, beaconMat{}, panelMat{}, overrideMat{};
};

class ValidationModelCamera final : public PlayObject {
    JET_OBJECT_BODY(ValidationModelCamera, PlayObject)
protected:
    Core::RuntimeResult OnCompose(ComponentBuilder& b) override {
        ComponentSpawnDesc d{};
        d.key = "camera";
        d.scene = ScenePlacementDesc{};
        return b.AddComponent<CameraComponent>(d).result;
    }
};
JET_OBJECT_IMPL(ValidationModelCamera, PlayObject)

class ValidationAssemblyBeacon final : public PlayObject {
    JET_OBJECT_BODY(ValidationAssemblyBeacon, PlayObject)
public:
    explicit ValidationAssemblyBeacon(const AssemblyNodeSpecs& specs = {}, bool withTimer = false)
        : specs_(specs), withTimer_(withTimer) {}
protected:
    Core::RuntimeResult OnCompose(ComponentBuilder& b) override {
        ComponentSpawnDesc pivotDesc{};
        pivotDesc.key = "pivot";
        pivotDesc.scene = ScenePlacementDesc{};
        auto pivot = b.AddComponent<SceneComponent>(pivotDesc);
        if (!pivot) return pivot.result;

        ComponentSpawnDesc mastDesc{};
        mastDesc.key = "mast";
        mastDesc.scene = ScenePlacementDesc{pivot.component, Math::Transform::identity()};
        auto mast = b.AddComponent<StaticMeshComponent>(mastDesc, StaticMeshSettings{{specs_.mastMesh, specs_.mastMat}, true});
        if (!mast) return mast.result;

        ComponentSpawnDesc beaconDesc{};
        beaconDesc.key = "beacon";
        ScenePlacementDesc beaconPlace{mast.component, Math::Transform::identity()};
        beaconPlace.local.translation = Math::Vec3(0.f, 2.f, 0.f);
        beaconDesc.scene = beaconPlace;
        auto beacon = b.AddComponent<StaticMeshComponent>(beaconDesc, StaticMeshSettings{{specs_.beaconMesh, specs_.beaconMat}, false});
        if (!beacon) return beacon.result;

        ComponentSpawnDesc panelDesc{};
        panelDesc.key = "panel";
        ScenePlacementDesc panelPlace{mast.component, Math::Transform::identity()};
        panelPlace.local.translation = Math::Vec3(0.f, 0.5f, 0.5f);
        panelDesc.scene = panelPlace;
        if (auto pr = b.AddComponent<StaticMeshComponent>(panelDesc, StaticMeshSettings{{specs_.mastMesh, specs_.panelMat}, true}); !pr) {
            return pr.result;
        }

        if (withTimer_) {
            ComponentSpawnDesc timerDesc{};
            timerDesc.key = "timer";
            timerDesc.updateEnabled = true;
            if (auto tr = b.AddComponent<ValidationLifetimeComponent>(timerDesc, 10.f); !tr) return tr.result;
        }
        return Core::RuntimeResult::Success();
    }
private:
    AssemblyNodeSpecs specs_;
    bool withTimer_;
};
JET_OBJECT_IMPL_NO_FACTORY(ValidationAssemblyBeacon, PlayObject)

class ValidationModelPrototypeGame final : public PlayGame {
protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto r = RegisterValidationComponents(types);
        if (r) r = types.Register<ValidationModelCamera>();
        if (r) r = types.Register<ValidationAssemblyBeacon>();
        if (r) r = types.RegisterComponent<StaticMeshComponent>();
        return r ? types.RegisterComponent<CameraComponent>() : r;
    }
    Core::RuntimeResult OnLevelInstanceSetup(PlayLevel level, const PlayLevelInstanceInfo& info) override {
        const bool isMain = info.mainLevelAsset.IsValid()
            ? (info.levelAsset == info.mainLevelAsset)
            : (std::strcmp(info.key.data(), "persistent") == 0);
        if (!isMain) return Core::RuntimeResult::Success();

        PlayVisualChoices choices{};
        auto r = level.AvailableVisuals(choices);
        if (!r) return r;
        if (choices.meshCount < 4 || choices.materialCount < 6) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                "ContentValidation.ModelPrototype", "Need at least 4 legacy meshes and 6 materials.");
        }
        specs_ = {choices.meshes[2], choices.meshes[3], choices.materials[3],
                  choices.materials[4], choices.materials[5], choices.materials[1]};

        PlaySpawnDesc camSpawn{};
        camSpawn.transform.translation = Math::Vec3(0.f, 3.f, -10.f);
        auto camOwner = level.Create<ValidationModelCamera>(camSpawn);
        if (!camOwner) return camOwner.result;
        cameraOwner_ = camOwner.object;

        for (std::size_t i = 0; i < 3; ++i) {
            PlaySpawnDesc spawn{};
            spawn.visible = true;
            spawn.transform.translation = Math::Vec3(static_cast<float>(i) * 4.f, 0.f, 2.f);
            auto made = level.Create<ValidationAssemblyBeacon>(spawn, specs_, i == 0);
            if (!made) return made.result;
            assemblies_[i] = made.object;
        }
        return RecordDiagnostic("ContentValidation.ModelPrototype", "event=setup;instances=3;nodesPerModel=4;chainedParent=mast", true);
    }
    Core::RuntimeResult OnFrame(float) override {
        auto world = GetWorld();
        if (!world.IsOpen()) return Core::RuntimeResult::Success();
        if (step_ == 0) {
            auto cam = world.Find<ValidationModelCamera>(cameraOwner_);
            if (!cam || !cam.borrow) return Core::RuntimeResult::Success();
            if (!cameraSet_) {
                PlayComponentRef camComp{};
                auto cr = cam.borrow.Use([&](ValidationModelCamera& owner) {
                    auto found = owner.FindComponentByKey<CameraComponent>("camera");
                    if (!found) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "ContentValidation.ModelPrototype", "Missing camera");
                    camComp = found.component;
                    return Core::RuntimeResult::Success();
                });
                if (!cr) return cr;
                if (auto sr = world.SetCamera(camComp); !sr) return sr;
                cameraSet_ = true;
                return Core::RuntimeResult::Success();
            }
            for (std::size_t i = 0; i < 3; ++i) {
                auto a = world.Find<ValidationAssemblyBeacon>(assemblies_[i]);
                if (!a || !a.borrow) return Core::RuntimeResult::Success();
                bool ready = true;
                auto r = a.borrow.Use([&](ValidationAssemblyBeacon& owner) {
                    auto pivot = owner.FindComponentByKey<SceneComponent>("pivot");
                    auto mast = owner.FindComponentByKey<StaticMeshComponent>("mast");
                    auto beacon = owner.FindComponentByKey<StaticMeshComponent>("beacon");
                    auto panel = owner.FindComponentByKey<StaticMeshComponent>("panel");
                    if (!pivot || !mast || !beacon || !panel) {
                        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "ContentValidation.ModelPrototype", "Missing assembly node");
                    }
                    PlayComponentRef mastParent{}, beaconParent{};
                    if (auto pr = mast.borrow.Use([&](StaticMeshComponent& c) { return c.GetParent(mastParent); }); !pr) return pr;
                    if (auto pr = beacon.borrow.Use([&](StaticMeshComponent& c) { return c.GetParent(beaconParent); }); !pr) return pr;
                    if (mastParent != pivot.component || beaconParent != mast.component) {
                        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "ContentValidation.ModelPrototype", "Chained parent mismatch");
                    }
                    for (auto* ref : {&mast, &panel}) {
                        auto vr = ref->borrow.Use([&](StaticMeshComponent& c) {
                            PlayVisualStatus vs{};
                            if (auto gr = c.GetVisualStatus(vs); !gr) return gr;
                            if (vs.state == PlayVisualState::Failed) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "ContentValidation.ModelPrototype", "Initial assembly visual failed");
                            if (vs.state != PlayVisualState::Ready) ready = false;
                            return Core::RuntimeResult::Success();
                        });
                        if (!vr) return vr;
                    }
                    return Core::RuntimeResult::Success();
                });
                if (!r) return r;
                if (!ready) return Core::RuntimeResult::Success();
            }
            step_ = 1;
            return Core::RuntimeResult::Success();
        }
        if (step_ == 1) {
            auto a1 = world.Find<ValidationAssemblyBeacon>(assemblies_[1]);
            if (!a1 || !a1.borrow) return Core::RuntimeResult::Success();
            auto r = a1.borrow.Use([&](ValidationAssemblyBeacon& owner) {
                auto pivot = owner.FindComponentByKey<SceneComponent>("pivot");
                if (!pivot || !pivot.borrow) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "ContentValidation.ModelPrototype", "Missing pivot");
                auto pr = pivot.borrow.Use([&](SceneComponent& c) {
                    Math::Transform t = Math::Transform::identity();
                    t.translation = Math::Vec3(0.f, 0.75f, 0.f);
                    return c.SetLocalTransform(t);
                });
                if (!pr) return pr;
                auto beacon = owner.FindComponentByKey<StaticMeshComponent>("beacon");
                if (!beacon || !beacon.borrow) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "ContentValidation.ModelPrototype", "Missing beacon");
                if (auto br = beacon.borrow.Use([&](StaticMeshComponent& c) { return c.SetVisible(true); }); !br) return br;
                auto panel = owner.FindComponentByKey<StaticMeshComponent>("panel");
                return panel.borrow.Use([&](StaticMeshComponent& c) { return c.SetMaterial(specs_.overrideMat); });
            });
            if (!r) return r;
            step_ = 2;
            return Core::RuntimeResult::Success();
        }
        if (step_ == 2) {
            bool a1Ready = true;
            auto a1 = world.Find<ValidationAssemblyBeacon>(assemblies_[1]);
            if (!a1 || !a1.borrow) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "ContentValidation.ModelPrototype", "Missing assembly 1");
            if (auto r1 = a1.borrow.Use([&](ValidationAssemblyBeacon& owner) {
                auto beacon = owner.FindComponentByKey<StaticMeshComponent>("beacon");
                auto br = beacon.borrow.Use([&](StaticMeshComponent& c) {
                    PlayVisualStatus vs{};
                    if (auto gr = c.GetVisualStatus(vs); !gr) return gr;
                    if (vs.state == PlayVisualState::Failed) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "ContentValidation.ModelPrototype", "Beacon upload failed");
                    if (vs.state != PlayVisualState::Ready) a1Ready = false;
                    Math::Mat4 wm{};
                    if (auto wr = c.GetWorldMatrix(wm); !wr) return wr;
                    if (float(wm[3][1]) < 2.74f || float(wm[3][1]) > 2.76f) {
                        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "ContentValidation.ModelPrototype", "Chained pivot world transform mismatch");
                    }
                    return Core::RuntimeResult::Success();
                });
                if (!br) return br;
                auto panel = owner.FindComponentByKey<StaticMeshComponent>("panel");
                return panel.borrow.Use([&](StaticMeshComponent& c) {
                    PlayVisualStatus vs{};
                    if (auto gr = c.GetVisualStatus(vs); !gr) return gr;
                    if (vs.state == PlayVisualState::Failed) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "ContentValidation.ModelPrototype", "Panel override upload failed");
                    if (vs.state != PlayVisualState::Ready) a1Ready = false;
                    PlayVisual v{};
                    if (auto vr = c.GetVisual(v); !vr) return vr;
                    if (v.material != specs_.overrideMat) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "ContentValidation.ModelPrototype", "Panel override missing");
                    return Core::RuntimeResult::Success();
                });
            }); !r1) return r1;
            if (!a1Ready) return Core::RuntimeResult::Success();

            for (std::size_t i : {std::size_t(0), std::size_t(2)}) {
                auto a = world.Find<ValidationAssemblyBeacon>(assemblies_[i]);
                if (!a || !a.borrow) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "ContentValidation.ModelPrototype", "Missing sibling");
                if (auto r = a.borrow.Use([&](ValidationAssemblyBeacon& owner) {
                    if (i == 0) {
                        auto timer = owner.FindComponentByKey<ValidationLifetimeComponent>("timer");
                        if (!timer || !timer.borrow) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "ContentValidation.ModelPrototype", "Missing behavior timer");
                    }
                    auto panel = owner.FindComponentByKey<StaticMeshComponent>("panel");
                    return panel.borrow.Use([&](StaticMeshComponent& c) {
                        PlayVisual v{};
                        if (auto gr = c.GetVisual(v); !gr) return gr;
                        if (v.material != specs_.panelMat) return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "ContentValidation.ModelPrototype", "Panel baseline leaked");
                        return Core::RuntimeResult::Success();
                    });
                }); !r) return r;
            }

            PlayContentStatistics stats{};
            if (auto sr = GetLevelManager().ContentStatistics(stats); !sr) return sr;
            if (stats.meshes < 2 || stats.materials < 4) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "ContentValidation.ModelPrototype", "Unexpected assembly stats");
            }
            char buf[160]{};
            std::snprintf(buf, sizeof(buf), "event=verified;meshes=%u;materials=%u;tuples=%u;components=%u",
                stats.meshes, stats.materials, stats.tuples, stats.components);
            if (auto dr = RecordDiagnostic("ContentValidation.ModelPrototype", buf, true); !dr) return dr;
            if (auto rem = world.RequestDestroy(assemblies_[2]); !rem) return rem.result;
            step_ = 3;
            return Core::RuntimeResult::Success();
        }
        if (step_ == 3) {
            if (world.Inspect(assemblies_[2]).state == PlayReferenceState::Expired) {
                if (world.Inspect(assemblies_[0]).state != PlayReferenceState::Ready ||
                    world.Inspect(assemblies_[1]).state != PlayReferenceState::Ready) {
                    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "ContentValidation.ModelPrototype", "Survivor died on destroy");
                }
                PlayContentStatistics stats{};
                if (auto sr = GetLevelManager().ContentStatistics(stats); !sr) return sr;
                char buf[160]{};
                std::snprintf(buf, sizeof(buf), "event=done;meshes=%u;materials=%u;components=%u;native=%llu",
                    stats.meshes, stats.materials, stats.components, (unsigned long long)stats.nativeRequested);
                step_ = 4;
                return RecordDiagnostic("ContentValidation.ModelPrototype", buf, true);
            }
        }
        return Core::RuntimeResult::Success();
    }
private:
    AssemblyNodeSpecs specs_{};
    PlayObjectRef cameraOwner_{};
    std::array<PlayObjectRef, 3> assemblies_{};
    unsigned step_ = 0;
    bool cameraSet_ = false;
};
} // namespace

Core::Owned<GameFramework::PlayGame> CreateContentValidationModelPrototypeGame() {
    return std::make_unique<ValidationModelPrototypeGame>();
}
} // namespace JetEngine::ContentValidation
