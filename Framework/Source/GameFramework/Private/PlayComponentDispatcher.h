#pragma once
#include "PlayWorldState.h"
namespace JetEngine::GameFramework::Detail {
// Initial defaults and frozen ordinary-add cohorts share hook invocation.
class PlayComponentDispatcher final {
public:
    static Core::RuntimeResult Prepare(PlayWorldState&, Record&);
    static Core::RuntimeResult Start(PlayWorldState&, Record&);
    static Core::RuntimeResult Dynamic(PlayWorldState&);
    static Core::RuntimeResult Update(PlayWorldState&, Record&, float);
    static bool HasEnding(const PlayWorldState&, const Record&) noexcept;
    static void End(PlayWorldState&, Record&, PlayEndReason) noexcept;
    static void End(PlayWorldState&, ComponentRecord&, PlayEndReason) noexcept;
    static void Fail(PlayWorldState&, ComponentRecord&, PlayEndReason) noexcept;
    static Core::RuntimeResult Stop(PlayWorldState&, Record&, bool& attempted);
    static Core::RuntimeResult Release(PlayWorldState&, Record&);

private:
    friend class PlayWorldState;
    static std::size_t Ordered(PlayWorldState&, Record&, std::array<std::uint32_t, 64>&);
    static Core::RuntimeResult PrepareOne(PlayWorldState&, ComponentRecord&);
    static Core::RuntimeResult Invoke(PlayWorldState&, ComponentRecord&, ComponentFailureStage,
                                      float = 0);
};
}
