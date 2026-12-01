#pragma once
#include "WorldTypeRegistry.h"
#include "Host/PlayApplication.h"
namespace JetEngine::SceneFramework {
// Catalog is an immutable application-root borrow and must outlive the source
// and every session. Codec descriptors are copied; their functions/ClassInfo
// have process lifetime. Failed/null providers preserve out. Owner thread.
Core::RuntimeResult
CreateLevelStreamingApplication(GameFramework::PlayGameFactory, const GameFramework::PlayLimits&,
                                const Asset::ProjectContentDesc&, EngineRuntime::SourceBootOptions,
                                const WorldTypeCodec*, std::size_t,
                                Core::Owned<EngineRuntime::IGameInstanceSource>& out);
Core::RuntimeResult
CreateLevelStreamingApplication(GameFramework::PlayGameFactory, const GameFramework::PlayLimits&,
                                const Asset::ProjectContentDesc&, EngineRuntime::SourceBootOptions,
                                const WorldTypeCodec*, std::size_t, const ComponentTypeCodec*,
                                std::size_t, Core::Owned<EngineRuntime::IGameInstanceSource>& out);
}
