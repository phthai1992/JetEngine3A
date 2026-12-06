#include "SandboxComponents.h"
#include "PlayLevelManager.h"
#include "PlayGame.h"
#include "WorldTypeRegistry.h"
#include <cstdio>
#include <cstring>
namespace JetEngine::Sandbox {
namespace {
Asset::AssetId LevelAsset(const char* text) {
    Asset::AssetId id;
    (void)Asset::TryParseAssetId(text, id);
    return id;
}
struct Targets {
    Asset::AssetId mainA = LevelAsset("b349dc0c-503f-4476-a7e6-40c6f91f100a"),
                   mainB = LevelAsset("0b839850-8d84-43fd-8b42-c08474602512"),
                   roomA = LevelAsset("50b9a9ad-2ae0-475f-9df6-0a44bdc44822"),
                   roomB = LevelAsset("138791a3-fef3-4c04-8e3a-0a46b0bcf911");
};
// Session data survives main opens; only population references are rebound.
struct PlayerState {
    GameFramework::PlayObjectRef player{};
    GameFramework::PlayLevelRef world{};
    std::uint64_t ticks = 0, score = 0;
    bool resourceProbe = false, levelRoot = false;
    std::uint64_t surface = 0, device = 0;
    Targets targets{};
};
class StreamProbeMember final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(StreamProbeMember, GameFramework::PlayObject)
public:
    std::uint64_t Updates() const noexcept {
        return updates_;
    }

private:
    Core::RuntimeResult OnUpdate(float) override {
        ++updates_;
        return Core::RuntimeResult::Success();
    }
    std::uint64_t updates_ = 0;
};
JET_OBJECT_IMPL_NO_FACTORY(StreamProbeMember, GameFramework::PlayObject)
class StreamingPlayer final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(StreamingPlayer, GameFramework::PlayObject)
public:
    StreamingPlayer(PlayerState& state, GameFramework::PlayGame& game)
        : state_(state), game_(game) {
    }

private:
    Core::RuntimeResult OnUpdate(float) override {
        ++state_.ticks;
        state_.score += 1;
        if (state_.resourceProbe) {
            GameFramework::PlayVisualStatus visual;
            auto r = GetVisualStatus(visual);
            if (!r)
                return r;
            if (visual.state == GameFramework::PlayVisualState::Ready &&
                (visual.surfaceGeneration != state_.surface ||
                 visual.deviceEpoch != state_.device)) {
                state_.surface = visual.surfaceGeneration;
                state_.device = visual.deviceEpoch;
                char text[192]{};
                auto id = Id();
                std::snprintf(
                    text, sizeof(text),
                    "state=Ready;surface=%llu;device=%llu;common=%llu:%u:%u;world=%llu:%llu",
                    (unsigned long long)state_.surface, (unsigned long long)state_.device,
                    (unsigned long long)id.domain, id.index, id.generation,
                    (unsigned long long)state_.world.world,
                    (unsigned long long)state_.world.worldGeneration);
                (void)game_.RecordDiagnostic("Sandbox.ProbeSurface", text);
            }
        }
        Application::InputSnapshot input;
        auto result = Input().ReadSnapshot(input);
        if (!result)
            return result;
        auto levels = Levels();
        auto world = GetWorld();
        const char* action = nullptr;
        auto load = [&](Asset::AssetId id, const char* key) {
            return state_.levelRoot ? levels.LoadStreamLevel(id) : levels.LoadStreamLevel(key);
        };
        auto unload = [&](Asset::AssetId id, const char* key) {
            return state_.levelRoot ? levels.UnloadStreamLevel(id) : levels.UnloadStreamLevel(key);
        };
        auto get = [&](Asset::AssetId id, const char* key, GameFramework::PlayLevel& out) {
            return state_.levelRoot ? levels.GetLevel(id, out) : levels.GetLevel(key, out);
        };
        if (input.WasPressed(Application::InputButton::W)) {
            result = (state_.levelRoot ? levels.PreloadStreamLevel(state_.targets.roomB)
                                       : levels.PreloadStreamLevel("room_b"))
                         .result;
            action = "preload_b";
        }
        if (input.WasPressed(Application::InputButton::S)) {
            result = unload(state_.targets.roomB, "room_b").result;
            action = "discard_b";
        }
        if (input.WasPressed(Application::InputButton::A) ||
            input.WasPressed(Application::InputButton::D)) {
            const bool show = input.WasPressed(Application::InputButton::D);
            result = state_.levelRoot ? levels.SetLevelVisible(state_.targets.roomB, show)
                                      : levels.SetLevelVisible("room_b", show);
            action = show ? "show_b" : "hide_b";
        }
        if (input.WasPressed(Application::InputButton::Space)) {
            result = load(state_.targets.roomB, "room_b").result;
            action = "load_b";
        }
        if (input.WasPressed(Application::InputButton::Down)) {
            GameFramework::PlayLevel room;
            result = get(state_.targets.roomA, "room_a", room);
            if (result)
                result = room.Create<SceneFramework::SceneObject>({}).result;
            if (result)
                result = unload(state_.targets.roomA, "room_a").result;
            action = "unload_a";
        }
        if (input.WasPressed(Application::InputButton::Up)) {
            result = load(state_.targets.roomA, "room_a").result;
            action = "reload_a";
        }
        if (input.WasPressed(Application::InputButton::Left)) {
            GameFramework::PlayLevel room;
            result = get(state_.targets.roomB, "room_b", room);
            if (result) {
                auto camera = room.Create<SceneFramework::SceneObject>({});
                result = camera.result;
                if (result)
                    result = world.SetViewpoint({camera.object});
            }
            action = "view_b";
        }
        if (input.WasPressed(Application::InputButton::Right)) {
            result = unload(state_.targets.roomB, "room_b").result;
            action = "unload_b";
        }
        if (action) {
            char text[192]{};
            auto id = Id();
            std::snprintf(text, sizeof(text),
                          "action=%s;player=%llu:%u:%u;ticks=%llu;score=%llu;code=%u", action,
                          (unsigned long long)id.domain, id.index, id.generation,
                          (unsigned long long)state_.ticks, (unsigned long long)state_.score,
                          unsigned(result.Code()));
            (void)game_.RecordDiagnostic("Sandbox.Additive", text);
        }
        return Core::RuntimeResult::Success();
    }
    PlayerState& state_;
    GameFramework::PlayGame& game_;
};
JET_OBJECT_IMPL_NO_FACTORY(StreamingPlayer, GameFramework::PlayObject)
class SavedGame final : public GameFramework::PlayGame {
public:
    explicit SavedGame(bool probe = false) : probe_(probe) {
        player_.resourceProbe = probe;
    }

private:
    Core::RuntimeResult OnConfigure(GameFramework::PlayTypeRegistry& types) override {
        auto registration = RegisterSandboxComponents(types);
        if (!registration)
            return registration;
        auto r = types.Register<StreamingPlayer>();
        return r && probe_ ? types.Register<StreamProbeMember>() : r;
    }
    Core::RuntimeResult
    OnLevelInstanceSetup(GameFramework::PlayLevel level,
                         const GameFramework::PlayLevelInstanceInfo& info) override {
        if (!level.IsOpen() || !info.instance.IsValid())
            return SceneFramework::DocumentError("Sandbox Level scope");
        if (probe_) {
            auto r = level.AvailableVisuals(choices_);
            if (!r)
                return r;
            if (choices_.meshCount != 9 || choices_.materialCount != 9)
                return SceneFramework::DocumentError("Probe requires packaged 9 by 9 resources");
        }
        const bool main = info.mainLevelAsset.IsValid()
                              ? info.levelAsset == info.mainLevelAsset
                              : std::strcmp(info.key.data(), "persistent") == 0;
        if (main) {
            player_.levelRoot = info.mainLevelAsset.IsValid();
            player_.world = info.instance;
            player_.surface = player_.device = 0;
            activeMain_ = info.mainLevelAsset;
            currentRoom_ = {};
            probeObject_ = {};
            player_.player = {};
            GameFramework::PlaySpawnDesc spawn;
            spawn.updateEnabled = true;
            if (probe_) {
                spawn.visual = {choices_.meshes[0], choices_.materials[0]};
                spawn.transform.translation = Math::Vec3(-1, 0, -3);
            }
            auto made = level.Create<StreamingPlayer>(spawn, player_, *this);
            if (!made)
                return made.result;
            player_.player = made.object;
            char text[192]{};
            auto id = made.object.Object();
            std::snprintf(text, sizeof(text),
                          "action=bind_main;player=%llu:%u:%u;ticks=%llu;score=%llu;code=0",
                          (unsigned long long)id.domain, id.index, id.generation,
                          (unsigned long long)player_.ticks, (unsigned long long)player_.score);
            auto r = RecordDiagnostic("Sandbox.Binding", text);
            if (!r)
                return r;
        } else if (probe_) {
            GameFramework::PlaySpawnDesc spawn;
            spawn.visible = true;
            spawn.transform.translation = Math::Vec3(1, 0, -3);
            spawn.visual = {choices_.meshes[(cycle_ / 9) % 9], choices_.materials[cycle_ % 9]};
            spawn.updateEnabled = player_.levelRoot;
            auto made = player_.levelRoot ? level.Create<StreamProbeMember>(spawn)
                                          : level.Create<SceneFramework::SceneObject>(spawn);
            if (!made)
                return made.result;
            probeObject_ = made.object;
        }
        if (!main && !currentRoom_.IsValid())
            currentRoom_ = info.levelAsset;
        return RecordDiagnostic("Sandbox.Saved.Setup", info.key.data());
    }
    Core::RuntimeResult
    OnLevelInstanceReady(GameFramework::PlayLevel,
                         const GameFramework::PlayLevelInstanceInfo& info) override {
        return RecordDiagnostic("Sandbox.Saved.Ready", info.key.data());
    }
    Core::RuntimeResult OnLevelInstanceClosing(GameFramework::PlayLevel,
                                               const GameFramework::PlayLevelInstanceInfo& info,
                                               GameFramework::PlayEndReason) override {
        return RecordDiagnostic("Sandbox.Saved.Closing", info.key.data());
    }
    Core::RuntimeResult ProbeVisual(GameFramework::PlayWorld world,
                                    GameFramework::PlayVisualStatus& out) {
        auto found = world.Find<StreamProbeMember>(probeObject_);
        if (!found)
            return found.result;
        if (!found.borrow)
            return SceneFramework::DocumentError("Probe member not ready");
        return found.borrow.Use(
            [&](StreamProbeMember& object) { return object.GetVisualStatus(out); });
    }
    Core::RuntimeResult ProbeUpdates(GameFramework::PlayWorld world, std::uint64_t& out) {
        auto found = world.Find<StreamProbeMember>(probeObject_);
        if (!found)
            return found.result;
        if (!found.borrow)
            return SceneFramework::DocumentError("Probe member not ready");
        return found.borrow.Use([&](StreamProbeMember& object) {
            out = object.Updates();
            return Core::RuntimeResult::Success();
        });
    }
    Core::RuntimeResult P2Record(GameFramework::PlayLevelManager levels, const char* step,
                                 std::uint64_t updates = 0) {
        GameFramework::PlayContentStatistics stats;
        auto r = levels.ContentStatistics(stats);
        if (!r)
            return r;
        char text[192]{};
        std::snprintf(text, sizeof(text),
                      "event=p2;step=%s;native=%llu;plan=%llu;updates=%llu;world=%llu:%llu", step,
                      (unsigned long long)stats.nativeRequested,
                      (unsigned long long)stats.planCurrent, (unsigned long long)updates,
                      (unsigned long long)player_.world.world,
                      (unsigned long long)player_.world.worldGeneration);
        return RecordDiagnostic("Sandbox.ResourceProbe", text);
    }
    Core::RuntimeResult P2Frame(GameFramework::PlayLevelManager levels,
                                GameFramework::PlayWorld world) {
        GameFramework::PlayContentStatistics stats;
        auto r = levels.ContentStatistics(stats);
        if (!r)
            return r;
        GameFramework::PlayLevelStatus status;
        if (p2Phase_ == 0) {
            p2Native_ = stats.nativeRequested;
            nextRoom_ = currentRoom_ == player_.targets.roomA ? player_.targets.roomB
                                                              : player_.targets.roomA;
            auto q = levels.PreloadStreamLevel(nextRoom_);
            if (!q)
                return q.result;
            request_ = q.operation;
            ++p2Phase_;
            return Core::RuntimeResult::Success();
        }
        if (p2Phase_ == 1 || p2Phase_ == 3) {
            r = levels.RequestStatus(request_, status);
            if (!r)
                return r;
            if (status.state == GameFramework::PlayContentState::Failed ||
                status.state == GameFramework::PlayContentState::Cancelled)
                return SceneFramework::DocumentError("P2 preparation failed", status.code);
            if (status.actual != GameFramework::PlayLevelState::Loaded)
                return Core::RuntimeResult::Success();
            GameFramework::PlayLevel absent;
            if (stats.nativeRequested != p2Native_ || !stats.planCurrent ||
                levels.GetLevel(nextRoom_, absent).Code() != Core::RuntimeResultCode::NotFound)
                return SceneFramework::DocumentError(
                    "Preload constructed a population or lost its plan");
            r = P2Record(levels, "prepared");
            if (!r)
                return r;
            auto q = p2Phase_ == 1 ? levels.UnloadStreamLevel(nextRoom_)
                                   : levels.LoadStreamLevel(nextRoom_);
            if (!q)
                return q.result;
            request_ = q.operation;
            ++p2Phase_;
            return Core::RuntimeResult::Success();
        }
        if (p2Phase_ == 2 || p2Phase_ == 7) {
            r = levels.RequestStatus(request_, status);
            if (!r)
                return r;
            if (status.state != GameFramework::PlayContentState::Succeeded)
                return Core::RuntimeResult::Success();
            if (stats.planCurrent || stats.nativeRequested != p2Native_)
                return SceneFramework::DocumentError("Discard retained P2 preparation/population");
            r = P2Record(levels, "discarded");
            if (!r)
                return r;
            if (p2Phase_ == 7) {
                p2Complete_ = true;
                return Core::RuntimeResult::Success();
            }
            auto q = levels.PreloadStreamLevel(nextRoom_);
            if (!q)
                return q.result;
            request_ = q.operation;
            ++p2Phase_;
            return Core::RuntimeResult::Success();
        }
        if (p2Phase_ == 4) {
            r = levels.RequestStatus(request_, status);
            if (!r)
                return r;
            if (status.state != GameFramework::PlayContentState::Succeeded)
                return Core::RuntimeResult::Success();
            GameFramework::PlayVisualStatus visual;
            r = ProbeVisual(world, visual);
            if (!r)
                return r;
            if (visual.state != GameFramework::PlayVisualState::Ready)
                return Core::RuntimeResult::Success();
            r = ProbeUpdates(world, p2Updates_);
            if (!r)
                return r;
            r = levels.SetLevelVisible(nextRoom_, false);
            if (!r)
                return r;
            r = P2Record(levels, "hide-request");
            p2Frames_ = 0;
            ++p2Phase_;
            return r;
        }
        if (++p2Frames_ < 60)
            return Core::RuntimeResult::Success();
        std::uint64_t updates = 0;
        r = ProbeUpdates(world, updates);
        if (!r)
            return r;
        if (updates < p2Updates_ + 58)
            return SceneFramework::DocumentError("Hidden population stopped updating");
        r = P2Record(levels, p2Phase_ == 5 ? "hidden" : "shown", updates - p2Updates_);
        if (!r)
            return r;
        p2Updates_ = updates;
        p2Frames_ = 0;
        if (p2Phase_ == 5) {
            r = levels.SetLevelVisible(nextRoom_, true);
            ++p2Phase_;
            return r;
        }
        auto q = levels.UnloadStreamLevel(nextRoom_);
        if (!q)
            return q.result;
        request_ = q.operation;
        ++p2Phase_;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult MainWitness(GameFramework::PlayLevelManager levels, bool initial) {
        GameFramework::PlayLevel root;
        auto r = levels.GetPersistentLevel(root);
        if (!r)
            return r;
        auto ref = root.Reference();
        if (!initial) {
            if (ref.world == previousWorld_.world || player_.player == previousPlayer_)
                return SceneFramework::DocumentError("Main open reused old population identity");
            GameFramework::PlayLevelStatus history;
            r = levels.RequestStatus(lastTerminal_, history);
            if (!r || history.state != GameFramework::PlayContentState::Succeeded)
                return SceneFramework::DocumentError(
                    "Recent terminal history lost through main open");
        }
        char text[192]{};
        auto id = player_.player.Object();
        auto asset = Asset::ToString(activeMain_);
        std::snprintf(text, sizeof(text),
                      "event=main;asset=%s;world=%llu:%llu;player=%llu:%u:%u;history=%u;score=%llu",
                      asset.c_str(), (unsigned long long)ref.world,
                      (unsigned long long)ref.worldGeneration, (unsigned long long)id.domain,
                      id.index, id.generation, initial ? 0 : 1, (unsigned long long)player_.score);
        return RecordDiagnostic("Sandbox.ResourceProbe", text);
    }
    Core::RuntimeResult AdvanceProbePhase1(GameFramework::PlayLevelManager levels,
                                           GameFramework::PlayWorld world) {
        GameFramework::PlayLevelStatus status;
        auto r = levels.RequestStatus(request_, status);
        if (!r)
            return r;
        if (status.state == GameFramework::PlayContentState::Failed ||
            status.state == GameFramework::PlayContentState::Cancelled)
            return SceneFramework::DocumentError("Probe stream failed", status.code);
        if (status.state != GameFramework::PlayContentState::Succeeded)
            return Core::RuntimeResult::Success();
        GameFramework::PlayVisualStatus visual;
        auto used = ProbeVisual(world, visual);
        if (!used)
            return used;
        if (visual.state != GameFramework::PlayVisualState::Ready)
            return Core::RuntimeResult::Success();
        GameFramework::PlayContentStatistics stats;
        r = levels.ContentStatistics(stats);
        if (!r)
            return r;
        char text[192]{};
        auto ref = player_.world;
        std::snprintf(
            text, sizeof(text),
            "event=cycle;n=%u;mesh=%u;material=%u;tuples=%u;claims=%u;held=%u;submitted=%llu;completed=%llu;plan=%llu;world=%llu:%llu;surface=%llu;device=%llu",
            cycle_, (cycle_ / 9) % 9, cycle_ % 9, stats.tuples, stats.claims, stats.heldPackets,
            (unsigned long long)stats.submitted, (unsigned long long)stats.completed,
            (unsigned long long)stats.planCurrent, (unsigned long long)ref.world,
            (unsigned long long)ref.worldGeneration,
            (unsigned long long)visual.surfaceGeneration,
            (unsigned long long)visual.deviceEpoch);
        r = RecordDiagnostic("Sandbox.ResourceProbe", text);
        if (!r)
            return r;
        auto main = Asset::ToString(activeMain_), stream = Asset::ToString(nextRoom_);
        auto id = player_.player.Object();
        std::snprintf(text, sizeof(text),
                      "event=targets;n=%u;main=%s;stream=%s;world=%llu:%llu;player=%llu:%u:%u",
                      cycle_, main.c_str(), stream.c_str(), (unsigned long long)ref.world,
                      (unsigned long long)ref.worldGeneration, (unsigned long long)id.domain,
                      id.index, id.generation);
        r = RecordDiagnostic("Sandbox.ResourceProbe", text);
        if (!r)
            return r;
        auto unload = levels.UnloadStreamLevel(currentRoom_);
        if (!unload)
            return unload.result;
        request_ = unload.operation;
        phase_ = 2;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult AdvanceProbePhase2And4(GameFramework::PlayLevelManager levels) {
        if (phase_ == 2) {
            GameFramework::PlayLevelStatus status;
            auto r = levels.RequestStatus(request_, status);
            if (!r)
                return r;
            if (status.state != GameFramework::PlayContentState::Succeeded)
                return Core::RuntimeResult::Success();
            lastTerminal_ = request_;
            currentRoom_ = nextRoom_;
            ++cycle_;
            if (cycle_ < 120 && cycle_ % 10 == 0) {
                previousWorld_ = player_.world;
                previousPlayer_ = player_.player;
                auto opened =
                    levels.OpenLevel(activeMain_ == player_.targets.mainA ? player_.targets.mainB
                                                                          : player_.targets.mainA);
                if (!opened)
                    return opened.result;
                request_ = opened.operation;
                phase_ = 4;
            } else
                phase_ = 0;
            return Core::RuntimeResult::Success();
        }
        GameFramework::PlayLevelStatus status;
        auto r = levels.RequestStatus(request_, status);
        if (!r)
            return r;
        if (status.state == GameFramework::PlayContentState::Failed ||
            status.state == GameFramework::PlayContentState::Cancelled)
            return SceneFramework::DocumentError("Probe main open failed", status.code);
        if (status.state != GameFramework::PlayContentState::Succeeded)
            return Core::RuntimeResult::Success();
        r = MainWitness(levels, false);
        if (r)
            phase_ = 0;
        return r;
    }
    Core::RuntimeResult FinalizeProbe(GameFramework::PlayLevelManager levels,
                                      GameFramework::PlayWorld world) {
        GameFramework::PlayLevelStatus a, b;
        auto r = levels.LevelStatus(player_.targets.roomA, a);
        if (r)
            r = levels.LevelStatus(player_.targets.roomB, b);
        if (!r)
            return r;
        if (a.actual != GameFramework::PlayLevelState::Unloaded ||
            b.actual != GameFramework::PlayLevelState::Unloaded)
            return Core::RuntimeResult::Success();
        r = levels.TrimContentCache();
        if (!r)
            return r;
        GameFramework::PlayContentStatistics stats;
        r = levels.ContentStatistics(stats);
        if (!r)
            return r;
        if (stats.tuples != 1 || stats.meshes != 1 || stats.materials != 1 || stats.claims != 1 ||
            stats.pending || stats.gpuRetiring || stats.planCurrent)
            return Core::RuntimeResult::Success();
        if (world.Inspect(player_.player).state != GameFramework::PlayReferenceState::Ready)
            return SceneFramework::DocumentError("Final main binding expired");
        char text[192]{};
        auto main = Asset::ToString(activeMain_), mesh = Asset::ToString(choices_.meshes[0]),
             material = Asset::ToString(choices_.materials[0]);
        std::snprintf(text, sizeof(text),
                      "event=retained;main=%s;mesh=%s;material=%s;definitions=1;world=%llu:%llu",
                      main.c_str(), mesh.c_str(), material.c_str(),
                      (unsigned long long)player_.world.world,
                      (unsigned long long)player_.world.worldGeneration);
        r = RecordDiagnostic("Sandbox.ResourceProbe", text);
        if (!r)
            return r;
        std::snprintf(
            text, sizeof(text),
            "event=final;cycles=%u;tuples=%u;meshes=%u;materials=%u;textures=%u;claims=%u;scopes=%u;demands=%u;requests=%u;plan=%llu;gpu=%llu;retiring=%llu",
            cycle_, stats.tuples, stats.meshes, stats.materials, stats.textures, stats.claims,
            stats.scopes, stats.demands, stats.requests, (unsigned long long)stats.planCurrent,
            (unsigned long long)stats.gpuAllocated, (unsigned long long)stats.gpuRetiring);
        finished_ = true;
        return RecordDiagnostic("Sandbox.ResourceProbe", text);
    }
    Core::RuntimeResult OnFrame(float) override {
        if (!probe_ || finished_)
            return Core::RuntimeResult::Success();
        auto levels = Levels();
        auto world = GetWorld();
        if (!world.IsOpen()) {
            if (!preparingLogged_) {
                GameFramework::PlayContentStatistics stats;
                auto r = levels.ContentStatistics(stats);
                if (!r)
                    return r;
                if (stats.pending) {
                    preparingLogged_ = true;
                    char text[128]{};
                    std::snprintf(text, sizeof(text), "event=preparing;pending=%u;plan=%llu",
                                  stats.pending, (unsigned long long)stats.planCurrent);
                    return RecordDiagnostic("Sandbox.ResourceProbe", text);
                }
            }
            return Core::RuntimeResult::Success();
        }
        if (!player_.levelRoot)
            return LegacyProbeFrame();
        if (++frames_ > 24000)
            return SceneFramework::DocumentError("Resource probe timed out",
                                                 Core::RuntimeResultCode::GameFailure);
        if (!initialMainLogged_) {
            auto r = MainWitness(levels, true);
            if (!r)
                return r;
            initialMainLogged_ = true;
        }
        if (!p2Complete_)
            return P2Frame(levels, world);
        if (phase_ == 0) {
            if (cycle_ == 120) {
                auto a = levels.UnloadStreamLevel(player_.targets.roomA),
                     b = levels.UnloadStreamLevel(player_.targets.roomB);
                if (!a)
                    return a.result;
                if (!b)
                    return b.result;
                phase_ = 5;
                return Core::RuntimeResult::Success();
            }
            nextRoom_ = currentRoom_ == player_.targets.roomA ? player_.targets.roomB
                                                              : player_.targets.roomA;
            auto request = levels.LoadStreamLevel(nextRoom_);
            if (!request)
                return request.result;
            if (!request.operation.IsValid())
                return SceneFramework::DocumentError("Expected a fresh stream activation");
            request_ = request.operation;
            phase_ = 1;
            return Core::RuntimeResult::Success();
        }
        if (phase_ == 1)
            return AdvanceProbePhase1(levels, world);
        if (phase_ == 2 || phase_ == 4)
            return AdvanceProbePhase2And4(levels);
        return FinalizeProbe(levels, world);
    }
    Core::RuntimeResult LegacyProbeFrame() {

        if (!probe_ || finished_)
            return Core::RuntimeResult::Success();
        auto world = GetWorld();
        if (!world.IsOpen()) {
            if (!preparingLogged_) {
                GameFramework::PlayContentStatistics stats;
                auto r = ContentStatistics(stats);
                if (!r)
                    return r;
                if (stats.pending) {
                    preparingLogged_ = true;
                    std::array<char, 128> text{};
                    std::snprintf(text.data(), text.size(), "event=preparing;pending=%u;plan=%llu",
                                  stats.pending, (unsigned long long)stats.planCurrent);
                    return RecordDiagnostic("Sandbox.ResourceProbe", text.data());
                }
            }
            return Core::RuntimeResult::Success();
        }
        if (++frames_ > 24000)
            return SceneFramework::DocumentError("Resource probe timed out",
                                                 Core::RuntimeResultCode::GameFailure);
        if (phase_ == 0) {
            if (cycle_ == 120) {
                auto a = world.UnloadLevel("room_a"), b = world.UnloadLevel("room_b");
                if (!a)
                    return a.result;
                if (!b)
                    return b.result;
                phase_ = 3;
                return Core::RuntimeResult::Success();
            }
            const char* next = cycle_ % 2 ? "room_a" : "room_b";
            auto r = world.LoadLevel(next);
            if (!r)
                return r.result;
            request_ = r.operation;
            phase_ = 1;
            return Core::RuntimeResult::Success();
        }
        if (phase_ == 1) {
            GameFramework::PlayLevelStatus status;
            auto r = world.RequestStatus(request_, status);
            if (!r)
                return r;
            if (status.state == GameFramework::PlayContentState::Failed)
                return SceneFramework::DocumentError("Probe activation failed", status.code);
            if (status.state != GameFramework::PlayContentState::Succeeded)
                return Core::RuntimeResult::Success();
            auto found = world.Find<SceneFramework::SceneObject>(probeObject_);
            if (!found || !found.borrow)
                return Core::RuntimeResult::Success();
            GameFramework::PlayVisualStatus visual;
            auto used = found.With([&](SceneFramework::SceneObject& object) {
                return object.GetVisualStatus(visual);
            });
            if (!used)
                return used;
            if (visual.state != GameFramework::PlayVisualState::Ready)
                return Core::RuntimeResult::Success();
            GameFramework::PlayContentStatistics stats;
            r = ContentStatistics(stats);
            if (!r)
                return r;
            std::array<char, 192> text{};
            std::snprintf(
                text.data(), text.size(),
                "event=cycle;n=%u;mesh=%u;material=%u;tuples=%u;claims=%u;held=%u;submitted=%llu;completed=%llu;plan=%llu;common=%llu:%u:%u;surface=%llu;device=%llu",
                cycle_, (cycle_ / 9) % 9, cycle_ % 9, stats.tuples, stats.claims, stats.heldPackets,
                (unsigned long long)stats.submitted, (unsigned long long)stats.completed,
                (unsigned long long)stats.planCurrent,
                (unsigned long long)player_.player.Object().domain, player_.player.Object().index,
                player_.player.Object().generation, (unsigned long long)visual.surfaceGeneration,
                (unsigned long long)visual.deviceEpoch);
            r = RecordDiagnostic("Sandbox.ResourceProbe", text.data());
            if (!r)
                return r;
            const char* old = cycle_ % 2 ? "room_b" : "room_a";
            auto unload = world.UnloadLevel(old);
            if (!unload)
                return unload.result;
            request_ = unload.operation;
            phase_ = 2;
            return Core::RuntimeResult::Success();
        }
        if (phase_ == 2) {
            GameFramework::PlayLevelStatus status;
            auto r = world.RequestStatus(request_, status);
            if (!r)
                return r;
            if (status.state != GameFramework::PlayContentState::Succeeded)
                return Core::RuntimeResult::Success();
            ++cycle_;
            phase_ = 0;
            return Core::RuntimeResult::Success();
        }
        GameFramework::PlayLevelStatus a, b;
        auto r = world.LevelStatus("room_a", a);
        if (r)
            r = world.LevelStatus("room_b", b);
        if (!r)
            return r;
        if (a.actual != GameFramework::PlayLevelState::Unloaded ||
            b.actual != GameFramework::PlayLevelState::Unloaded)
            return Core::RuntimeResult::Success();
        r = TrimContentCache();
        if (!r)
            return r;
        GameFramework::PlayContentStatistics stats;
        r = ContentStatistics(stats);
        if (!r)
            return r;
        if (stats.tuples != 1 || stats.meshes != 1 || stats.materials != 1 || stats.claims != 1 ||
            stats.pending || stats.gpuRetiring || stats.planCurrent)
            return Core::RuntimeResult::Success();
        if (world.Inspect(player_.player).state != GameFramework::PlayReferenceState::Ready)
            return SceneFramework::DocumentError("Persistent survivor expired");
        std::array<char, 192> text{};
        std::snprintf(
            text.data(), text.size(),
            "event=final;cycles=%u;tuples=%u;meshes=%u;materials=%u;textures=%u;claims=%u;scopes=%u;demands=%u;requests=%u;plan=%llu;gpu=%llu;retiring=%llu",
            cycle_, stats.tuples, stats.meshes, stats.materials, stats.textures, stats.claims,
            stats.scopes, stats.demands, stats.requests, (unsigned long long)stats.planCurrent,
            (unsigned long long)stats.gpuAllocated, (unsigned long long)stats.gpuRetiring);
        finished_ = true;
        return RecordDiagnostic("Sandbox.ResourceProbe", text.data());
    }
    bool p2Complete_ = false;
    unsigned p2Phase_ = 0, p2Frames_ = 0;
    std::uint64_t p2Native_ = 0, p2Updates_ = 0;
    bool probe_ = false, finished_ = false, preparingLogged_ = false, initialMainLogged_ = false;
    unsigned cycle_ = 0, phase_ = 0, frames_ = 0;
    GameFramework::PlayVisualChoices choices_{};
    GameFramework::PlayObjectRef probeObject_{}, previousPlayer_{};
    GameFramework::PlayContentRequestId request_{}, lastTerminal_{};
    GameFramework::PlayLevelRef previousWorld_{};
    Asset::AssetId activeMain_{}, currentRoom_{}, nextRoom_{};
    PlayerState player_{};
};
}
Core::Owned<GameFramework::PlayGame> CreateSandboxLevelStreamingProbeGame() {
    return std::make_unique<SavedGame>(true);
}
Core::Owned<GameFramework::PlayGame> CreateSandboxLevelStreamingGame() {
    return std::make_unique<SavedGame>();
}
}