#pragma once
// @je-contract: Docs/Architecture/Contracts/level-management.md | @je-adr: 0025, 0026, 0040
#include "PlayLevelManager.h"
#include <cstdint>
#include <string_view>

namespace JetEngine::GameFramework {

enum class PlayStreamPoll : std::uint8_t { Idle, Pending, Ready, Failed };

// Inert, value-type streaming request tracker. Never retains PlayLevelManager;
// callers pass a fresh callback-scoped PlayLevelManager on each operation/poll.
struct PlayStreamTracker final {
    PlayContentResult StartLoad(PlayLevelManager levels, Asset::AssetId id) {
        return Track(levels.LoadStreamLevel(id), id, PlayLevelState::Active);
    }
    PlayContentResult StartLoad(PlayLevelManager levels, std::string_view slotKey) {
        Asset::AssetId resolved{};
        const auto res = levels.ResolveLevelSlot(slotKey, resolved);
        if (res.Succeeded() && resolved.IsValid()) {
            return Track(levels.LoadStreamLevel(resolved), resolved, PlayLevelState::Active);
        }
        return Track(levels.LoadStreamLevel(slotKey), resolved, PlayLevelState::Active);
    }
    PlayContentResult StartPreload(PlayLevelManager levels, Asset::AssetId id) {
        return Track(levels.PreloadStreamLevel(id), id, PlayLevelState::Loaded);
    }
    PlayContentResult StartPreload(PlayLevelManager levels, std::string_view slotKey) {
        Asset::AssetId resolved{};
        const auto res = levels.ResolveLevelSlot(slotKey, resolved);
        if (res.Succeeded() && resolved.IsValid()) {
            return Track(levels.PreloadStreamLevel(resolved), resolved, PlayLevelState::Loaded);
        }
        return Track(levels.PreloadStreamLevel(slotKey), resolved, PlayLevelState::Loaded);
    }
    PlayContentResult StartUnload(PlayLevelManager levels, Asset::AssetId id) {
        return Track(levels.UnloadStreamLevel(id), id, PlayLevelState::Unloaded);
    }
    PlayContentResult StartUnload(PlayLevelManager levels, std::string_view slotKey) {
        Asset::AssetId resolved{};
        const auto res = levels.ResolveLevelSlot(slotKey, resolved);
        if (res.Succeeded() && resolved.IsValid()) {
            return Track(levels.UnloadStreamLevel(resolved), resolved, PlayLevelState::Unloaded);
        }
        return Track(levels.UnloadStreamLevel(slotKey), resolved, PlayLevelState::Unloaded);
    }

    PlayStreamPoll Poll(PlayLevelManager levels, bool requireVisualReady = true,
                        PlayLevelStatus* outStatus = nullptr) noexcept {
        if (!active_)
            return PlayStreamPoll::Idle;
        PlayLevelStatus status{};
        Core::RuntimeResult r = Core::RuntimeResult::Success();
        if (request_.IsValid())
            r = levels.RequestStatus(request_, status);
        else if (targetAsset_.IsValid())
            r = levels.LevelStatus(targetAsset_, status);
        else
            r = Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidTransition,
                                             "Play.StreamTracker", "No active stream target.");
        if (!r) {
            active_ = false;
            return PlayStreamPoll::Failed;
        }
        if (outStatus)
            *outStatus = status;
        if (status.state == PlayContentState::Failed ||
            status.state == PlayContentState::Cancelled ||
            status.actual == PlayLevelState::Failed) {
            active_ = false;
            return PlayStreamPoll::Failed;
        }
        bool reached = false;
        if (targetState_ == PlayLevelState::Unloaded) {
            reached = (status.actual == PlayLevelState::Unloaded) &&
                      (status.state == PlayContentState::Succeeded);
        } else if (targetState_ == PlayLevelState::Loaded) {
            reached = (status.actual == PlayLevelState::Loaded ||
                       status.actual == PlayLevelState::Active) &&
                      (status.state == PlayContentState::Succeeded);
        } else {
            const bool levelReady =
                requireVisualReady ? (status.actual == PlayLevelState::Active)
                                   : (status.actual == PlayLevelState::Active ||
                                      status.actual == PlayLevelState::Loaded);
            reached = levelReady && (status.state == PlayContentState::Succeeded);
        }
        if (reached) {
            active_ = false;
            return PlayStreamPoll::Ready;
        }
        return PlayStreamPoll::Pending;
    }

    void Reset() noexcept {
        targetAsset_ = {};
        request_ = {};
        targetState_ = PlayLevelState::Unloaded;
        active_ = false;
    }
    [[nodiscard]] bool IsActive() const noexcept {
        return active_;
    }
    [[nodiscard]] Asset::AssetId TargetAsset() const noexcept {
        return targetAsset_;
    }
    [[nodiscard]] PlayContentRequestId RequestId() const noexcept {
        return request_;
    }

private:
    PlayContentResult Track(PlayContentResult res, Asset::AssetId id,
                            PlayLevelState target) noexcept {
        if (res.result.Succeeded()) {
            targetAsset_ = id;
            request_ = res.operation;
            targetState_ = target;
            active_ = true;
        } else {
            active_ = false;
        }
        return res;
    }

    Asset::AssetId targetAsset_{};
    PlayContentRequestId request_{};
    PlayLevelState targetState_ = PlayLevelState::Unloaded;
    bool active_ = false;
};

} // namespace JetEngine::GameFramework
