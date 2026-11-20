#include "PlatformLog.h"

#include <android/log.h>

#include <cstdio>

namespace JetEngine::Platform {
namespace {

constexpr const char* kAndroidLogTag = "JetEngine";

int ToAndroidPriority(PlatformLogLevel level) noexcept {
    switch (level) {
    case PlatformLogLevel::Info:
        return ANDROID_LOG_INFO;
    case PlatformLogLevel::Warning:
        return ANDROID_LOG_WARN;
    case PlatformLogLevel::Error:
        return ANDROID_LOG_ERROR;
    }
    return ANDROID_LOG_INFO;
}

} // namespace

void PlatformLogWrite(PlatformLogLevel level, const char* category, const char* message) noexcept {
    const char* safeCategory = (category != nullptr && *category != '\0') ? category : "Platform";
    const char* safeMessage = message != nullptr ? message : "";
    (void)__android_log_print(ToAndroidPriority(level),
                              kAndroidLogTag,
                              "[%s] %s",
                              safeCategory,
                              safeMessage);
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

} // namespace JetEngine::Platform
