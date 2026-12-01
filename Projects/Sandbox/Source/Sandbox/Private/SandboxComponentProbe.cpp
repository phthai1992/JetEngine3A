#include "SandboxComponents.h"
#include "PlayGame.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include <array>
#include <cstdio>

namespace JetEngine::Sandbox {
namespace {
using namespace GameFramework;
Core::RuntimeResult Require(bool ok, const char* message) {
    return ok ? Core::RuntimeResult::Success()
              : Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                             "Sandbox.ComponentProbe", message);
}
Asset::AssetId AssetId(const char* value) {
    Asset::AssetId id;
    (void)Asset::TryParseAssetId(value, id);
    return id;
}
struct HookCensus {
    unsigned prepare = 0, start = 0, stop = 0, release = 0;
    bool endingObserved = false;
};
// A project-owned witness uses ordinary hooks. Its counts observe real dispatch;
// they do not substitute for the store census or the custom health capability.
class ComponentWitness final : public PlayComponent {
    JET_OBJECT_BODY(ComponentWitness, PlayComponent)
public:
    ComponentWitness(HookCensus& counts, const PlayComponentRef& watched)
        : counts_(counts), watched_(watched) {
    }

private:
    Core::RuntimeResult OnPrepare() override {
        ++counts_.prepare;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStart() override {
        ++counts_.start;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStop(PlayEndReason) override {
        ++counts_.stop;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRelease() override {
        ++counts_.release;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnUpdate(float) override {
        auto state = InspectComponent(watched_);
        if (!state)
            return state.result;
        if (state.state == PlayReferenceState::Ending)
            counts_.endingObserved = true;
        return Core::RuntimeResult::Success();
    }
    HookCensus& counts_;
    const PlayComponentRef& watched_;
};
JET_OBJECT_IMPL_NO_FACTORY(ComponentWitness, PlayComponent)

class ComponentProbeGame final : public PlayGame {
    enum class Step {
        Rig,
        WaitRig,
        Add,
        Ready,
        Ending,
        Expired,
        CameraAdd,
        CameraReady,
        CameraRemove,
        CameraRestore,
        StreamLoad,
        StreamReady,
        StreamUnload,
        StreamGone,
        WaitSurface,
        Close,
        Drain,
        Done
    };
    Step step_ = Step::Rig;
    std::array<PlayObjectRef, 2> owners_{};
    std::array<PlayComponentRef, 4> parts_{};
    std::array<PlayComponentRef, 2> defaults_{};
    PlayComponentRef camera_{}, secondCamera_{}, member_{}, previous_{}, witness_{};
    PlayObjectRef streamOwner_{};
    PlayComponentRef streamMember_{};
    PlayContentRequestId operation_{};
    HookCensus hooks_{};
    unsigned cycle_ = 0, waitFrames_ = 0, readyParts_ = 0, emptyFrames_ = 0;
    std::uint32_t baseline_ = 0;
    std::uint64_t baselineNative_ = 0, surface_ = 0, device_ = 0, drainSubmitted_ = 0;
    bool surfaceChanged_ = false, mainBound_ = false;
    const Asset::AssetId stream_ = AssetId("50b9a9ad-2ae0-475f-9df6-0a44bdc44822");

    template <class F> Core::RuntimeResult Owner(unsigned index, F&& visitor) {
        auto found = GetWorld().Find<PlayObject>(owners_[index]);
        if (!found)
            return found.result;
        if (!found.borrow)
            return Require(false, "Owner is not Ready");
        return found.borrow.Use(std::forward<F>(visitor));
    }
    Core::RuntimeResult Event(const char* text) {
        return RecordDiagnostic("Sandbox.ComponentProbe", text, true);
    }
    template <class... A> Core::RuntimeResult Emit(const char* format, A... args) {
        char text[96]{};
        const auto size = std::snprintf(text, sizeof(text), format, args...);
        return size >= 0 && size < static_cast<int>(sizeof(text))
                   ? Event(text)
                   : Require(false, "Probe witness exceeds diagnostic byte cap");
    }
    Core::RuntimeResult State(const char* state) {
        const auto id = member_.Object();
        return Emit("event=state;n=%u;s=%s;id=%llu:%u:%u", cycle_, state,
                    (unsigned long long)id.domain, id.index, id.generation);
    }
    Core::RuntimeResult Census(const char* event) {
        PlayContentStatistics s;
        auto r = GetLevelManager().ContentStatistics(s);
        if (!r)
            return r;
        r = Emit("event=%s;c=%u;p=%u;e=%u;r=%u;q=%u", event, s.components, s.pendingComponents,
                 s.endingComponents, s.retiringComponents, s.componentCommands);
        if (!r)
            return r;
        r = Emit("event=resources;t=%u;m=%u;c=%u;held=%u;gpu=%llu;ret=%llu", s.tuples, s.meshes,
                 s.claims, s.heldPackets, (unsigned long long)s.gpuAllocated,
                 (unsigned long long)s.gpuRetiring);
        if (!r)
            return r;
        r = Emit("event=assets;materials=%u;textures=%u;scopes=%u;demands=%u;requests=%u",
                 s.materials, s.textures, s.scopes, s.demands, s.requests);
        if (!r)
            return r;
        return Emit("event=memory;native=%llu;plan=%llu;metadata=%llu",
                    (unsigned long long)s.nativeRequested, (unsigned long long)s.planCurrent,
                    (unsigned long long)s.frameworkMetadata);
    }
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto r = RegisterSandboxComponents(types);
        if (r)
            r = types.RegisterComponent<StaticMeshComponent>();
        if (r)
            r = types.RegisterComponent<CameraComponent>();
        return r ? types.RegisterComponent<ComponentWitness>() : r;
    }
    Core::RuntimeResult OnLevelInstanceSetup(PlayLevel level,
                                             const PlayLevelInstanceInfo& info) override {
        if (info.levelAsset == info.mainLevelAsset) {
            if (mainBound_)
                return Require(false, "Unexpected main population rebind");
            mainBound_ = true;
            PlaySpawnDesc d;
            d.transform.translation = Math::Vec3(-1, 0, -3);
            auto a = level.Create<SandboxPlayer>(d);
            if (!a)
                return a.result;
            owners_[0] = a.object;
            d.transform.translation = Math::Vec3(1, 0, -3);
            auto b = level.Create<SandboxDestructible>(d);
            if (!b)
                return b.result;
            owners_[1] = b.object;
            for (unsigned i = 0; i < 2; ++i) {
                auto id = owners_[i].Object();
                auto r = Emit("event=owner;i=%u;id=%llu:%u:%u", i, (unsigned long long)id.domain,
                              id.index, id.generation);
                if (!r)
                    return r;
            }
        } else if (info.levelAsset == stream_) {
            auto made = level.Create<SandboxDestructible>({});
            if (!made)
                return made.result;
            streamOwner_ = made.object;
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult ObserveSurface() {
        readyParts_ = 0;
        return Owner(0, [&](PlayObject& o) {
            for (unsigned i = 0; i < 4; ++i) {
                auto mesh = o.FindComponent<StaticMeshComponent>(parts_[i]);
                if (!mesh)
                    return mesh.result;
                if (!mesh.borrow)
                    return Require(false, "Mesh identity expired");
                auto r = mesh.borrow.Use([&](StaticMeshComponent& m) {
                    PlayVisualStatus status;
                    auto result = m.GetVisualStatus(status);
                    if (!result)
                        return result;
                    if (status.state == PlayVisualState::Failed)
                        return Require(false, "Mesh residency failed");
                    if (status.state == PlayVisualState::Ready)
                        ++readyParts_;
                    if (i == 0 && status.state == PlayVisualState::Ready) {
                        if (surface_ &&
                            (surface_ != status.surfaceGeneration || device_ != status.deviceEpoch))
                            surfaceChanged_ = true;
                        if (surface_ != status.surfaceGeneration || device_ != status.deviceEpoch) {
                            surface_ = status.surfaceGeneration;
                            device_ = status.deviceEpoch;
                            return Emit("event=surface;g=%llu;d=%llu;cycles=%u",
                                        (unsigned long long)surface_, (unsigned long long)device_,
                                        cycle_);
                        }
                    }
                    return Core::RuntimeResult::Success();
                });
                if (!r)
                    return r;
            }
            return Core::RuntimeResult::Success();
        });
    }
    Core::RuntimeResult OnFrame(float) override {
        if (!GetWorld().IsOpen() || !mainBound_ || step_ == Step::Done)
            return Core::RuntimeResult::Success();
        if (++waitFrames_ > 36000)
            return Require(false, "Probe did not progress within its bounded observation window");
        if (step_ != Step::Rig && step_ != Step::WaitRig && step_ != Step::Drain) {
            auto r = ObserveSurface();
            if (!r)
                return r;
        }
        switch (step_) {
        case Step::Rig: {
            PlayContentStatistics stats;
            auto r = GetLevelManager().ContentStatistics(stats);
            if (!r)
                return r;
            baseline_ = stats.components;
            baselineNative_ = stats.nativeRequested;
            for (unsigned i = 0; i < 2; ++i) {
                r = Owner(i, [&](PlayObject& o) {
                    auto c = o.FindComponentByKey<SandboxHealthComponent>("health");
                    if (!c || !c.borrow)
                        return Require(false, "Default health missing");
                    defaults_[i] = c.component;
                    return Core::RuntimeResult::Success();
                });
                if (!r)
                    return r;
            }
            PlayVisual visual;
            r = GetWorld().StartupVisual(visual);
            if (!r)
                return r;
            if (!visual.mesh.IsValid() || !visual.material.IsValid())
                return Require(false, "Packaged visual missing");
            r = Owner(0, [&](PlayObject& o) {
                for (unsigned i = 0; i < 4; ++i) {
                    char key[16]{};
                    std::snprintf(key, sizeof(key), "part_%u", i);
                    ComponentSpawnDesc d;
                    d.key = key;
                    d.scene = ScenePlacementDesc{};
                    d.scene->local.translation = Math::Vec3(float(i) * .5f, 0, 0);
                    auto made =
                        o.AddComponent<StaticMeshComponent>(d, StaticMeshSettings{visual, true});
                    if (!made)
                        return made.result;
                    parts_[i] = made.component;
                }
                ComponentSpawnDesc d;
                d.key = "camera";
                d.scene = ScenePlacementDesc{};
                d.scene->local.translation = Math::Vec3(1, 0, 3);
                auto made = o.AddComponent<CameraComponent>(d);
                camera_ = made.component;
                return made.result;
            });
            if (!r)
                return r;
            step_ = Step::WaitRig;
            return Census("rig_pending");
        }
        case Step::WaitRig: {
            auto r = ObserveSurface();
            if (!r || readyParts_ != 4)
                return r;
            r = GetWorld().SetCamera(camera_);
            if (!r)
                return r;
            step_ = Step::Add;
            return Event("event=camera_selected;which=first;ready_parts=4");
        }
        case Step::Add: {
            auto r = Owner(cycle_ % 2, [&](PlayObject& o) {
                if (previous_.IsValid() && previous_.Owner() == owners_[cycle_ % 2] &&
                    o.InspectComponent(previous_).state != PlayReferenceState::Expired)
                    return Require(false, "Old cycle identity rebound");
                ComponentSpawnDesc d;
                d.key = "cycle";
                auto made = o.AddComponent<SandboxHealthComponent>(d, 17);
                if (!made)
                    return made.result;
                member_ = made.component;
                hooks_.endingObserved = false;
                d.key = "witness";
                d.updateEnabled = true;
                auto witness = o.AddComponent<ComponentWitness>(d, hooks_, member_);
                if (!witness)
                    return witness.result;
                witness_ = witness.component;
                return Require(o.InspectComponent(member_).state == PlayReferenceState::Pending &&
                                   member_ != previous_,
                               "Addition was not a fresh Pending component");
            });
            if (!r)
                return r;
            step_ = Step::Ready;
            return State("Pending");
        }
        case Step::Ready: {
            auto r = Owner(cycle_ % 2, [&](PlayObject& o) {
                auto found = o.FindComponent<SandboxHealthComponent>(member_);
                if (!found || !found.borrow)
                    return Require(false, "Cycle health not Ready");
                auto observed = State("Ready");
                if (!observed)
                    return observed;
                auto used = found.borrow.Use([](SandboxHealthComponent& health) {
                    if (health.Maximum() != 17 || health.Current() != 17)
                        return Require(false, "Health settings changed");
                    health.ApplyDamage(7);
                    if (health.Current() != 10)
                        return Require(false, "Health event failed");
                    return health.RequestRemove().result;
                });
                if (used && o.InspectComponent(member_).state == PlayReferenceState::Ending)
                    hooks_.endingObserved = true;
                return used;
            });
            if (!r)
                return r;
            step_ = Step::Ending;
            return Core::RuntimeResult::Success();
        }
        case Step::Ending: {
            if (!hooks_.endingObserved)
                return Core::RuntimeResult::Success();
            auto r = Owner(cycle_ % 2, [&](PlayObject& o) {
                return o.RequestRemoveComponent(witness_).result;
            });
            if (!r)
                return r;
            step_ = Step::Expired;
            return State("Ending");
        }
        case Step::Expired: {
            bool expired = false;
            auto r = Owner(cycle_ % 2, [&](PlayObject& o) {
                expired = o.InspectComponent(member_).state == PlayReferenceState::Expired &&
                          o.InspectComponent(witness_).state == PlayReferenceState::Expired;
                return Core::RuntimeResult::Success();
            });
            if (!r || !expired)
                return r;
            r = State("Expired");
            if (!r)
                return r;
            ++cycle_;
            previous_ = member_;
            if (hooks_.prepare != cycle_ || hooks_.start != cycle_ || hooks_.stop != cycle_ ||
                hooks_.release != cycle_)
                return Require(false, "Witness lifecycle replay or omission");
            r = Emit("event=hooks;n=%u;p=%u;s=%u;t=%u;r=%u", cycle_, hooks_.prepare, hooks_.start,
                     hooks_.stop, hooks_.release);
            if (!r)
                return r;
            PlayContentStatistics stats;
            r = GetLevelManager().ContentStatistics(stats);
            if (!r)
                return r;
            if (stats.components != baseline_ + 5 || stats.pendingComponents ||
                stats.endingComponents || stats.retiringComponents || stats.componentCommands)
                return Require(false, "Cycle census did not return to live rig");
            step_ = cycle_ < 100 ? Step::Add : Step::CameraAdd;
            return Core::RuntimeResult::Success();
        }
        case Step::CameraAdd: {
            auto r = Owner(0, [&](PlayObject& o) {
                ComponentSpawnDesc d;
                d.key = "second_camera";
                d.scene = ScenePlacementDesc{};
                d.scene->local.translation = Math::Vec3(1, 0, 3);
                auto made = o.AddComponent<CameraComponent>(d, CameraSettings{.8f, .1f, 1000});
                secondCamera_ = made.component;
                return made.result;
            });
            if (!r)
                return r;
            step_ = Step::CameraReady;
            return Event("event=camera_added;selection=unchanged");
        }
        case Step::CameraReady: {
            auto r = GetWorld().SetCamera(secondCamera_);
            if (!r)
                return r;
            step_ = Step::CameraRemove;
            return Event("event=camera_selected;which=second");
        }
        case Step::CameraRemove: {
            auto r = Owner(
                0, [&](PlayObject& o) { return o.RequestRemoveComponent(secondCamera_).result; });
            if (!r)
                return r;
            step_ = Step::CameraRestore;
            return Event("event=camera_removed;expected_view=empty");
        }
        case Step::CameraRestore: {
            if (++emptyFrames_ <= 32)
                return Core::RuntimeResult::Success();
            auto r = GetWorld().SetCamera(camera_);
            if (!r)
                return r;
            step_ = Step::StreamLoad;
            return Event("event=camera_selected;which=first");
        }
        case Step::StreamLoad: {
            auto request = GetLevelManager().LoadStreamLevel(stream_);
            if (!request)
                return request.result;
            operation_ = request.operation;
            step_ = Step::StreamReady;
            return Event("event=stream_load");
        }
        case Step::StreamReady: {
            PlayLevelStatus status;
            auto r = GetLevelManager().RequestStatus(operation_, status);
            if (!r)
                return r;
            if (status.state == PlayContentState::Failed ||
                status.state == PlayContentState::Cancelled)
                return Require(false, "Stream load failed");
            if (status.state != PlayContentState::Succeeded)
                return Core::RuntimeResult::Success();
            auto owner = GetWorld().Find<PlayObject>(streamOwner_);
            if (!owner || !owner.borrow)
                return Require(false, "Stream owner missing");
            r = owner.borrow.Use([&](PlayObject& o) {
                auto member = o.FindComponentByKey<SandboxHealthComponent>("health");
                if (!member || !member.borrow)
                    return Require(false, "Stream health missing");
                streamMember_ = member.component;
                return Core::RuntimeResult::Success();
            });
            if (!r)
                return r;
            auto id = streamMember_.Object();
            r = Emit("event=stream_member;id=%llu:%u:%u", (unsigned long long)id.domain, id.index,
                     id.generation);
            if (!r)
                return r;
            step_ = Step::StreamUnload;
            return Census("stream_ready");
        }
        case Step::StreamUnload: {
            auto request = GetLevelManager().UnloadStreamLevel(stream_);
            if (!request)
                return request.result;
            operation_ = request.operation;
            step_ = Step::StreamGone;
            return Core::RuntimeResult::Success();
        }
        case Step::StreamGone: {
            PlayLevelStatus status;
            auto r = GetLevelManager().RequestStatus(operation_, status);
            if (!r)
                return r;
            if (status.state == PlayContentState::Failed ||
                status.state == PlayContentState::Cancelled)
                return Require(false, "Stream unload failed");
            if (status.state != PlayContentState::Succeeded)
                return Core::RuntimeResult::Success();
            if (GetWorld().Inspect(streamOwner_).state != PlayReferenceState::Expired)
                return Require(false, "Stream identity survived unload");
            step_ = Step::WaitSurface;
            return Census("stream_gone");
        }
        case Step::WaitSurface: {
            // A real host reload must occur. Waiting does not manufacture one.
            if (!surface_ || !surfaceChanged_ || readyParts_ != 4)
                return Core::RuntimeResult::Success();
            for (unsigned i = 0; i < 2; ++i) {
                auto r = Owner(i, [&](PlayObject& o) {
                    auto c = o.FindComponentByKey<SandboxHealthComponent>("health");
                    return Require(c && c.borrow && c.component == defaults_[i],
                                   "Surface reload rebound default identity");
                });
                if (!r)
                    return r;
            }
            auto r = Census("surface_survived");
            if (!r)
                return r;
            step_ = Step::Close;
            return Core::RuntimeResult::Success();
        }
        case Step::Close: {
            auto r = GetWorld().ClearCamera();
            if (!r)
                return r;
            for (auto owner : owners_) {
                auto request = GetWorld().RequestDestroy(owner);
                if (!request)
                    return request.result;
            }
            step_ = Step::Drain;
            return Event("event=owners_closing");
        }
        case Step::Drain: {
            auto r = GetLevelManager().TrimContentCache();
            if (!r)
                return r;
            PlayContentStatistics stats;
            r = GetLevelManager().ContentStatistics(stats);
            if (!r)
                return r;
            for (auto owner : owners_)
                if (GetWorld().Inspect(owner).state != PlayReferenceState::Expired)
                    return Core::RuntimeResult::Success();
            // Capture the close watermark once; later empty frames keep submitting.
            // Packet/retiring checks below still require real ownership drain.
            if (!drainSubmitted_) {
                drainSubmitted_ = stats.submitted;
                return Emit("event=drain_target;submitted=%llu",
                            (unsigned long long)drainSubmitted_);
            }
            if (stats.pendingComponents || stats.endingComponents || stats.retiringComponents ||
                stats.componentCommands || stats.pending || stats.heldPackets ||
                stats.gpuRetiring || stats.completed < drainSubmitted_)
                return Core::RuntimeResult::Success();
            // Two owners, their two roots/defaults, plus the live rig were owned
            // by this probe. Authored main members remain and are counted.
            if (stats.components != baseline_ - 4 || stats.nativeRequested >= baselineNative_)
                return Require(false, "Final actual census retained probe population");
            r = Census("final");
            if (!r)
                return r;
            r = Emit("event=fences;submitted=%llu;completed=%llu",
                     (unsigned long long)drainSubmitted_, (unsigned long long)stats.completed);
            if (!r)
                return r;
            step_ = Step::Done;
            return Emit("event=done;cycles=%u;surface=1", cycle_);
        }
        default:
            return Core::RuntimeResult::Success();
        }
    }
};
}
Core::Owned<GameFramework::PlayGame> CreateSandboxComponentProbeGame() {
    return std::make_unique<ComponentProbeGame>();
}
}
