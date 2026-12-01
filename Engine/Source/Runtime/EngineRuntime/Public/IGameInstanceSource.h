#pragma once
#include "IGameInstance.h"

namespace JetEngine::EngineRuntime {
// Application-owned source, borrowed by Runtime for its whole lifetime. It
// outlives sessions and every supported use of any source-owned validation
// storage. Create is owner-thread-only, transfers a fresh adapter on success,
// and leaves out unchanged on failure. It owns no Runtime/World/device.
class IGameInstanceSource {
public:
    virtual ~IGameInstanceSource() = default;
    virtual Core::RuntimeResult Create(GameInstancePtr& out) = 0;
    virtual SourceResourceRequirements ResourceRequirements() const noexcept {
        return {};
    }
    // Copied tagged selection; World/eager defaults preserve existing callers.
    // Level-root opt-in uses .level and an invalid .world, not a retyped World ID.
    virtual SourceBootOptions BootOptions() const noexcept {
        return {};
    }
};
} // namespace JetEngine::EngineRuntime
