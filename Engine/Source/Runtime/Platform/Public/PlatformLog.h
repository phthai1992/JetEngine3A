#pragma once

#include <cstdarg>
#include <cstddef>
#include <cstdint>

namespace JetEngine::Platform {

enum class PlatformLogLevel : std::uint8_t {
    Info,
    Warning,
    Error,
};

void PlatformLogWrite(PlatformLogLevel level, const char* category, const char* message) noexcept;
void PlatformLogFormat(PlatformLogLevel level, const char* category, const char* format,
                       ...) noexcept;

/// Reads an opt-in diagnostic setting from the host environment (Windows env var)
/// or system property (Android __system_property_get) into outBuffer (NUL-terminated).
/// Returns true if a non-empty value was read.
[[nodiscard]] bool ReadPlatformDiagnosticSetting(const char* desktopEnvName,
                                                 const char* androidPropertyName, char* outBuffer,
                                                 std::size_t outBufferBytes) noexcept;

} // namespace JetEngine::Platform

#define JET_PLATFORM_LOGF(level, category, format, ...)                                            \
    ::JetEngine::Platform::PlatformLogFormat((level), (category), (format), ##__VA_ARGS__)
