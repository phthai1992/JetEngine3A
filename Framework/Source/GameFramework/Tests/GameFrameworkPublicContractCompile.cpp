#include "CameraComponent.h"
#include "DirectionalLightComponent.h"
#include "LightComponent.h"
#include "PlayGame.h"
#include "PlayInput.h"
#include "PlayLevel.h"
#include "PlayLevelManager.h"
#include "PointLightComponent.h"
#include "SkyLightComponent.h"
#include "SpotLightComponent.h"

#if __has_include("LevelId.h") ||                                                                  \
                  __has_include("LevelTransitionTypes.h") ||                                       \
                                __has_include("toml++/toml.hpp") ||                                \
                                              __has_include("PlaySessionAdapter.h")
#error Ordinary gameplay compilation acquired streaming implementation roots.
#endif

namespace {
using namespace JetEngine;
using namespace GameFramework;
int prepares = 0, starts = 0, updates = 0, stops = 0, releases = 0, managerFinds = 0,
    managerRemovals = 0;
int objectLevelManagers = 0, gameLevelManagers = 0;
float finalX = 0;
std::uint64_t sample = 0;
bool guidePrepared = false;
// The README's additional type needs only its own metadata and registration.
class GuideBeacon final : public PlayObject {
    JET_OBJECT_BODY(GuideBeacon, PlayObject)
protected:
    Core::RuntimeResult OnPrepare() override {
        guidePrepared = true;
        return SetVisible(false);
    }
    Core::RuntimeResult OnUpdate(float) override {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Guide.Beacon",
                                            "Default-disabled object must not update.");
    }
};
JET_OBJECT_IMPL(GuideBeacon, PlayObject)
class AuthorMover final : public PlayObject {
    JET_OBJECT_BODY(AuthorMover, PlayObject)
protected:
    Core::RuntimeResult OnPrepare() override {
        ++prepares;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStart() override {
        ++starts;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnStop(PlayEndReason) override {
        ++stops;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnRelease() override {
        ++releases;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnUpdate(float deltaSeconds) override {
        ++updates;
        PlayLevel root;
        auto levels = GetLevelManager();
        auto checked = levels.GetPersistentLevel(root);
        if (!checked)
            return checked;
        ++objectLevelManagers;
        Application::InputSnapshot input;
        auto result = Input().ReadSnapshot(input);
        if (!result)
            return result;
        auto local = Math::Transform::Identity();
        result = GetTransform(local);
        if (!result)
            return result;
        if (input.IsDown(Application::InputButton::D))
            local.translation += Math::Vec3(deltaSeconds, 0, 0);
        result = SetTransform(local);
        if (result) {
            finalX = static_cast<float>(local.translation.x);
            sample = input.sampleSequence;
        }
        return result;
    }
};
JET_OBJECT_IMPL(AuthorMover, PlayObject)
class PlainManager final {
public:
    Core::RuntimeResult Setup(PlayWorld world) {
        world_ = world;
        PlaySpawnDesc desc;
        desc.updateEnabled = true;
        auto created = world_.Create<AuthorMover>(desc);
        if (created)
            actor_ = created.object;
        return created.result;
    }
    Core::RuntimeResult Step() {
        auto lookup = world_.Find<AuthorMover>(actor_);
        if (!lookup)
            return lookup.result;
        if (lookup.borrow) {
            ++managerFinds;
            auto result =
                lookup.borrow.Use([](AuthorMover& object) { return object.SetVisible(true); });
            if (!result)
                return result;
        }
        if (managerFinds == 2) {
            auto removed = world_.RequestDestroy(actor_);
            if (removed)
                ++managerRemovals;
            return removed.result;
        }
        return Core::RuntimeResult::Success();
    }

private:
    PlayWorld world_;
    PlayObjectRef actor_{};
};
static_assert(!std::is_copy_constructible<PlayObjectBorrow<AuthorMover>>::value,
              "Borrow is move-only.");
static_assert(!std::is_convertible<PlayObjectBorrow<AuthorMover>, AuthorMover*>::value,
              "No raw pointer conversion.");
static_assert(std::is_trivially_copyable<PlayLevel>::value, "Level views do not own providers.");
static_assert(std::is_trivially_copyable<PlayLevelRef>::value,
              "Level identities are inert values.");
static_assert(std::is_trivially_copyable<PlayContentRequestId>::value,
              "Request tokens do not pin work.");
static_assert(std::is_trivially_copyable<PlayLevelManager>::value,
              "Manager copies allocate no validation state.");
template <class Base>
[[maybe_unused]] void AllManagerMembers(Base& base, Asset::AssetId asset,
                                        PlayContentRequestId token) {
    auto levels = base.GetLevelManager();
    levels.OpenLevel(asset);
    levels.LoadStreamLevel(asset);
    levels.PreloadStreamLevel(asset);
    levels.UnloadStreamLevel(asset);
    PlayLevelStatus status;
    levels.LevelStatus(asset, status);
    levels.RequestStatus(token, status);
    PlayStartupStatus startup;
    levels.StartupStatus(startup);
    PlayLevel level;
    levels.GetLevel(asset, level);
    levels.GetPersistentLevel(level);
    levels.SetLevelVisible(asset, false);
    PlayContentStatistics statistics;
    levels.ContentStatistics(statistics);
    PlayContentRetention retention;
    levels.ContentRetention(retention);
    levels.TrimContentCache();
}
template void AllManagerMembers<PlayGame>(PlayGame&, Asset::AssetId, PlayContentRequestId);
template void AllManagerMembers<PlayObject>(PlayObject&, Asset::AssetId, PlayContentRequestId);
// Compile every streaming authoring seat without native/Host/parser includes.
template <class Base>
[[maybe_unused]] Core::RuntimeResult StreamingAuthoring(Base& author, Asset::AssetId asset) {
    auto levels = author.GetLevelManager();
    auto request = levels.PreloadStreamLevel(asset);
    if (!request)
        return request.result;
    PlayLevelStatus status;
    auto result = levels.LevelStatus(asset, status);
    if (!result)
        return result;
    if (request.operation.IsValid()) {
        result = levels.RequestStatus(request.operation, status);
        if (!result)
            return result;
    }
    request = levels.LoadStreamLevel(asset);
    if (!request)
        return request.result;
    PlayLevel level;
    result = levels.GetLevel(asset, level);
    if (!result)
        return result;
    result = levels.SetLevelVisible(asset, false);
    if (!result)
        return result;
    auto created = level.Create<AuthorMover>({});
    if (!created)
        return created.result;
    auto found = level.Find<AuthorMover>(created.object);
    if (!found)
        return found.result;
    auto removed = level.RequestDestroy(created.object);
    if (!removed)
        return removed.result;
    return levels.UnloadStreamLevel(asset).result;
}
template Core::RuntimeResult StreamingAuthoring<PlayGame>(PlayGame&, Asset::AssetId);
template Core::RuntimeResult StreamingAuthoring<PlayObject>(PlayObject&, Asset::AssetId);
class AuthorGame final : public PlayGame {
protected:
    Core::RuntimeResult OnConfigure(PlayTypeRegistry& types) override {
        auto result = types.Register<GuideBeacon>();
        return result ? types.Register<AuthorMover>() : result;
    }
    Core::RuntimeResult OnLevelSetup(PlayWorld world) override {
        auto beacon = world.Create<GuideBeacon>({});
        return beacon ? manager_.Setup(world) : beacon.result;
    }
    Core::RuntimeResult OnFrame(float) override {
        PlayContentStatistics stats;
        auto result = GetLevelManager().ContentStatistics(stats);
        if (!result)
            return result;
        ++gameLevelManagers;
        return manager_.Step();
    }

private:
    PlainManager manager_;
};
}
namespace JetEngine::GameFramework::ContractExample {
Core::Owned<PlayGame> CreateGame() {
    return std::make_unique<AuthorGame>();
}
bool Verified() {
    return guidePrepared && prepares == 1 && starts == 1 && updates == 1 && stops == 1 &&
           releases == 1 && finalX == 0.25f && sample == 77 && managerFinds == 2 &&
           managerRemovals == 1 && gameLevelManagers == 2 && objectLevelManagers == 1;
}
}
