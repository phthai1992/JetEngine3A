#include "TestFramework.h"
#include "FilamentRenderBackend.h"

using namespace JetEngine;

JET_TEST(
    "FilamentBackend NOOP initializes, loads/reloads surface, submits frames, and shuts down cleanly") {
    auto backend = FilamentBackend::CreateFilamentRenderBackend(42, true);
    JET_CHECK(backend != nullptr);
    JET_CHECK(backend->Device().DeviceEpoch() == 42);
    JET_CHECK(backend->Resources().DeviceEpoch() == 42);

    JET_CHECK(backend->Device().Initialize());
    JET_CHECK(backend->Device().Health() == RenderBackend::DeviceHealth::Ready);

    const auto caps = backend->Resources().Capabilities();
    JET_CHECK(caps.indexedDraws && caps.texturesRGBA8 && caps.samplers && caps.materialTemplates &&
              caps.trackedUploads);

    // Zero-extent surface rejects cleanly.
    RenderBackend::RenderSurfaceDesc zeroSurface{};
    zeroSurface.width = 0;
    zeroSurface.height = 480;
    zeroSurface.generation = 1;
    JET_CHECK(!backend->Device().LoadRenderSurface(zeroSurface));

    // Valid surface loads cleanly.
    RenderBackend::RenderSurfaceDesc surface{};
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    JET_CHECK(backend->Device().LoadRenderSurface(surface));
    JET_CHECK(surface.IsUsable());

    // Empty scene submission succeeds with monotonically increasing serials.
    RenderBackend::RenderFrameView frameView{};
    frameView.viewportWidth = 640;
    frameView.viewportHeight = 480;
    frameView.surfaceGeneration = 1;
    frameView.frameNumber = 1;
    frameView.deviceEpoch = 42;

    std::uint64_t serial1 = 0;
    const auto sub1 = backend->Submitter().SubmitScene(
        RenderBackend::RenderSceneSubmission{frameView, nullptr, 0, nullptr, 0}, serial1);
    JET_CHECK(sub1.status == RenderBackend::SubmitStatus::Submitted && sub1.result);
    JET_CHECK(serial1 == 1);

    // Wrong device epoch fails without fabricating a serial.
    frameView.deviceEpoch = 99;
    std::uint64_t badSerial = 77;
    const auto badEpoch = backend->Submitter().SubmitScene(
        RenderBackend::RenderSceneSubmission{frameView, nullptr, 0, nullptr, 0}, badSerial);
    JET_CHECK(badEpoch.status == RenderBackend::SubmitStatus::Failed &&
              badEpoch.result.Code() == Core::RuntimeResultCode::Cancelled && badSerial == 0);

    // Zero viewport skips without fabricating a serial.
    frameView.deviceEpoch = 42;
    frameView.viewportWidth = 0;
    std::uint64_t skipSerial = 88;
    const auto skipped = backend->Submitter().SubmitScene(
        RenderBackend::RenderSceneSubmission{frameView, nullptr, 0, nullptr, 0}, skipSerial);
    JET_CHECK(skipped.status == RenderBackend::SubmitStatus::Skipped && skipSerial == 0);

    // Diagnostics on NOOP.
    JET_CHECK(backend->Diagnostics().RequestScreenshot("noop.tga").Code() ==
              Core::RuntimeResultCode::Unsupported);
    JET_CHECK(backend->Diagnostics().ValidateResourceLifetime());
    JET_CHECK(backend->Diagnostics().ValidateUploads());

    // Surface unload + reload preserves device epoch and drains cleanly.
    // Failed LoadRenderSurface must preserve the currently loaded surface generation.
    RenderBackend::RenderSurfaceDesc badSurface{};
    badSurface.width = 0;
    badSurface.height = 480;
    badSurface.generation = 2;
    JET_CHECK(!backend->Device().LoadRenderSurface(badSurface));
    frameView.viewportWidth = 640;
    std::uint64_t serialAfterBadLoad = 0;
    JET_CHECK(backend->Submitter().SubmitScene(
                  RenderBackend::RenderSceneSubmission{frameView, nullptr, 0, nullptr, 0},
                  serialAfterBadLoad)
                  .status == RenderBackend::SubmitStatus::Submitted);

    backend->Device().UnloadRenderSurface(1);
    surface.generation = 2;
    JET_CHECK(backend->Device().LoadRenderSurface(surface));

    frameView.viewportWidth = 640;
    frameView.surfaceGeneration = 2;
    frameView.frameNumber = 2;
    std::uint64_t serial2 = 0;
    const auto sub2 = backend->Submitter().SubmitScene(
        RenderBackend::RenderSceneSubmission{frameView, nullptr, 0, nullptr, 0}, serial2);
    JET_CHECK(sub2.status == RenderBackend::SubmitStatus::Submitted &&
              serial2 > serialAfterBadLoad);

    JET_CHECK(backend->Device().WaitIdle());
    JET_CHECK(backend->Uploads().CompletedSubmissionSerial() >= serial2);

    backend->Device().UnloadRenderSurface(2);
    backend->Device().Shutdown();

    // RequestScreenshot after Shutdown must fail cleanly.
    JET_CHECK(!backend->Diagnostics().RequestScreenshot("after_shutdown.png"));
}
