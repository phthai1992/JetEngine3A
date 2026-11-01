// Headless suite for the session's per-frame input commitment.
//
// The documented promise -- "immutable for the frame" -- was until now a
// comment on a struct the host passed by reference. These cases make it a
// property of the code: the session copies the sample at FramePhase::Input,
// every reader in that frame is given the copy, and nothing the caller does to
// its own value afterwards is observable (FR-008, FR-009, contract C10-C12,
// C15).
//
// No device, no window, no graphics: a stub device and a recording game
// instance are the whole rig (spec FR-027, SC-008).
#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "ICommandList.h"
#include "IGameInstance.h"
#include "InputSnapshot.h"
#include "World.h"

#include <cstdint>
#include <memory>


namespace {

using namespace JetEngine;
using Application::InputButton;
using Application::InputSnapshot;
using Application::ToInputButtonMask;

// What the game observed, and where. Two vantage points in two different frame
// phases: OnTick runs in FramePhase::Tick and CurrentViewpoint in
// FramePhase::Extract, which is what makes the two-reader case a real test of
// the commitment rather than of one call's argument.
struct InputProbe final {
    // Read from the update context -- the seat every game already has.
    InputSnapshot fromUpdateContext{};
    // Read through the session accessor during the same update.
    InputSnapshot fromSessionDuringUpdate{};
    // Read through the session accessor during the viewpoint question.
    InputSnapshot fromSessionDuringViewpoint{};
    int updates = 0;
    int viewpointQuestions = 0;
    bool failNextWorldOpen = false;
};

InputProbe& Probe() {
    static InputProbe probe;
    return probe;
}

[[nodiscard]] bool SameInput(const InputSnapshot& left, const InputSnapshot& right) {
    return left.sampleSequence == right.sampleSequence && left.down == right.down &&
           left.pressed == right.pressed && left.released == right.released &&
           left.pointerX == right.pointerX && left.pointerY == right.pointerY &&
           left.pointerDeltaX == right.pointerDeltaX && left.pointerDeltaY == right.pointerDeltaY &&
           left.scrollDelta == right.scrollDelta;
}

[[nodiscard]] bool IsDefaultInput(const InputSnapshot& sample) {
    return SameInput(sample, InputSnapshot{});
}

// A distinctive sample: every field non-default, so a test that passes because
// two zeroed structs happen to match is impossible.
[[nodiscard]] InputSnapshot DistinctiveInput(std::uint64_t sequence) {
    InputSnapshot sample{};
    sample.sampleSequence = sequence;
    sample.down = ToInputButtonMask(InputButton::W) | ToInputButtonMask(InputButton::MouseLeft);
    sample.pressed = ToInputButtonMask(InputButton::MouseLeft);
    sample.released = ToInputButtonMask(InputButton::Escape);
    sample.pointerX = 321.5F;
    sample.pointerY = 147.25F;
    sample.pointerDeltaX = -8.5F;
    sample.pointerDeltaY = 3.75F;
    sample.scrollDelta = -1.0F;
    return sample;
}

class RecordingGameInstance final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& context) override {
        // Borrowed for the play session's whole life, which is exactly the
        // window in which this game asks the session anything.
        engine_ = &context.engine;
        return Core::RuntimeResult::Success();
    }

    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "InputCommit";
        return desc;
    }

    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&) override {
        if (Probe().failNextWorldOpen) {
            Probe().failNextWorldOpen = false;
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "OnWorldOpening", "Scripted world-open failure.");
        }
        return Core::RuntimeResult::Success();
    }

    void OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess closeAccess) noexcept override {}

    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& context) override {
        Probe().fromUpdateContext = context.input;
        if (engine_ != nullptr) {
            Probe().fromSessionDuringUpdate = EngineRuntime::SessionInput(*engine_);
        }
        ++Probe().updates;
        return Core::RuntimeResult::Success();
    }

    EngineRuntime::ViewpointDesc CurrentViewpoint() const override {
        if (engine_ != nullptr) {
            Probe().fromSessionDuringViewpoint = EngineRuntime::SessionInput(*engine_);
        }
        ++Probe().viewpointQuestions;
        return {};
    }

    void OnShutdown() noexcept override {}

private:
    // Borrowed, never owned; valid for the play session's whole life.
    EngineRuntime::EngineRuntime* engine_ = nullptr;
};

EngineRuntime::GameInstancePtr CreateRecordingGameInstance() {
    return std::make_unique<RecordingGameInstance>();
}

class NoopCommandList final : public GraphicsRHI::ICommandList {
public:
    void SetRenderTarget(GraphicsRHI::RenderTargetHandle) override {}
    void ClearRenderTarget(GraphicsRHI::RenderTargetHandle, const GraphicsRHI::Color&,
                           GraphicsRHI::RenderTargetHandle) override {}
    void BindGraphicsPipeline(GraphicsRHI::PipelineHandle) override {}
    void BindVertexBuffer(GraphicsRHI::BufferHandle, std::uint32_t, std::uint64_t) override {}
    void BindConstantBuffer(GraphicsRHI::BufferHandle) override {}
    void Draw(std::uint32_t, std::uint32_t, std::uint32_t) override {}
};

class ReadyGraphics final : public GraphicsRHI::IGraphicsDevice {
public:
    Core::RuntimeResult Initialize() override { return Core::RuntimeResult::Success(); }
    Core::RuntimeResult WaitIdle() override { return Core::RuntimeResult::Success(); }
    void Shutdown() noexcept override {}
    Core::RuntimeResult LoadRenderSurface(GraphicsRHI::RenderSurfaceDesc& surface) override {
        surface.colorFormat = GraphicsRHI::GraphicsFormat::R8G8B8A8Unorm;
        surface.imageCount = 2;
        activeSurfaceGeneration = surface.generation;
        return Core::RuntimeResult::Success();
    }
    void UnloadRenderSurface(std::uint64_t) noexcept override { activeSurfaceGeneration = 0; }
    Core::RuntimeResult CreateBuffer(const GraphicsRHI::BufferDesc&, const void*, std::size_t,
                                     GraphicsRHI::BufferHandle& outBuffer) override {
        outBuffer = GraphicsRHI::BufferHandle{1, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyBuffer(GraphicsRHI::BufferHandle) noexcept override {}
    Core::RuntimeResult UpdateBuffer(GraphicsRHI::BufferHandle, const void*,
                                     std::size_t) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult CreateGraphicsPipeline(const GraphicsRHI::GraphicsPipelineDesc&,
                                               GraphicsRHI::PipelineHandle& outPipeline) override {
        outPipeline = GraphicsRHI::PipelineHandle{1, 1};
        return Core::RuntimeResult::Success();
    }
    void DestroyGraphicsPipeline(GraphicsRHI::PipelineHandle) noexcept override {}
    GraphicsRHI::FrameAcquireResult AcquireFrame(std::uint64_t frameNumber,
                                                 GraphicsRHI::FrameContext& outFrame) override {
        outFrame = {activeSurfaceGeneration, frameNumber, &commandList,
                    GraphicsRHI::RenderTargetHandle{1, 1}};
        return {GraphicsRHI::FrameAcquireStatus::Ready, Core::RuntimeResult::Success()};
    }
    Core::RuntimeResult SubmitFrame(GraphicsRHI::FrameContext& frame) override {
        frame.Invalidate();
        return Core::RuntimeResult::Success();
    }
    void DiscardFrame(GraphicsRHI::FrameContext& frame) noexcept override { frame.Invalidate(); }

    NoopCommandList commandList;
    std::uint64_t activeSurfaceGeneration = 0;
};

GraphicsRHI::RenderSurfaceDesc Surface(std::uint64_t generation) {
    return {640, 480, GraphicsRHI::GraphicsFormat::Unknown, 0, generation};
}

} // namespace

// ---------------------------------------------------------------------------
// T033 -- the game observes what the tick supplied
// ---------------------------------------------------------------------------

JET_TEST("A game observes, during its update, exactly the values supplied to the tick") {
    Probe() = InputProbe{};
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateRecordingGameInstance, 1);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    const InputSnapshot supplied = DistinctiveInput(41);
    JET_CHECK(runtime.Tick(1.0 / 60.0, supplied));

    JET_CHECK(Probe().updates == 1);
    JET_CHECK(SameInput(Probe().fromUpdateContext, supplied));
    // Field for field, not merely "some fields": a commitment that dropped the
    // scroll direction or a delta would still pass a mask-only comparison.
    JET_CHECK(Probe().fromUpdateContext.sampleSequence == 41);
    JET_CHECK(Probe().fromUpdateContext.pointerDeltaX == -8.5F);
    JET_CHECK(Probe().fromUpdateContext.scrollDelta == -1.0F);

    JET_CHECK(runtime.FinalizeShutdown());
}

// ---------------------------------------------------------------------------
// T034 -- two readers in two phases see the same values (FR-009, SC-003, C10)
// ---------------------------------------------------------------------------

JET_TEST("Two readers in two different phases of one frame observe identical input") {
    Probe() = InputProbe{};
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateRecordingGameInstance, 2);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, Surface(1)));

    // The caller's own value, which it is entitled to reuse and overwrite.
    InputSnapshot producerValue = DistinctiveInput(7);
    JET_CHECK(runtime.Tick(1.0 / 60.0, producerValue));

    // What the producer does to its own copy after the commitment must not be
    // observable by any reader in this frame. This is the half that a
    // reference into the caller's storage would fail -- and the reason the
    // engine copies rather than borrows.
    producerValue = InputSnapshot{};
    producerValue.sampleSequence = 999;
    producerValue.down = ToInputButtonMask(InputButton::Escape);

    JET_CHECK(runtime.RenderFrame());

    JET_CHECK(Probe().updates == 1);
    JET_CHECK(Probe().viewpointQuestions == 1);
    const InputSnapshot expected = DistinctiveInput(7);
    JET_CHECK(SameInput(Probe().fromUpdateContext, expected));
    JET_CHECK(SameInput(Probe().fromSessionDuringUpdate, expected));
    JET_CHECK(SameInput(Probe().fromSessionDuringViewpoint, expected));
    // And the three agree with each other, which is SC-003 stated directly.
    JET_CHECK(SameInput(Probe().fromUpdateContext, Probe().fromSessionDuringViewpoint));
    JET_CHECK(SameInput(Probe().fromSessionDuringUpdate, Probe().fromSessionDuringViewpoint));

    JET_CHECK(runtime.FinalizeShutdown());
}

// ---------------------------------------------------------------------------
// T035 -- defined before the first tick (contract C12)
// ---------------------------------------------------------------------------

JET_TEST("A session that has never ticked reports the default snapshot, never garbage") {
    Probe() = InputProbe{};
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateRecordingGameInstance, 3);

    // Before Initialize, and therefore before anything could have committed.
    JET_CHECK(IsDefaultInput(runtime.CurrentInput()));

    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    // After Initialize -- which opens the startup world and runs a world
    // transition -- and still before the first Tick.
    const InputSnapshot beforeFirstTick = runtime.CurrentInput();
    JET_CHECK(beforeFirstTick.sampleSequence == 0);
    JET_CHECK(beforeFirstTick.down == 0);
    JET_CHECK(beforeFirstTick.pressed == 0);
    JET_CHECK(beforeFirstTick.released == 0);
    JET_CHECK(beforeFirstTick.pointerX == 0.0F);
    JET_CHECK(beforeFirstTick.pointerY == 0.0F);
    JET_CHECK(beforeFirstTick.pointerDeltaX == 0.0F);
    JET_CHECK(beforeFirstTick.pointerDeltaY == 0.0F);
    JET_CHECK(beforeFirstTick.scrollDelta == 0.0F);
    JET_CHECK(IsDefaultInput(EngineRuntime::SessionInput(runtime)));

    JET_CHECK(runtime.FinalizeShutdown());
}

// ---------------------------------------------------------------------------
// T036 -- input exists whether or not a World does (FR-011, contract C12)
// ---------------------------------------------------------------------------

JET_TEST("Input is delivered and readable during a frame in which no World is playing") {
    Probe() = InputProbe{};
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateRecordingGameInstance, 4);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    // A scripted world-open failure leaves the session running with no world:
    // the transition protocol closed the old one before the new one failed.
    Probe().failNextWorldOpen = true;
    World::WorldDesc next;
    next.name = "FailsToOpen";
    JET_CHECK(runtime.RequestOpenWorld(next));
    JET_CHECK(!runtime.Tick(1.0 / 60.0, DistinctiveInput(1)));
    JET_CHECK(runtime.CurrentWorld() == nullptr);
    // The transition failed after the Input phase had already run, so the
    // sample is committed even on the frame that failed -- input does not
    // depend on a world existing, in either direction.
    JET_CHECK(SameInput(runtime.CurrentInput(), DistinctiveInput(1)));

    // Now an ordinary frame with no world at all. The game update still runs.
    Probe().updates = 0;
    const InputSnapshot worldless = DistinctiveInput(2);
    JET_CHECK(runtime.Tick(1.0 / 60.0, worldless));
    JET_CHECK(runtime.CurrentWorld() == nullptr);
    JET_CHECK(Probe().updates == 1);
    JET_CHECK(SameInput(Probe().fromUpdateContext, worldless));
    JET_CHECK(SameInput(Probe().fromSessionDuringUpdate, worldless));
    JET_CHECK(SameInput(runtime.CurrentInput(), worldless));

    JET_CHECK(runtime.FinalizeShutdown());
}

// ---------------------------------------------------------------------------
// T036a -- a repeated sample is not a new one (FR-010, contract C15)
// ---------------------------------------------------------------------------

JET_TEST("Ticking twice with the same sample presents it unchanged and never as newer") {
    Probe() = InputProbe{};
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateRecordingGameInstance, 5);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    // The frame the producer did not refresh: the host publishes no new
    // sample, so the session is handed the same one again.
    const InputSnapshot repeated = DistinctiveInput(12);
    JET_CHECK(runtime.Tick(1.0 / 60.0, repeated));
    const InputSnapshot first = Probe().fromUpdateContext;
    JET_CHECK(runtime.Tick(1.0 / 60.0, repeated));
    const InputSnapshot second = Probe().fromUpdateContext;

    JET_CHECK(Probe().updates == 2);
    // Both frames observe the value, unchanged.
    JET_CHECK(SameInput(first, repeated));
    JET_CHECK(SameInput(second, repeated));
    // And nothing presents the repeat as newer than it is: the sequence is the
    // producer's, and the engine neither invents nor advances one. A reader
    // distinguishes new from repeated by that number alone and is never
    // required to compare values to find out.
    JET_CHECK(second.sampleSequence == first.sampleSequence);
    JET_CHECK(second.sampleSequence == 12);
    JET_CHECK(runtime.CurrentInput().sampleSequence == 12);

    // A genuinely newer sample is distinguishable by the same number.
    JET_CHECK(runtime.Tick(1.0 / 60.0, DistinctiveInput(13)));
    JET_CHECK(Probe().fromUpdateContext.sampleSequence == 13);

    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Ordered events and contacts are committed by value even while simulation is paused") {
    Probe() = InputProbe{};
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateRecordingGameInstance, 300);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    runtime.SetPaused(true);
    InputSnapshot supplied{}; supplied.sampleSequence = 21; supplied.inputEpoch = 4;
    supplied.contactCount = 1; supplied.contacts[0].id = {4, 7}; supplied.contacts[0].x = 30;
    supplied.events.count = 1; supplied.events.values[0].kind = Application::InputEventKind::ContactDown;
    supplied.events.values[0].contact = {4, 7}; supplied.events.values[0].x = 30;
    JET_CHECK(runtime.Tick(0.1, supplied));
    supplied.contacts[0].x = 999; supplied.events.values[0].x = 999;
    JET_CHECK(runtime.CurrentInput().events.count == 1);
    JET_CHECK(runtime.CurrentInput().events.values[0].x == 30);
    JET_CHECK(Probe().fromUpdateContext.contacts[0].x == 30);
    JET_CHECK(Probe().fromSessionDuringUpdate.events.values[0].contact == (Application::InputContactId{4, 7}));
    JET_CHECK(Probe().updates == 1);
    auto stale = supplied; stale.inputEpoch = 3;
    const auto rejected = runtime.Tick(0.1, stale);
    JET_CHECK(!rejected && rejected.Code() == Core::RuntimeResultCode::InvalidTransition);
    JET_CHECK(runtime.CurrentInput().inputEpoch == 4 && Probe().updates == 1);
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("Input batch count violations reject a tick before commitment or game delivery") {
    Probe() = InputProbe{};
    ReadyGraphics graphics;
    EngineRuntime::EngineRuntime runtime(graphics, &CreateRecordingGameInstance, 301);
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    InputSnapshot accepted{}; accepted.sampleSequence = 9;
    JET_CHECK(runtime.Tick(0.01, accepted));
    auto bad = accepted; bad.sampleSequence = 10; bad.events.count = Application::kInputEventCapacity + 1;
    auto result = runtime.Tick(0.01, bad);
    JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(runtime.CurrentInput().sampleSequence == 9 && Probe().updates == 1);
    bad.events.count = 0; bad.contactCount = Application::kInputContactCapacity + 1;
    result = runtime.Tick(0.01, bad);
    JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(runtime.CurrentInput().sampleSequence == 9 && Probe().updates == 1);
    JET_CHECK(runtime.FinalizeShutdown());
}
