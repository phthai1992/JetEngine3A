#include "FilamentDiagnostics.h"

#include <backend/PixelBufferDescriptor.h>
#include <filament/Fence.h>
#include <filament/Renderer.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace JetEngine::FilamentBackend::Private {
namespace {

struct ReadPixelsEnvelope final {
    std::uint8_t* pixels = nullptr;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::string outputPath;
};

std::uint32_t UpdateCrc32(std::uint32_t crc, const std::uint8_t* data,
                          std::size_t length) noexcept {
    crc ^= 0xFFFFFFFFu;
    for (std::size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320u &
                                static_cast<std::uint32_t>(-(static_cast<std::int32_t>(crc & 1u))));
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

void WriteBe32(std::vector<std::uint8_t>& dst, std::uint32_t value) {
    dst.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
    dst.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    dst.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    dst.push_back(static_cast<std::uint8_t>(value & 0xFFu));
}

void WritePngChunk(std::vector<std::uint8_t>& png, const char type[4], const std::uint8_t* data,
                   std::size_t length) {
    WriteBe32(png, static_cast<std::uint32_t>(length));
    const std::size_t typeOffset = png.size();
    png.insert(png.end(), type, type + 4);
    if (length > 0 && data != nullptr) {
        png.insert(png.end(), data, data + length);
    }
    const std::uint32_t crc = UpdateCrc32(0u, png.data() + typeOffset, 4u + length);
    WriteBe32(png, crc);
}

void WritePngRgba(const std::string& path, const std::uint8_t* rgba, std::uint32_t width,
                  std::uint32_t height) {
    if (!rgba || width == 0 || height == 0 || path.empty())
        return;

    const std::size_t rowBytes = static_cast<std::size_t>(width) * 4u;
    const std::size_t rawBytes = (1u + rowBytes) * static_cast<std::size_t>(height);

    // Build zlib stream with uncompressed (stored) DEFLATE blocks (max 65535 bytes per block).
    std::vector<std::uint8_t> zlib;
    zlib.reserve(rawBytes + (rawBytes / 65535u + 2u) * 5u + 6u);
    zlib.push_back(0x78u); // CMF: deflate, 32K window
    zlib.push_back(0x01u); // FLG: no dict, check bits

    std::vector<std::uint8_t> raw;
    raw.reserve(rawBytes);
    std::uint32_t s1 = 1u;
    std::uint32_t s2 = 0u;
    for (std::uint32_t y = 0; y < height; ++y) {
        // Filament readPixels origin (0,0) is bottom-left; flip to PNG top-down.
        const std::uint8_t* srcRow = rgba + static_cast<std::size_t>(height - 1u - y) * rowBytes;
        raw.push_back(0u); // filter type None
        s1 = (s1 + 0u) % 65521u;
        s2 = (s2 + s1) % 65521u;
        for (std::size_t x = 0; x < rowBytes; ++x) {
            const std::uint8_t b = srcRow[x];
            raw.push_back(b);
            s1 = (s1 + b) % 65521u;
            s2 = (s2 + s1) % 65521u;
        }
    }

    std::size_t offset = 0;
    while (offset < raw.size()) {
        const std::size_t chunk = (raw.size() - offset) > 65535u ? 65535u : (raw.size() - offset);
        const bool isLast = (offset + chunk) >= raw.size();
        zlib.push_back(isLast ? 0x01u : 0x00u);
        const auto len = static_cast<std::uint16_t>(chunk);
        const auto nlen = static_cast<std::uint16_t>(~len);
        zlib.push_back(static_cast<std::uint8_t>(len & 0xFFu));
        zlib.push_back(static_cast<std::uint8_t>((len >> 8) & 0xFFu));
        zlib.push_back(static_cast<std::uint8_t>(nlen & 0xFFu));
        zlib.push_back(static_cast<std::uint8_t>((nlen >> 8) & 0xFFu));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
                    raw.begin() + static_cast<std::ptrdiff_t>(offset + chunk));
        offset += chunk;
    }
    WriteBe32(zlib, (s2 << 16) | s1);

    std::vector<std::uint8_t> png;
    png.reserve(zlib.size() + 64u);
    static constexpr std::uint8_t kSignature[8] = {137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u};
    png.insert(png.end(), kSignature, kSignature + 8);

    std::vector<std::uint8_t> ihdr;
    ihdr.reserve(13u);
    WriteBe32(ihdr, width);
    WriteBe32(ihdr, height);
    ihdr.push_back(8u); // bit depth
    ihdr.push_back(6u); // color type RGBA
    ihdr.push_back(0u); // compression
    ihdr.push_back(0u); // filter
    ihdr.push_back(0u); // interlace
    WritePngChunk(png, "IHDR", ihdr.data(), ihdr.size());
    WritePngChunk(png, "IDAT", zlib.data(), zlib.size());
    WritePngChunk(png, "IEND", nullptr, 0u);

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out)
        return;
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    out.flush();
}

std::string ResolveCaptureOutputPath(const std::string& captureName) {
    const bool hasSlash =
        captureName.find('/') != std::string::npos || captureName.find('\\') != std::string::npos;
    const bool hasPngExt =
        captureName.size() >= 4u && captureName.compare(captureName.size() - 4u, 4u, ".png") == 0;
    if (hasSlash && hasPngExt) {
        return captureName;
    }
    std::string path = hasSlash ? captureName : ("Captures/" + captureName);
    if (!hasPngExt) {
        path += ".png";
    }
    return path;
}

} // namespace

FilamentDiagnostics::FilamentDiagnostics(FilamentDevice& device,
                                         FilamentResourceManager& resources) noexcept
    : device_(device), resources_(resources) {
}

Core::RuntimeResult
FilamentDiagnostics::QueryResourceStats(RenderBackend::RenderResourceStats& outStats) const {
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
    if (device_.Health() == RenderBackend::DeviceHealth::Lost) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentDiagnostics.RequestScreenshot",
                                             "Device is lost.");
    }
    if (!device_.Engine()) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "FilamentDiagnostics.RequestScreenshot",
                                             "Filament engine is not initialized.");
    }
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

bool FilamentDiagnostics::ExecutePendingCapture(std::uint32_t width, std::uint32_t height) {
    if (pendingCaptureName_.empty() || width == 0 || height == 0) {
        return false;
    }
    filament::Renderer* renderer = device_.Renderer();
    if (!renderer) {
        pendingCaptureName_.clear();
        return false;
    }

    std::string outputPath = ResolveCaptureOutputPath(pendingCaptureName_);
    if (!outputPath.empty()) {
        const std::filesystem::path parent = std::filesystem::path(outputPath).parent_path();
        if (!parent.empty()) {
            std::error_code dirErr;
            std::filesystem::create_directories(parent, dirErr);
        }
    }

    const std::size_t byteCount = static_cast<std::size_t>(width) * height * 4u;
    std::uint8_t* pixels = nullptr;
    ReadPixelsEnvelope* env = nullptr;
    try {
        pixels = new std::uint8_t[byteCount];
        env = new ReadPixelsEnvelope{pixels, width, height, std::move(outputPath)};
    } catch (...) {
        delete env;
        delete[] pixels;
        pendingCaptureName_.clear();
        return false;
    }
    pendingCaptureName_.clear();

    auto callback = +[](void*, size_t, void* user) {
        auto* envelope = static_cast<ReadPixelsEnvelope*>(user);
        if (envelope) {
            WritePngRgba(envelope->outputPath, envelope->pixels, envelope->width, envelope->height);
            delete[] envelope->pixels;
            delete envelope;
        }
    };

    filament::backend::PixelBufferDescriptor pbd(
        pixels, byteCount, filament::backend::PixelDataFormat::RGBA,
        filament::backend::PixelDataType::UBYTE, callback, env);
    renderer->readPixels(0, 0, width, height, std::move(pbd));
    return true;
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
