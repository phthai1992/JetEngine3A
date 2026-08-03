#pragma once

#include <cstdint>
#include <string>

namespace JetEngine::Application {

/// Engine-owned launch settings copied from the private application host.
///
/// This descriptor owns all of its data and contains no native window or
/// foundation object. The application main thread creates it before runtime
/// initialization and may pass copies across module boundaries. Consumers must
/// treat the accepted descriptor as immutable for the lifetime of that runtime
/// session.
struct ApplicationLaunchDesc final {
    std::string windowTitle{"JetEngine"};
    std::uint32_t clientWidth{1280};
    std::uint32_t clientHeight{720};
    bool resizable{true};
    bool startFullscreen{false};

    [[nodiscard]] constexpr bool HasUsableClientArea() const noexcept
    {
        return clientWidth > 0 && clientHeight > 0;
    }

    /// A launch needs a non-empty title and a drawable initial client area.
    [[nodiscard]] bool IsUsable() const noexcept
    {
        return !windowTitle.empty() && HasUsableClientArea();
    }
};

} // namespace JetEngine::Application
