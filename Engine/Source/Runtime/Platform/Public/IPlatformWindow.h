#pragma once

#include <cstdint>

namespace JetEngine::Platform {

/// Abstract presentation-window view exposed by Platform backends.
/// NativeWindowHandle() returns an opaque non-owning scalar (0 when unbound).
class IPlatformWindow {
public:
    virtual ~IPlatformWindow() = default;

    [[nodiscard]] virtual std::uintptr_t NativeWindowHandle() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t ClientWidth() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t ClientHeight() const noexcept = 0;
    [[nodiscard]] virtual bool IsFocused() const noexcept = 0;
    [[nodiscard]] virtual bool IsMinimized() const noexcept = 0;
    [[nodiscard]] virtual bool HasDrawableExtent() const noexcept = 0;
};

} // namespace JetEngine::Platform
