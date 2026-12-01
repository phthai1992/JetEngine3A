#include "FilamentDevice.h"

#include <filament/ToneMapper.h>

#include <filament/Viewport.h>
#include <utils/EntityManager.h>

namespace JetEngine::FilamentBackend::Private {

FilamentDevice::FilamentDevice(std::uint64_t deviceEpoch, bool headlessNoop) noexcept
    : deviceEpoch_(deviceEpoch == 0 ? 1 : deviceEpoch), headlessNoop_(headlessNoop) {
}

FilamentDevice::~FilamentDevice() {
    Shutdown();
}

void FilamentDevice::SetDrainCallbacks(std::function<void()> onFlushComplete,
                                       std::function<void()> onBeforeShutdown) noexcept {
    onFlushComplete_ = std::move(onFlushComplete);
    onBeforeShutdown_ = std::move(onBeforeShutdown);
}

Core::RuntimeResult FilamentDevice::Initialize() {
    if (engine_) {
        return Core::RuntimeResult::Success();
    }
    const auto backend =
        headlessNoop_ ? filament::Engine::Backend::NOOP : filament::Engine::Backend::VULKAN;
    engine_ = filament::Engine::create(backend);
    if (!engine_) {
        health_ = RenderBackend::DeviceHealth::Failed;
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InitializationFailed,
                                             "FilamentDevice.Initialize",
                                             "Failed to create Filament engine.");
    }

    renderer_ = engine_->createRenderer();
    scene_ = engine_->createScene();
    view_ = engine_->createView();
    cameraEntity_ = utils::EntityManager::get().create();
    camera_ = engine_->createCamera(cameraEntity_);

    if (!renderer_ || !scene_ || !view_ || !camera_) {
        Shutdown();
        health_ = RenderBackend::DeviceHealth::Failed;
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InitializationFailed,
                                             "FilamentDevice.Initialize",
                                             "Failed to create core Filament objects.");
    }

    view_->setScene(scene_);
    view_->setCamera(camera_);
    filament::ACESToneMapper acesToneMapper;
    colorGrading_ = filament::ColorGrading::Builder().toneMapper(&acesToneMapper).build(*engine_);
    if (!colorGrading_) {
        Shutdown();
        health_ = RenderBackend::DeviceHealth::Failed;
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InitializationFailed,
                                             "FilamentDevice.Initialize",
                                             "Failed to create ACES ColorGrading.");
    }
    view_->setColorGrading(colorGrading_);
    // Deterministic unlit parity: disable Filament post-processing tone mapping/AA.
    view_->setPostProcessingEnabled(false);
    view_->setFrustumCullingEnabled(true);

    filament::Renderer::ClearOptions clearOptions{};
    clearOptions.clearColor = {0.025F, 0.045F, 0.09F, 1.0F};
    clearOptions.clear = true;
    clearOptions.discard = true;
    renderer_->setClearOptions(clearOptions);

    health_ = RenderBackend::DeviceHealth::Ready;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult FilamentDevice::WaitIdle() {
    if (health_ == RenderBackend::DeviceHealth::Lost) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentDevice.WaitIdle", "Device is lost.");
    }
    if (!engine_) {
        return Core::RuntimeResult::Success();
    }
    engine_->flushAndWait();
    if (onFlushComplete_) {
        onFlushComplete_();
    }
    return Core::RuntimeResult::Success();
}

void FilamentDevice::Shutdown() noexcept {
    if (!engine_) {
        loadedSurfaceGeneration_ = 0;
        nativeWindowHandle_ = 0;
        return;
    }

    if (health_ != RenderBackend::DeviceHealth::Lost) {
        engine_->flushAndWait();
    }

    if (onBeforeShutdown_) {
        onBeforeShutdown_();
    }
    if (onFlushComplete_) {
        onFlushComplete_();
    }

    if (view_) {
        view_->setColorGrading(nullptr);
    }
    if (colorGrading_) {
        engine_->destroy(colorGrading_);
        colorGrading_ = nullptr;
    }

    if (swapChain_) {
        engine_->destroy(swapChain_);
        swapChain_ = nullptr;
    }
    loadedSurfaceGeneration_ = 0;

    if (view_) {
        view_->setScene(nullptr);
        view_->setCamera(nullptr);
        engine_->destroy(view_);
        view_ = nullptr;
    }
    if (scene_) {
        engine_->destroy(scene_);
        scene_ = nullptr;
    }
    if (camera_) {
        engine_->destroyCameraComponent(cameraEntity_);
        camera_ = nullptr;
    }
    if (!cameraEntity_.isNull()) {
        utils::EntityManager::get().destroy(cameraEntity_);
        cameraEntity_ = {};
    }
    if (renderer_) {
        engine_->destroy(renderer_);
        renderer_ = nullptr;
    }

    filament::Engine::destroy(&engine_);
    engine_ = nullptr;
    nativeWindowHandle_ = 0;
}

Core::RuntimeResult FilamentDevice::AttachNativeSurface(std::uintptr_t nativeWindowHandle) {
    if (!headlessNoop_ && nativeWindowHandle == 0) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidArgument,
                                             "FilamentDevice.AttachNativeSurface",
                                             "Native window handle must be non-zero for Vulkan.");
    }
    nativeWindowHandle_ = nativeWindowHandle;
    return Core::RuntimeResult::Success();
}

void FilamentDevice::DetachNativeSurface() noexcept {
    nativeWindowHandle_ = 0;
}

Core::RuntimeResult FilamentDevice::LoadRenderSurface(RenderBackend::RenderSurfaceDesc& surface) {
    if (health_ == RenderBackend::DeviceHealth::Lost) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::GraphicsFailure,
                                             "FilamentDevice.LoadRenderSurface", "Device is lost.");
    }
    if (!engine_ || !view_) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::InvalidTransition,
                                             "FilamentDevice.LoadRenderSurface",
                                             "Device is not initialized.");
    }
    if (!surface.HasDrawableExtent() || surface.generation == 0) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::SurfaceUnavailable,
                                             "FilamentDevice.LoadRenderSurface",
                                             "Surface extent or generation is invalid.");
    }

    if (!headlessNoop_ && nativeWindowHandle_ == 0) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::SurfaceUnavailable,
                                             "FilamentDevice.LoadRenderSurface",
                                             "No native window surface attached.");
    }

    if (swapChain_) {
        engine_->flushAndWait();
        if (onFlushComplete_) {
            onFlushComplete_();
        }
        engine_->destroy(swapChain_);
        swapChain_ = nullptr;
        loadedSurfaceGeneration_ = 0;
    }

    if (headlessNoop_) {
        swapChain_ = engine_->createSwapChain(surface.width, surface.height);
    } else {
        swapChain_ = engine_->createSwapChain(reinterpret_cast<void*>(nativeWindowHandle_));
    }

    if (!swapChain_) {
        return RenderBackend::BackendFailure(Core::RuntimeResultCode::SurfaceUnavailable,
                                             "FilamentDevice.LoadRenderSurface",
                                             "Filament failed to create swapchain.");
    }

    view_->setViewport(filament::Viewport{0, 0, surface.width, surface.height});
    surface.colorFormat = RenderBackend::SurfaceFormat::R8G8B8A8Unorm;
    surface.imageCount = 2;
    loadedSurfaceGeneration_ = surface.generation;
    return Core::RuntimeResult::Success();
}

void FilamentDevice::UnloadRenderSurface(std::uint64_t surfaceGeneration) noexcept {
    if (!engine_ || surfaceGeneration != loadedSurfaceGeneration_) {
        return;
    }
    if (health_ != RenderBackend::DeviceHealth::Lost) {
        engine_->flushAndWait();
    }
    if (onFlushComplete_) {
        onFlushComplete_();
    }
    if (swapChain_) {
        engine_->destroy(swapChain_);
        swapChain_ = nullptr;
    }
    loadedSurfaceGeneration_ = 0;
}

} // namespace JetEngine::FilamentBackend::Private

#if defined(_WIN32) && defined(_DEBUG)
#include <backend/DriverEnums.h>
#include <utils/CString.h>
namespace filament::matdbg {
using MaterialKey = uint32_t;
enum class DbgShaderModel { MOBILE = 1, DESKTOP = 2, MATINFO = 10 };
class DebugServer {
public:
    DebugServer(backend::Backend, backend::ShaderLanguage, DbgShaderModel, int);
    ~DebugServer();
    MaterialKey addMaterial(const utils::CString&, const void*, size_t, void*);
    void removeMaterial(MaterialKey);
};
DebugServer::DebugServer(backend::Backend, backend::ShaderLanguage, DbgShaderModel, int) {
}
DebugServer::~DebugServer() {
}
MaterialKey DebugServer::addMaterial(const utils::CString&, const void*, size_t, void*) {
    return 0;
}
void DebugServer::removeMaterial(MaterialKey) {
}
} // namespace filament::matdbg
#endif
