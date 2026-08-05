#pragma once

#if defined(ANDROID) && defined(JETENGINE_DEBUG)
namespace JetEngine::ForgeBackend::Private {

void ConfigureAndroidVulkanPresentDiagnostics() noexcept;

} // namespace JetEngine::ForgeBackend::Private
#endif
