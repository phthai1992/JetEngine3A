#pragma once

#include "IRenderDevice.h"

#include <filament/Camera.h>
#include <filament/ColorGrading.h>
#include <filament/Engine.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/SwapChain.h>
#include <filament/View.h>
#include <utils/Entity.h>

#include <cstdint>
#include <functional>

namespace JetEngine::FilamentBackend::Private {

class FilamentDevice final : public RenderBackend::IRenderDevice {
public:
    FilamentDevice(std::uint64_t deviceEpoch, bool headlessNoop) noexcept;
    ~FilamentDevice() override;

    FilamentDevice(const FilamentDevice&) = delete;
    FilamentDevice& operator=(const FilamentDevice&) = delete;

    void SetDrainCallbacks(std::function<void()> onFlushComplete,
                           std::function<void()> onBeforeShutdown) noexcept;

    // IRenderDevice
    Core::RuntimeResult Initialize() override;
    Core::RuntimeResult WaitIdle() override;
    void Shutdown() noexcept override;

    [[nodiscard]] std::uint64_t DeviceEpoch() const noexcept override {
        return deviceEpoch_;
    }
    [[nodiscard]] RenderBackend::DeviceHealth Health() const noexcept override {
        return health_;
    }

    Core::RuntimeResult AttachNativeSurface(std::uintptr_t nativeWindowHandle) override;
    void DetachNativeSurface() noexcept override;

    Core::RuntimeResult LoadRenderSurface(RenderBackend::RenderSurfaceDesc& surface) override;
    void UnloadRenderSurface(std::uint64_t surfaceGeneration) noexcept override;

    // Internal accessors for FilamentResourceManager, FilamentSceneSync, FilamentDiagnostics.
    [[nodiscard]] filament::Engine* Engine() const noexcept {
        return engine_;
    }
    [[nodiscard]] filament::Renderer* Renderer() const noexcept {
        return renderer_;
    }
    [[nodiscard]] filament::Scene* Scene() const noexcept {
        return scene_;
    }
    [[nodiscard]] filament::View* View() const noexcept {
        return view_;
    }
    [[nodiscard]] filament::Camera* Camera() const noexcept {
        return camera_;
    }
    [[nodiscard]] filament::SwapChain* SwapChain() const noexcept {
        return swapChain_;
    }
    [[nodiscard]] filament::ColorGrading* ColorGrading() const noexcept {
        return colorGrading_;
    }
    [[nodiscard]] std::uint64_t LoadedSurfaceGeneration() const noexcept {
        return loadedSurfaceGeneration_;
    }
    [[nodiscard]] bool IsHeadlessNoop() const noexcept {
        return headlessNoop_;
    }
    void MarkDeviceLost() noexcept {
        health_ = RenderBackend::DeviceHealth::Lost;
    }

private:
    std::uint64_t deviceEpoch_ = 1;
    bool headlessNoop_ = false;
    RenderBackend::DeviceHealth health_ = RenderBackend::DeviceHealth::Unknown;
    std::uintptr_t nativeWindowHandle_ = 0;
    std::uint64_t loadedSurfaceGeneration_ = 0;

    filament::Engine* engine_ = nullptr;
    filament::Renderer* renderer_ = nullptr;
    filament::Scene* scene_ = nullptr;
    filament::View* view_ = nullptr;
    utils::Entity cameraEntity_{};
    filament::Camera* camera_ = nullptr;
    filament::SwapChain* swapChain_ = nullptr;
    filament::ColorGrading* colorGrading_ = nullptr;

    std::function<void()> onFlushComplete_;
    std::function<void()> onBeforeShutdown_;
};

} // namespace JetEngine::FilamentBackend::Private
