#include "AndroidWindow.h"

namespace JetEngine::Platform::Private {

void AndroidWindow::BindWindow(ANativeWindow* window) noexcept {
    window_ = window;
    RefreshExtent();
}

void AndroidWindow::UnbindWindow() noexcept {
    window_ = nullptr;
    width_ = 0;
    height_ = 0;
}

void AndroidWindow::RefreshExtent() noexcept {
    if (window_ == nullptr) {
        width_ = 0;
        height_ = 0;
        return;
    }
    const int32_t rawWidth = ANativeWindow_getWidth(window_);
    const int32_t rawHeight = ANativeWindow_getHeight(window_);
    width_ = rawWidth > 0 ? static_cast<std::uint32_t>(rawWidth) : 0;
    height_ = rawHeight > 0 ? static_cast<std::uint32_t>(rawHeight) : 0;
}

} // namespace JetEngine::Platform::Private
