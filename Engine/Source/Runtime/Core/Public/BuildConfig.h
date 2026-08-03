#pragma once

// These switches are authored by JetEngineBuild.psd1 for every target. Keep
// correctness checks in normal code; use these only for developer-only work.
#ifndef JETENGINE_ENABLE_THREAD_VALIDATION
#define JETENGINE_ENABLE_THREAD_VALIDATION 0
#endif

#ifndef JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS
#define JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS 0
#endif

#ifndef JETENGINE_ENABLE_AUTOMATION
#define JETENGINE_ENABLE_AUTOMATION 0
#endif

namespace JetEngine::BuildConfig {

inline constexpr bool ThreadValidation = JETENGINE_ENABLE_THREAD_VALIDATION != 0;
inline constexpr bool RuntimeDiagnostics = JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS != 0;
inline constexpr bool Automation = JETENGINE_ENABLE_AUTOMATION != 0;

} // namespace JetEngine::BuildConfig
