#pragma once

#include <cstdarg>
#include <cstdint>

namespace JetEngine::Platform {

enum class PlatformLogLevel : std::uint8_t {
    Info,
    Warning,
    Error,
};

void PlatformLogWrite(PlatformLogLevel level, const char* category, const char* message) noexcept;
void PlatformLogFormat(PlatformLogLevel level, const char* category, const char* format, ...) noexcept;

} // namespace JetEngine::Platform

#define JET_PLATFORM_LOGF(level, category, format, ...) \
    ::JetEngine::Platform::PlatformLogFormat((level), (category), (format), ##__VA_ARGS__)
