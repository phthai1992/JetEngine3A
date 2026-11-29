#include "FilamentDiagnostics.h"

#include <backend/PixelBufferDescriptor.h>
#include <filament/Fence.h>
#include <filament/Renderer.h>

#include <array>
#include <cstdint>
#include <fstream>
#include <string>

namespace JetEngine::FilamentBackend::Private {
namespace {

struct ReadPixelsEnvelope final {
    std::uint8_t* pixels = nullptr;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::string outputPath;
};

void WriteTgaRgba(const std::string& path, const std::uint8_t* rgba, std::uint32_t width,
                  std::uint32_t height) {
    if (!rgba || width == 0 || height == 0 || path.empty()) return;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return;
    std::array<std::uint8_t, 18> header{};
    header[2] = 2; // uncompressed true-color
    header[12] = static_cast<std::uint8_t>(width & 0xFFu);
    header[13] = static_cast<std::uint8_t>((width >> 8) & 0xFFu);
    header[14] = static_cast<std::uint8_t>(height & 0xFFu);
    header[15] = static_cast<std::uint8_t>((height >> 8) & 0xFFu);
    header[16] = 32; // 32 bpp BGRA
    header[17] = 8;  // 8-bit alpha
    out.write(reinterpret_cast<const char*>(header.data()), header.size());
    const std::size_t pixelCount = static_cast<std::size_t>(width) * height;
    for (std::size_t i = 0; i < pixelCount; ++i) {
        const std::uint8_t bgra[4] = {rgba[i * 4 + 2], rgba[i * 4 + 1], rgba[i * 4 + 0],
                                      rgba[i * 4 + 3]};
        out.write(reinterpret_cast<const char*>(bgra), 4);
    }
}

} // namespace

FilamentDiagnostics::FilamentDiagnostics(FilamentDevice& device,
                                         FilamentResourceManager& resources) noexcept
    : device_(device), resources_(resources) {}

Core::RuntimeResult FilamentDiagnostics::QueryResourceStats(
    RenderBackend::RenderResourceStats& outStats) const {
    resources_.FillResourceStats(outStats);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult FilamentDiagnostics::RequestScreenshot(const char* captureName) {
#if defined(JETENGINE_ENABLE_AUTOMATION) && !JETENGINE_ENABLE_AUTOMATION
    (void)captureName;
    return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                         "FilamentDiagnostics.RequestScreenshot",
                                         "Automation screenshot capture is disabled.");
#else
    if (device_.IsHeadlessNoop()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::Unsupported,
                                             "FilamentDiagnostics.RequestScreenshot",
                                             "Screenshot capture is unsupported on Backend::NOOP.");
    }
    if (!captureName || !captureName[0]) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "FilamentDiagnostics.RequestScreenshot",
                                             "Capture name must be non-empty.");
    }
    pendingCaptureName_ = captureName;
    return Core::RuntimeResult::Success();
#endif
}

void FilamentDiagnostics::ExecutePendingCapture(std::uint32_t width, std::uint32_t height) {
    if (pendingCaptureName_.empty() || width == 0 || height == 0) {
        return;
    }
    filament::Renderer* renderer = device_.Renderer();
    if (!renderer) {
        pendingCaptureName_.clear();
        return;
    }

    const std::size_t byteCount = static_cast<std::size_t>(width) * height * 4u;
    std::uint8_t* pixels = nullptr;
    ReadPixelsEnvelope* env = nullptr;
    try {
        pixels = new std::uint8_t[byteCount];
        env = new ReadPixelsEnvelope{pixels, width, height, pendingCaptureName_};
    } catch (...) {
        delete env;
        delete[] pixels;
        pendingCaptureName_.clear();
        return;
    }
    pendingCaptureName_.clear();

    auto callback = +[](void*, size_t, void* user) {
        auto* envelope = static_cast<ReadPixelsEnvelope*>(user);
        if (envelope) {
            WriteTgaRgba(envelope->outputPath, envelope->pixels, envelope->width,
                         envelope->height);
            delete[] envelope->pixels;
            delete envelope;
        }
    };

    filament::backend::PixelBufferDescriptor pbd(
        pixels, byteCount, filament::backend::PixelDataFormat::RGBA,
        filament::backend::PixelDataType::UBYTE, callback, env);
    renderer->readPixels(0, 0, width, height, std::move(pbd));
}

Core::RuntimeResult FilamentDiagnostics::ValidateResourceLifetime() {
    if (!device_.Engine()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "FilamentDiagnostics.ValidateResourceLifetime",
                                             "Filament engine is not initialized.");
    }
    resources_.PollFences();
    RenderBackend::RenderResourceStats stats{};
    resources_.FillResourceStats(stats);
    if (stats.retiringBytes > stats.allocatedBytes) {
        return RenderBackend::BackendFailure(
            Core::RuntimeResultCode::GraphicsFailure,
            "FilamentDiagnostics.ValidateResourceLifetime",
            "Budget invariant violated: retiringBytes exceeds allocatedBytes.");
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult FilamentDiagnostics::ValidateUploads() {
    if (!device_.Engine()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "FilamentDiagnostics.ValidateUploads",
                                             "Filament engine is not initialized.");
    }
    RenderBackend::RenderResourceStats stats{};
    resources_.FillResourceStats(stats);
    if (stats.allocatedBytes > stats.reservedBytes) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::CapacityExceeded,
                                             "FilamentDiagnostics.ValidateUploads",
                                             "Allocated GPU bytes exceed reserved pool budget.");
    }
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::FilamentBackend::Private
