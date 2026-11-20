#pragma once

#include "ApplicationLaunchDesc.h"

#include <cstdint>
#include <string>

namespace JetEngine::Platform {

/// OS-neutral window configuration passed to platform application factories.
struct PlatformWindowDesc final {
    std::string title{"JetEngine"};
    std::uint32_t clientWidth{1280};
    std::uint32_t clientHeight{720};
    bool resizable{true};
    bool startFullscreen{false};

    [[nodiscard]] constexpr bool HasUsableClientArea() const noexcept {
        return clientWidth > 0 && clientHeight > 0;
    }

    [[nodiscard]] bool IsUsable() const noexcept {
        return !title.empty() && HasUsableClientArea();
    }

    [[nodiscard]] static PlatformWindowDesc FromLaunchDesc(
        const Application::ApplicationLaunchDesc& launchDesc) {
        PlatformWindowDesc desc{};
        desc.title = launchDesc.windowTitle;
        desc.clientWidth = launchDesc.clientWidth;
        desc.clientHeight = launchDesc.clientHeight;
        desc.resizable = launchDesc.resizable;
        desc.startFullscreen = launchDesc.startFullscreen;
        return desc;
    }
};

} // namespace JetEngine::Platform
