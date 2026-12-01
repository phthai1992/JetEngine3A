#pragma once
#include "PlayWorldState.h"
namespace JetEngine::GameFramework::Detail {
class PlayDispatcher final {
    friend class PlayComponentDispatcher;
    friend class PlayWorldState;

public:
    static Core::RuntimeResult Prepare(PlayWorldState&, bool initial, World::LevelId only = {});
    static Core::RuntimeResult Start(PlayWorldState&, bool initial, World::LevelId only = {});
    static Core::RuntimeResult BeginFrame(PlayWorldState&);
    static Core::RuntimeResult Update(PlayWorldState&, float);
    static Core::RuntimeResult Drain(PlayWorldState&, World::LevelId only = {});
    static void BeginLevelClose(PlayWorldState&, World::LevelId, PlayEndReason) noexcept;
    static EngineRuntime::GameCleanupResult ReleaseLevel(PlayWorldState&, World::LevelId);
    static void BeginClose(PlayWorldState&, PlayEndReason) noexcept;
    static EngineRuntime::GameCleanupResult Close(PlayWorldState&, ObjectRuntime::ObjectCloseAccess,
                                                  PlayEndReason);
    static void Remember(PlayWorldState&, const Core::RuntimeResult&, Hook,
                         Record* record = nullptr);
    static Core::RuntimeResult FailureResult(const FailureSummary&);
    static void SaveSummary(FailureSummary&, const Core::RuntimeResult&, Hook,
                            const PlayWorldState&, const Record* record = nullptr);
    static void Census(const PlayWorldState&, const char* event) noexcept;

private:
    static Core::RuntimeResult Invoke(PlayWorldState&, Record&, Hook, float = 0);
    static void End(PlayWorldState&, Record&, PlayEndReason) noexcept;
    static Core::RuntimeResult Detach(PlayWorldState&, Record&);
    static void Reap(PlayWorldState&) noexcept;
};
}
