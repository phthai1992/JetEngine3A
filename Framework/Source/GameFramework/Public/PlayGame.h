#pragma once
// @je-contract: Docs/Architecture/Contracts/gameplay-lifecycle.md | @je-adr: 0024, 0036, 0040
#include "PlayWorld.h"
#include "PlayLevelManager.h"
#include "PlayTypeRegistry.h"
namespace JetEngine::GameFramework {
// Session-owned high-level game. The private adapter supplies operation scopes;
// projects implement rules and managers, never a native object dispatch loop.
class PlayGame {
    friend class Detail::PlaySessionAdapter;

public:
    virtual ~PlayGame() = default;
    PlayGame(const PlayGame&) = delete;
    PlayGame& operator=(const PlayGame&) = delete;
    PlayGame(PlayGame&&) = delete;
    PlayGame& operator=(PlayGame&&) = delete;
    PlayWorld GetWorld() const noexcept;
    PlayLevelManager GetLevelManager() const noexcept;
    PlayLevelManager Levels() const noexcept {
        return GetLevelManager();
    }
    Core::RuntimeResult RequestLevel(PlayLevelDesc);
    // Session-only recovery is available in safe Preparing/Failed frames.
    PlayContentResult OpenWorld(Asset::AssetId);
    Core::RuntimeResult StartupStatus(PlayStartupStatus&) const;
    Core::RuntimeResult RequestStatus(PlayContentRequestId, PlayLevelStatus&) const;
    Core::RuntimeResult ContentStatistics(PlayContentStatistics&) const;
    Core::RuntimeResult TrimContentCache();
    // Critical bounded witnesses bypass Release sampling through the existing
    // sink seat. Retention/export loss still invalidates the observation.
    Core::RuntimeResult RecordDiagnostic(const char* stage, const char* message,
                                         bool critical = false);

protected:
    PlayGame() = default;
    virtual Core::RuntimeResult OnConfigure(PlayTypeRegistry&) {
        return Core::RuntimeResult::Success();
    }
    virtual PlayLevelDesc StartupLevel() const {
        return {};
    }
    virtual Core::RuntimeResult OnLevelSetup(PlayWorld) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnLevelInstanceSetup(PlayLevel, const PlayLevelInstanceInfo&) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnLevelInstanceReady(PlayLevel, const PlayLevelInstanceInfo&) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnLevelInstanceClosing(PlayLevel, const PlayLevelInstanceInfo&,
                                                       PlayEndReason) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnFrame(float) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnLevelClosing(PlayEndReason) {
        return Core::RuntimeResult::Success();
    }
    virtual Core::RuntimeResult OnShutdown() {
        return Core::RuntimeResult::Success();
    }

private:
    Detail::PlaySessionAdapter* owner_ = nullptr;
};
using PlayGameFactory = Core::Owned<PlayGame> (*)();
}
