#include "ContentValidationComponents.h"
#include "PlayLevelManager.h"
#include "PlayGame.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(__ANDROID__)
#include <sys/system_properties.h>
#endif

namespace JetEngine::ContentValidation {
namespace {
using namespace GameFramework;

#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS

Core::RuntimeResult RequireValidationProbe(bool ok, const char* message) {
    return ok ? Core::RuntimeResult::Success()
              : Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Validation.MeshModelProbe", message);
}

Asset::AssetId ParseValidationId(const char* text) {
    Asset::AssetId id{};
    (void)Asset::TryParseAssetId(text, id);
    return id;
}

bool HoldValidationCaptureRequested() noexcept {
#if JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
    char val[PROP_VALUE_MAX]{};
    return __system_property_get("debug.jetengine.mesh_model_hold", val) > 0 && std::strcmp(val, "1") == 0;
#else
    const char* v = std::getenv("JETENGINE_MESH_MODEL_HOLD_FOR_CAPTURE");
    return v && std::strcmp(v, "1") == 0;
#endif
}

struct ValidationCohortHooks final {
    unsigned prepare = 0, start = 0, stop = 0, release = 0;
};

class ValidationHookWitness final : public PlayComponent {
    JET_OBJECT_BODY(ValidationHookWitness, PlayComponent)
public:
    explicit ValidationHookWitness(ValidationCohortHooks& counts) : counts_(counts) {}
private:
    Core::RuntimeResult OnPrepare() override { ++counts_.prepare; return Core::RuntimeResult::Success(); }
    Core::RuntimeResult OnStart() override { ++counts_.start; return Core::RuntimeResult::Success(); }
    Core::RuntimeResult OnStop(PlayEndReason) override { ++counts_.stop; return Core::RuntimeResult::Success(); }
    Core::RuntimeResult OnRelease() override { ++counts_.release; return Core::RuntimeResult::Success(); }
    ValidationCohortHooks& counts_;
};
JET_OBJECT_IMPL_NO_FACTORY(ValidationHookWitness, PlayComponent)

class ValidationLaterWitness final : public PlayComponent {
    JET_OBJECT_BODY(ValidationLaterWitness, PlayComponent)
public:
    explicit ValidationLaterWitness(unsigned& starts) : starts_(starts) {}
private:
    Core::RuntimeResult OnStart() override { ++starts_; return Core::RuntimeResult::Success(); }
    unsigned& starts_;
};
JET_OBJECT_IMPL_NO_FACTORY(ValidationLaterWitness, PlayComponent)

class ValidationCohortHost final : public PlayObject {
    JET_OBJECT_BODY(ValidationCohortHost, PlayObject)
public:
    ValidationCohortHost(ValidationCohortHooks& ownerHooks, ValidationCohortHooks& siblingHooks)
        : ownerHooks_(ownerHooks), siblingHooks_(siblingHooks) {}
protected:
    Core::RuntimeResult OnCompose(ComponentBuilder& b) override {
        ComponentSpawnDesc d{};
        d.key = "sibling_hook";
        return b.AddComponent<ValidationHookWitness>(d, siblingHooks_).result;
    }
    Core::RuntimeResult OnPrepare() override { ++ownerHooks_.prepare; return Core::RuntimeResult::Success(); }
    Core::RuntimeResult OnStart() override { ++ownerHooks_.start; return Core::RuntimeResult::Success(); }
    Core::RuntimeResult OnStop(PlayEndReason) override { ++ownerHooks_.stop; return Core::RuntimeResult::Success(); }
    Core::RuntimeResult OnRelease() override { ++ownerHooks_.release; return Core::RuntimeResult::Success(); }
private:
    ValidationCohortHooks& ownerHooks_;
    ValidationCohortHooks& siblingHooks_;
};
JET_OBJECT_IMPL_NO_FACTORY(ValidationCohortHost, PlayObject)

class ContentValidationMeshModelProbeGame final : public PlayGame {
    enum class Step {
        WaitMainReady,
        FreezeBaseline,
        LoadStream,
        WaitStreamReady,
        VerifyAndMutate,
        WaitCohortReady,
        HoldVisualCapture,
        CleanupCohort,
        NeedSurface,
        WaitSurface,
        UnloadStream,
        WaitStreamUnloaded,
        CloseRuntime,
        Drain,
        Done
    };

    const Asset::AssetId entryId_ = ParseValidationId("4f649258-f969-451e-96b9-e7b7f3120401");
    const Asset::AssetId streamId_ = ParseValidationId("4f649258-f969-451e-96b9-e7b7f3120402");
    const Asset::AssetId assemblyModelId_ = ParseValidationId("4f649258-f969-451e-96b9-e7b7f3120101");
    const Asset::AssetId beaconDefaultId_ = ParseValidationId("4f649258-f969-451e-96b9-e7b7f3110303");
    const Asset::AssetId matRuntimeA_ = ParseValidationId("4f649258-f969-451e-96b9-e7b7f3100303");
    const Asset::AssetId matRuntimeB_ = ParseValidationId("4f649258-f969-451e-96b9-e7b7f3100503");
    const Asset::AssetId unusedNonZeroId_ = ParseValidationId("4f649258-f969-451e-96b9-e7b7f3100203");

    Step step_ = Step::WaitMainReady;
    PlayLevel mainLevel_{}, streamLevel_{};
    PreparedModelRef mainModelRef_{}, streamModelRef_{};
    std::array<PlayObjectRef, 2> mainRt_{};
    std::array<PlayObjectRef, 2> streamRt_{};
    PlayObjectRef cohortHost_{};
    PlayComponentRef mainLife_{}, mainLater_{}, hostLife_{}, hostLater_{};
    std::array<PlayComponentRef, 8> mainSurvivors_{};
    PlayContentRequestId op_{};
    ValidationCohortHooks ownerHooks_{}, siblingHooks_{};
    unsigned laterStarts_ = 0, expectedLaterStarts_ = 0;

    unsigned cycle_ = 0, frames_ = 0, holdFrames_ = 0;
    bool mainBound_ = false, surfaceReloaded_ = false;
    std::uint32_t baseComponents_ = 0, baseMeshes_ = 0, baseMaterials_ = 0, baseTextures_ = 0, baseTuples_ = 0, baseClaims_ = 0;
    std::uint64_t basePlan_ = 0, initialSurface_ = 0, currentSurface_ = 0, currentDevice_ = 0;
    std::uint64_t finalDrainTarget_ = 0;

    Core::RuntimeResult Event(const char* text) { return RecordDiagnostic("Validation.MeshModelProbe", text, true); }
    Core::RuntimeResult Emit(const char* text) {
        return (text && std::strlen(text) < 96u)
            ? Event(text)
            : RequireValidationProbe(false, "Probe witness exceeds 95-byte diagnostic cap");
    }
    template <class First, class... Rest> Core::RuntimeResult Emit(const char* fmt, First first, Rest... rest) {
        char buf[96]{};
        const int n = std::snprintf(buf, sizeof(buf), fmt, first, rest...);
        return (n >= 0 && n < static_cast<int>(sizeof(buf)))
            ? Event(buf)
            : RequireValidationProbe(false, "Probe witness exceeds 95-byte diagnostic cap");
    }

    static bool AllAssemblyReady(PlayWorld world, PlayObjectRef objRef, std::uint64_t* outSurf = nullptr, std::uint64_t* outDev = nullptr) {
        auto f = world.Find<PlayObject>(objRef);
        if (!f || !f.borrow) return false;
        bool ready = false;
        (void)f.borrow.Use([&](PlayObject& owner) {
            auto fr = owner.FindComponentByKey<StaticMeshComponent>("frame");
            auto md = owner.FindComponentByKey<StaticMeshComponent>("module");
            if (!fr || !fr.borrow || !md || !md.borrow) return Core::RuntimeResult::Success();
            PlayVisualStatus s1{}, s2{};
            if (!fr.borrow.Use([&](StaticMeshComponent& c) { return c.GetVisualStatus(s1); })) return Core::RuntimeResult::Success();
            if (!md.borrow.Use([&](StaticMeshComponent& c) { return c.GetVisualStatus(s2); })) return Core::RuntimeResult::Success();
            if (s1.state == PlayVisualState::Ready && s2.state == PlayVisualState::Ready) {
                ready = true;
                if (outSurf) *outSurf = s1.surfaceGeneration;
                if (outDev) *outDev = s1.deviceEpoch;
            }
            return Core::RuntimeResult::Success();
        });
        return ready;
    }

    Core::RuntimeResult SpawnTwoRuntimeAssemblies(PlayLevel level, PreparedModelRef ref, float y, bool isMain) {
        PlayModelNodeOverride ov0{};
        (void)TryMakeModelNodeKey("frame", ov0.node);
        (void)Asset::TryMakeMeshSlotKey(isMain ? "panel" : "frame", ov0.slot);
        ov0.material = isMain ? matRuntimeA_ : matRuntimeB_;

        PlayModelDesc d0{};
        d0.transform.translation = Math::Vec3(3.9f, y, -10.0f);
        d0.transform.scale = Math::Vec3(0.6f, 0.6f, 0.6f);
        d0.overrides = &ov0;
        d0.overrideCount = 1;
        auto m0 = level.CreateModel(ref, d0);
        if (!m0.result) return m0.result;

        PlayModelDesc d1{};
        d1.transform.translation = Math::Vec3(6.5f, y, -10.0f);
        d1.transform.scale = Math::Vec3(0.6f, 0.6f, 0.6f);
        auto m1 = level.CreateModel(ref, d1);
        if (!m1.result) return m1.result;

        if (isMain) {
            mainRt_[0] = m0.root;
            mainRt_[1] = m1.root;
        } else {
            streamRt_[0] = m0.root;
            streamRt_[1] = m1.root;
        }
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult CaptureMainSurvivors() {
        static const char* kKeys[4] = {"hub", "frame", "module", "anchor"};
        for (unsigned i = 0; i < 2; ++i) {
            auto f = GetWorld().Find<PlayObject>(mainRt_[i]);
            if (!f || !f.borrow) return RequireValidationProbe(false, "Missing Main runtime assembly owner");
            auto r = f.borrow.Use([&](PlayObject& owner) {
                for (unsigned k = 0; k < 4; ++k) {
                    auto c = owner.FindComponentByKey<SceneComponent>(kKeys[k]);
                    if (!c || !c.borrow) return RequireValidationProbe(false, "Missing Main assembly node");
                    mainSurvivors_[i * 4 + k] = c.component;
                }
                return Core::RuntimeResult::Success();
            });
            if (!r) return r;
        }
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult VerifyMainSurvivors() {
        static const char* kKeys[4] = {"hub", "frame", "module", "anchor"};
        for (unsigned i = 0; i < 2; ++i) {
            auto f = GetWorld().Find<PlayObject>(mainRt_[i]);
            if (!f || !f.borrow) return RequireValidationProbe(false, "Main assembly survivor expired");
            auto r = f.borrow.Use([&](PlayObject& owner) {
                for (unsigned k = 0; k < 4; ++k) {
                    auto c = owner.FindComponentByKey<SceneComponent>(kKeys[k]);
                    if (!c || !c.borrow || c.component != mainSurvivors_[i * 4 + k]) {
                        return RequireValidationProbe(false, "Main assembly survivor component rebound");
                    }
                }
                return Core::RuntimeResult::Success();
            });
            if (!r) return r;
        }
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult RunSlotPivotVisibilityChecks() {
        auto world = GetWorld();
        auto f0 = world.Find<PlayObject>(mainRt_[0]);
        auto f1 = world.Find<PlayObject>(mainRt_[1]);
        if (!f0 || !f0.borrow || !f1 || !f1.borrow) return RequireValidationProbe(false, "Main assembly missing");

        Math::Transform baseSibling{};
        auto r = f1.borrow.Use([&](PlayObject& o1) {
            auto fr1 = o1.FindComponentByKey<StaticMeshComponent>("frame");
            if (!fr1 || !fr1.borrow) return RequireValidationProbe(false, "Sibling frame missing");
            PlayMaterialSlotState beaconState{};
            if (auto sr = fr1.borrow.Use([&](StaticMeshComponent& c) { return c.FindSlotState("beacon", beaconState); }); !sr) return sr;
            if (beaconState.origin == PlayMaterialOverrideOrigin::InstanceOverride || !beaconState.used || beaconState.effectiveMaterial != beaconDefaultId_) {
                return RequireValidationProbe(false, "Sibling default slot altered");
            }
            PlayMaterialSlotState unusedState{};
            if (!fr1.borrow.Use([&](StaticMeshComponent& c) { return c.FindSlotState("unused_nonzero", unusedState); }) || unusedState.used) {
                return RequireValidationProbe(false, "Unused nonzero slot invalid or unexpectedly used");
            }
            (void)unusedNonZeroId_;
            auto hb1 = o1.FindComponentByKey<SceneComponent>("hub");
            return hb1.borrow.Use([&](SceneComponent& p) { return p.GetLocalTransform(baseSibling); });
        });
        if (!r) return r;

        r = f0.borrow.Use([&](PlayObject& o0) {
            auto fr0 = o0.FindComponentByKey<StaticMeshComponent>("frame");
            auto hb0 = o0.FindComponentByKey<SceneComponent>("hub");
            auto an0 = o0.FindComponentByKey<StaticMeshComponent>("anchor");
            if (!fr0 || !fr0.borrow || !hb0 || !hb0.borrow || !an0 || !an0.borrow) {
                return RequireValidationProbe(false, "Target assembly nodes missing");
            }
            if (auto sr = fr0.borrow.Use([&](StaticMeshComponent& c) {
                if (auto ar = c.SetMaterialOverride("beacon", matRuntimeA_); !ar) return ar;
                PlayMaterialSlotState st{};
                if (auto gr = c.FindSlotState("beacon", st); !gr) return gr;
                if (st.origin != PlayMaterialOverrideOrigin::InstanceOverride || st.effectiveMaterial != matRuntimeA_) {
                    return RequireValidationProbe(false, "Slot override failed to apply");
                }
                if (cycle_ > 0) {
                    if (auto rr = c.ResetMaterialOverride("beacon"); !rr) return rr;
                    if (auto gr2 = c.FindSlotState("beacon", st); !gr2) return gr2;
                    if (st.origin == PlayMaterialOverrideOrigin::InstanceOverride || st.effectiveMaterial != beaconDefaultId_) {
                        return RequireValidationProbe(false, "Slot reset failed to restore default");
                    }
                }
                return Core::RuntimeResult::Success();
            }); !sr) return sr;

            if (auto pr = hb0.borrow.Use([&](SceneComponent& p) {
                Math::Transform t = Math::Transform::Identity();
                t.translation = Math::Vec3(0.0f, (cycle_ % 2 == 0) ? 0.65f : 0.5f, 0.0f);
                return p.SetLocalTransform(t);
            }); !pr) return pr;

            const auto anRef = an0.component;
            if (auto vr = an0.borrow.Use([&](StaticMeshComponent& c) {
                if (auto hr = c.SetVisible(false); !hr) return hr;
                return c.SetVisible(cycle_ == 0 || (cycle_ % 2 == 0));
            }); !vr) return vr;
            auto anAfter = o0.FindComponentByKey<StaticMeshComponent>("anchor");
            if (!anAfter || anAfter.component != anRef) return RequireValidationProbe(false, "Visibility toggle rebound handle");
            return Core::RuntimeResult::Success();
        });
        if (!r) return r;

        return f1.borrow.Use([&](PlayObject& o1) {
            auto fr1 = o1.FindComponentByKey<StaticMeshComponent>("frame");
            PlayMaterialSlotState beaconState{};
            if (auto sr = fr1.borrow.Use([&](StaticMeshComponent& c) { return c.FindSlotState("beacon", beaconState); }); !sr) return sr;
            if (beaconState.origin == PlayMaterialOverrideOrigin::InstanceOverride || !beaconState.used || beaconState.effectiveMaterial != beaconDefaultId_) {
                return RequireValidationProbe(false, "Cross-instance material leak on sibling");
            }
            auto hb1 = o1.FindComponentByKey<SceneComponent>("hub");
            Math::Transform sibNow{};
            if (auto pr = hb1.borrow.Use([&](SceneComponent& p) { return p.GetLocalTransform(sibNow); }); !pr) return pr;
            if (std::fabs(float(sibNow.translation[1]) - float(baseSibling.translation[1])) > 1e-4f) {
                return RequireValidationProbe(false, "Cross-instance pivot leak on sibling");
            }
            return Core::RuntimeResult::Success();
        });
    }

    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto r = RegisterValidationComponents(types);
        if (r) r = types.Register<ValidationCohortHost>();
        if (r) r = types.RegisterComponent<StaticMeshComponent>();
        if (r) r = types.RegisterComponent<CameraComponent>();
        if (r) r = types.RegisterComponent<ValidationHookWitness>();
        return r ? types.RegisterComponent<ValidationLaterWitness>() : r;
    }

    Core::RuntimeResult OnLevelInstanceSetup(PlayLevel level, const PlayLevelInstanceInfo& info) override {
        if (info.levelAsset == entryId_) {
            if (mainBound_) return RequireValidationProbe(false, "Unexpected Main rebind");
            mainBound_ = true;
            mainLevel_ = level;

            PlaySpawnDesc hostDesc{};
            auto hm = level.Create<ValidationCohortHost>(hostDesc, ownerHooks_, siblingHooks_);
            if (!hm) return hm.result;
            cohortHost_ = hm.object;
            return Core::RuntimeResult::Success();
        }
        if (info.levelAsset == streamId_) {
            streamLevel_ = level;
            return Core::RuntimeResult::Success();
        }
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnLevelInstanceReady(PlayLevel level, const PlayLevelInstanceInfo& info) override {
        if (info.levelAsset == entryId_) {
            auto r = level.FindPreparedModel(assemblyModelId_, mainModelRef_);
            if (!r) return r;
            PreparedModelInfo mi{};
            if (auto ir = level.GetPreparedModelInfo(mainModelRef_, mi); !ir) return ir;
            if (mi.nodeCount != 4) return RequireValidationProbe(false, "Assembly model requires >=4 nodes");
            if (auto sr = SpawnTwoRuntimeAssemblies(level, mainModelRef_, 1.7f, true); !sr) return sr;
            return Emit("event=main_setup;authored=4;runtime=2;total=6;nodes=4");
        }
        if (info.levelAsset == streamId_) {
            auto r = level.FindPreparedModel(assemblyModelId_, streamModelRef_);
            if (!r) return r;
            return SpawnTwoRuntimeAssemblies(level, streamModelRef_, -1.9f, false);
        }
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult OnFrame(float) override {
        auto world = GetWorld();
        auto levels = GetLevelManager();
        if (!world.IsOpen() || !mainBound_ || step_ == Step::Done) return Core::RuntimeResult::Success();
        if (++frames_ > 60000) return RequireValidationProbe(false, "Validation MeshModelProbe timed out");

        if (step_ == Step::WaitMainReady) {
            std::uint64_t surf = 0, dev = 0;
            if (!AllAssemblyReady(world, mainRt_[0], &surf, &dev) || !AllAssemblyReady(world, mainRt_[1])) {
                return Core::RuntimeResult::Success();
            }
            if (world.Inspect(cohortHost_).state != PlayReferenceState::Ready) return Core::RuntimeResult::Success();
            PlayContentStatistics st{};
            if (auto sr = levels.ContentStatistics(st); !sr) return sr;
            if (st.pending || st.gpuRetiring) return Core::RuntimeResult::Success();
            initialSurface_ = currentSurface_ = surf;
            currentDevice_ = dev;
            step_ = Step::FreezeBaseline;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::FreezeBaseline) {
            if (auto r = CaptureMainSurvivors(); !r) return r;
            if (ownerHooks_.prepare != 1 || ownerHooks_.start != 1 || siblingHooks_.prepare != 1 || siblingHooks_.start != 1) {
                return RequireValidationProbe(false, "Initial cohort hook baseline mismatch");
            }
            PlayContentStatistics st{};
            if (auto sr = levels.ContentStatistics(st); !sr) return sr;
            baseComponents_ = st.components;
            baseMeshes_ = st.meshes;
            baseMaterials_ = st.materials;
            baseTextures_ = st.textures;
            baseTuples_ = st.tuples;
            baseClaims_ = st.claims;
            basePlan_ = st.planCurrent;
            step_ = Step::LoadStream;
            return Emit("event=baseline;comp=%u;m=%u;mat=%u;tex=%u;tup=%u;clm=%u",
                        baseComponents_, baseMeshes_, baseMaterials_, baseTextures_, baseTuples_, baseClaims_);
        }

        if (step_ == Step::LoadStream) {
            auto req = levels.LoadStreamLevel(streamId_);
            if (!req) return req.result;
            op_ = req.operation;
            step_ = Step::WaitStreamReady;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::WaitStreamReady) {
            PlayLevelStatus status{};
            if (auto sr = levels.RequestStatus(op_, status); !sr) return sr;
            if (status.state == PlayContentState::Failed || status.state == PlayContentState::Cancelled) {
                return RequireValidationProbe(false, "ModelsStream load failed");
            }
            if (status.state != PlayContentState::Succeeded) return Core::RuntimeResult::Success();
            if (!AllAssemblyReady(world, streamRt_[0]) || !AllAssemblyReady(world, streamRt_[1])) {
                return Core::RuntimeResult::Success();
            }
            step_ = Step::VerifyAndMutate;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::VerifyAndMutate) {
            if (auto vr = VerifyMainSurvivors(); !vr) return vr;
            if (auto mr = RunSlotPivotVisibilityChecks(); !mr) return mr;

            if (cycle_ == 0 || cycle_ == 25 || cycle_ == 50 || cycle_ == 75) {
                auto hf = world.Find<PlayObject>(cohortHost_);
                auto mf = world.Find<PlayObject>(mainRt_[0]);
                if (!hf || !hf.borrow || !mf || !mf.borrow) return RequireValidationProbe(false, "Cohort target missing");
                auto r1 = hf.borrow.Use([&](PlayObject& o) {
                    ComponentSpawnDesc hd{}; hd.key = "later_lf";
                    auto m1 = o.AddComponent<ValidationLifetimeComponent>(hd, 12.f);
                    if (!m1) return m1.result;
                    hostLife_ = m1.component;
                    ComponentSpawnDesc ld{}; ld.key = "later_obs";
                    auto m2 = o.AddComponent<ValidationLaterWitness>(ld, laterStarts_);
                    if (!m2) return m2.result;
                    hostLater_ = m2.component;
                    return Core::RuntimeResult::Success();
                });
                if (!r1) return r1;
                auto r2 = mf.borrow.Use([&](PlayObject& o) {
                    ComponentSpawnDesc md{}; md.key = "later_mlf";
                    auto m3 = o.AddComponent<ValidationLifetimeComponent>(md, 15.f);
                    if (!m3) return m3.result;
                    mainLife_ = m3.component;
                    ComponentSpawnDesc ld{}; ld.key = "later_mobs";
                    auto m4 = o.AddComponent<ValidationLaterWitness>(ld, laterStarts_);
                    if (!m4) return m4.result;
                    mainLater_ = m4.component;
                    return Core::RuntimeResult::Success();
                });
                if (!r2) return r2;
                expectedLaterStarts_ += 2u;
                step_ = Step::WaitCohortReady;
                return Core::RuntimeResult::Success();
            }

            if (cycle_ == 0) {
                holdFrames_ = 0;
                step_ = Step::HoldVisualCapture;
                PlayContentStatistics st{};
                if (auto sr = levels.ContentStatistics(st); !sr) return sr;
                return Emit("event=visual_ready;cycle=0;instances=12;m=%u;mat=%u;tup=%u;unused=0",
                            st.meshes, st.materials, st.tuples);
            }
            step_ = (cycle_ == 50 && !surfaceReloaded_) ? Step::NeedSurface : Step::UnloadStream;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::WaitCohortReady) {
            auto hf = world.Find<PlayObject>(cohortHost_);
            auto mf = world.Find<PlayObject>(mainRt_[0]);
            if (!hf || !hf.borrow || !mf || !mf.borrow) return RequireValidationProbe(false, "Cohort target expired");
            bool hReady = false, mReady = false;
            (void)hf.borrow.Use([&](PlayObject& o) {
                hReady = (o.InspectComponent(hostLife_).state == PlayReferenceState::Ready) &&
                         (o.InspectComponent(hostLater_).state == PlayReferenceState::Ready);
                return Core::RuntimeResult::Success();
            });
            (void)mf.borrow.Use([&](PlayObject& o) {
                mReady = (o.InspectComponent(mainLife_).state == PlayReferenceState::Ready) &&
                         (o.InspectComponent(mainLater_).state == PlayReferenceState::Ready);
                return Core::RuntimeResult::Success();
            });
            if (!hReady || !mReady) return Core::RuntimeResult::Success();
            if (laterStarts_ != expectedLaterStarts_) return RequireValidationProbe(false, "Later cohort did not start");
            if (ownerHooks_.prepare != 1 || ownerHooks_.start != 1 || siblingHooks_.prepare != 1 || siblingHooks_.start != 1) {
                return RequireValidationProbe(false, "Owner or sibling hooks replayed on post-Ready cohort addition");
            }
            if (auto hr = hf.borrow.Use([&](PlayObject& o) {
                auto a = o.RequestRemoveComponent(hostLife_);
                auto b = o.RequestRemoveComponent(hostLater_);
                return !a ? a.result : b.result;
            }); !hr) return hr;
            if (auto mr = mf.borrow.Use([&](PlayObject& o) {
                auto a = o.RequestRemoveComponent(mainLife_);
                auto b = o.RequestRemoveComponent(mainLater_);
                return !a ? a.result : b.result;
            }); !mr) return mr;
            step_ = Step::CleanupCohort;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::CleanupCohort) {
            PlayContentStatistics st{};
            if (auto sr = levels.ContentStatistics(st); !sr) return sr;
            if (st.pendingComponents || st.endingComponents || st.retiringComponents || st.componentCommands) {
                return Core::RuntimeResult::Success();
            }
            if (cycle_ == 0) {
                holdFrames_ = 0;
                step_ = Step::HoldVisualCapture;
                return Emit("event=visual_ready;cycle=0;instances=12;m=%u;mat=%u;tup=%u;unused=0",
                            st.meshes, st.materials, st.tuples);
            }
            step_ = (cycle_ == 50 && !surfaceReloaded_) ? Step::NeedSurface : Step::UnloadStream;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::HoldVisualCapture) {
            if (HoldValidationCaptureRequested() && ++holdFrames_ < 4500) {
                return Core::RuntimeResult::Success();
            }
            if (auto f0 = world.Find<PlayObject>(mainRt_[0]); f0 && f0.borrow) {
                if (auto r = f0.borrow.Use([&](PlayObject& o0) {
                    if (auto fr = o0.FindComponentByKey<StaticMeshComponent>("frame"); fr && fr.borrow) {
                        if (auto rr = fr.borrow.Use([&](StaticMeshComponent& c) { return c.ResetMaterialOverride("beacon"); }); !rr) return rr;
                    }
                    if (auto an = o0.FindComponentByKey<StaticMeshComponent>("anchor"); an && an.borrow) {
                        if (auto vr = an.borrow.Use([&](StaticMeshComponent& c) { return c.SetVisible(false); }); !vr) return vr;
                    }
                    return Core::RuntimeResult::Success();
                }); !r) return r;
            }
            step_ = Step::UnloadStream;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::NeedSurface) {
            step_ = Step::WaitSurface;
            return Emit("event=need_surface;n=%u;surface=%llu", cycle_, (unsigned long long)currentSurface_);
        }

        if (step_ == Step::WaitSurface) {
            std::uint64_t surf = 0, dev = 0;
            if (!AllAssemblyReady(world, mainRt_[0], &surf, &dev) || !AllAssemblyReady(world, mainRt_[1])) return Core::RuntimeResult::Success();
            if (surf > initialSurface_ || dev > currentDevice_) {
                currentSurface_ = surf;
                currentDevice_ = dev;
                surfaceReloaded_ = true;
                if (auto vr = VerifyMainSurvivors(); !vr) return vr;
                step_ = Step::UnloadStream;
                return Emit("event=surface_ok;n=%u;g=%llu", cycle_, (unsigned long long)currentSurface_);
            }
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::UnloadStream) {
            if (auto f0 = world.Find<PlayObject>(mainRt_[0]); f0 && f0.borrow) {
                if (auto r = f0.borrow.Use([&](PlayObject& o0) {
                    if (auto an = o0.FindComponentByKey<StaticMeshComponent>("anchor"); an && an.borrow) {
                        return an.borrow.Use([&](StaticMeshComponent& c) { return c.SetVisible(false); });
                    }
                    return Core::RuntimeResult::Success();
                }); !r) return r;
            }
            for (auto& obj : streamRt_) {
                if (obj.IsValid()) {
                    if (auto dr = world.RequestDestroy(obj); !dr) return dr.result;
                }
            }
            auto req = levels.UnloadStreamLevel(streamId_);
            if (!req) return req.result;
            op_ = req.operation;
            step_ = Step::WaitStreamUnloaded;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::WaitStreamUnloaded) {
            PlayLevelStatus status{};
            if (auto sr = levels.RequestStatus(op_, status); !sr) return sr;
            if (status.state == PlayContentState::Failed || status.state == PlayContentState::Cancelled) {
                return RequireValidationProbe(false, "ModelsStream unload failed");
            }
            if (status.state != PlayContentState::Succeeded) return Core::RuntimeResult::Success();
            if (auto tr = levels.TrimContentCache(); !tr) return tr;
            PlayContentStatistics st{};
            if (auto sr = levels.ContentStatistics(st); !sr) return sr;
            if (st.pending || st.planCurrent != basePlan_ || st.gpuRetiring ||
                st.pendingComponents || st.endingComponents || st.retiringComponents || st.componentCommands ||
                st.components != baseComponents_ || st.meshes != baseMeshes_ ||
                st.materials != baseMaterials_ || st.textures != baseTextures_ ||
                st.tuples != baseTuples_ || st.claims != baseClaims_) {
                return Core::RuntimeResult::Success();
            }
            if (auto r = Emit("event=cycle;n=%u;instances=12;m=%u;mat=%u;tup=%u;clm=%u;plan=0;ret=0",
                              cycle_, st.meshes, st.materials, st.tuples, st.claims); !r) {
                return r;
            }
            ++cycle_;
            if (cycle_ < 100) {
                streamRt_[0] = {};
                streamRt_[1] = {};
                step_ = Step::LoadStream;
                return Core::RuntimeResult::Success();
            }
            step_ = Step::CloseRuntime;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::CloseRuntime) {
            finalDrainTarget_ = 0;
            step_ = Step::Drain;
            return Core::RuntimeResult::Success();
        }

        if (step_ == Step::Drain) {
            if (auto tr = levels.TrimContentCache(); !tr) return tr;
            PlayContentStatistics st{};
            if (auto sr = levels.ContentStatistics(st); !sr) return sr;
            if (!finalDrainTarget_) {
                finalDrainTarget_ = st.submitted;
                return Emit("event=drain_target;submitted=%llu", (unsigned long long)finalDrainTarget_);
            }
            if (st.pendingComponents || st.endingComponents || st.retiringComponents || st.componentCommands ||
                st.pending || st.heldPackets || st.gpuRetiring || st.planCurrent != basePlan_ ||
                st.completed < finalDrainTarget_ || st.components != baseComponents_) {
                return Core::RuntimeResult::Success();
            }
            if (auto vr = VerifyMainSurvivors(); !vr) return vr;
            if (ownerHooks_.prepare != 1 || ownerHooks_.start != 1 || siblingHooks_.prepare != 1 || siblingHooks_.start != 1) {
                return RequireValidationProbe(false, "Final owner/sibling hook replay detected");
            }
            if (auto r = Emit("event=final;cycles=100;instances=12;base=%u;end=%u;plan=0;ret=0;unused=0",
                              baseComponents_, st.components); !r) {
                return r;
            }
            step_ = Step::Done;
            return Emit("event=done;cycles=100;surface=%llu;replays=0", (unsigned long long)currentSurface_);
        }
        return Core::RuntimeResult::Success();
    }
};

#else

class UnavailableContentValidationMeshModelProbeGame final : public PlayGame {
protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry&) override {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::Unsupported,
                                            "Validation.MeshModelProbe",
                                            "Debug-only mesh-model probe is unavailable in Release.");
    }
};

#endif

} // namespace

Core::Owned<GameFramework::PlayGame> CreateContentValidationMeshModelProbeGame() {
#if JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS || JETENGINE_ENABLE_ANDROID_DEBUG_DIAGNOSTICS
    return std::make_unique<ContentValidationMeshModelProbeGame>();
#else
    return std::make_unique<UnavailableContentValidationMeshModelProbeGame>();
#endif
}

} // namespace JetEngine::ContentValidation
