#include "PlatformLog.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

#include <cstdio>

namespace JetEngine::Platform {
namespace {

const char* LevelTag(PlatformLogLevel level) noexcept {
    switch (level) {
    case PlatformLogLevel::Info:
        return "INFO";
    case PlatformLogLevel::Warning:
        return "WARN";
    case PlatformLogLevel::Error:
        return "ERROR";
    }
    return "INFO";
}

} // namespace

void PlatformLogWrite(PlatformLogLevel level, const char* category, const char* message) noexcept {
    const char* safeCategory = (category != nullptr && *category != '\0') ? category : "Platform";
    const char* safeMessage = message != nullptr ? message : "";

    char line[1024]{};
    const int written = std::snprintf(line,
                                      sizeof(line),
                                      "[%s][%s] %s\n",
                                      LevelTag(level),
                                      safeCategory,
                                      safeMessage);
    if (written <= 0) {
        return;
    }
    // Ensure newline termination even on truncation.
    if (static_cast<std::size_t>(written) >= sizeof(line)) {
        line[sizeof(line) - 2] = '\n';
        line[sizeof(line) - 1] = '\0';
    }
    OutputDebugStringA(line);
    FILE* stream = (level == PlatformLogLevel::Error) ? stderr : stdout;
    std::fputs(line, stream);
    std::fflush(stream);
}

void PlatformLogFormat(PlatformLogLevel level,
                       const char* category,
                       const char* format,
                       ...) noexcept {
    if (format == nullptr) {
        PlatformLogWrite(level, category, "");
        return;
    }
    char body[896]{};
    va_list args;
    va_start(args, format);
    (void)std::vsnprintf(body, sizeof(body), format, args);
    va_end(args);
    PlatformLogWrite(level, category, body);
}

bool ReadPlatformDiagnosticSetting(const char* desktopEnvName,
                                   const char* androidPropertyName,
                                   char* outBuffer,
                                   std::size_t outBufferBytes) noexcept {
    (void)androidPropertyName;
    if (outBuffer == nullptr || outBufferBytes == 0) {
        return false;
    }
    outBuffer[0] = '\0';
    if (desktopEnvName == nullptr || *desktopEnvName == '\0') {
        return false;
    }
    const DWORD written = GetEnvironmentVariableA(desktopEnvName,
                                                  outBuffer,
                                                  static_cast<DWORD>(outBufferBytes));
    if (written == 0 || written >= static_cast<DWORD>(outBufferBytes)) {
        outBuffer[0] = '\0';
        return false;
    }
    return true;
}

} // namespace JetEngine::Platform
