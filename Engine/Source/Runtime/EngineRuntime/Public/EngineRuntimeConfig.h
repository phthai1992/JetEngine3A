#pragma once

#include "IGameInstance.h"
#include "IGameInstanceSource.h"
#include "ProjectContent.h"
#include "RuntimeFailure.h"
#include "RuntimeLifecycleTypes.h"
#include "SubsystemRegistry.h"

#include <cstdint>
#include <memory>

namespace JetEngine::RenderBackend {
class IRenderBackend;
} // namespace JetEngine::RenderBackend

namespace JetEngine::Asset {
class IAssetByteSource;
} // namespace JetEngine::Asset

namespace JetEngine::EngineRuntime {

// Single immutable session configuration descriptor for EngineRuntime (ADR-0036).
// Exactly one of `gameFactory` or `gameSource` must be provided.
struct EngineRuntimeConfig final {
    RenderBackend::IRenderBackend* renderBackend = nullptr;
    GameInstanceFactory gameFactory = nullptr;
    IGameInstanceSource* gameSource = nullptr;
    RuntimeSessionGeneration sessionGeneration = 0;
    RuntimeFailureInjection failureInjection{};
    Asset::IAssetByteSource* assetBytes = nullptr;
    const Asset::ProjectContentDesc* startupContent = nullptr;
    Asset::ProjectContentLimits contentLimits{};
    IGameDiagnosticSink* diagnosticObserver = nullptr;
    std::uint32_t preparationWorkers = 0;
    std::unique_ptr<SubsystemRegistry> subsystems{};
};

} // namespace JetEngine::EngineRuntime
