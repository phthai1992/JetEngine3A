#include "HeadlessHost.h"

namespace JetEngine::Tests {

HeadlessHost::HeadlessHost(EngineRuntime::GameInstanceFactory factory,
                           EngineRuntime::RuntimeSessionGeneration sessionGeneration,
                           EngineRuntime::RuntimeFailureInjection failureInjection)
    : runtime_(graphics_, factory, sessionGeneration, failureInjection) {}

Core::RuntimeResult HeadlessHost::Initialize(const Application::ApplicationLaunchDesc& launch) {
    return runtime_.Initialize(launch);
}

Core::RuntimeResult HeadlessHost::Tick(double realDeltaSeconds,
                                       const Application::InputSnapshot& input) {
    return runtime_.Tick(realDeltaSeconds, input);
}

Core::RuntimeResult HeadlessHost::Shutdown() { return runtime_.FinalizeShutdown(); }

} // namespace JetEngine::Tests
