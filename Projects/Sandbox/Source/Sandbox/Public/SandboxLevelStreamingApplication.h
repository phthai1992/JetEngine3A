#pragma once
#include "IGameInstanceSource.h"
namespace JetEngine::Sandbox {
// Checked application-root transfer. Boot/catalog are immutable borrowed
// engine-owned values; catalog storage must outlive this root and its sessions.
Core::RuntimeResult
CreateSandboxLevelStreamingApplication(const EngineRuntime::SourceBootOptions&,
                                       Core::Owned<EngineRuntime::IGameInstanceSource>& out);
}
