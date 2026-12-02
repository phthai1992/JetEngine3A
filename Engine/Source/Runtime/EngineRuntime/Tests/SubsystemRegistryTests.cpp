#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "InputSnapshot.h"
#include "NullRenderBackend.h"
#include "SubsystemRegistry.h"
#include "TestFramework.h"
#include "World.h"

#include <memory>
#include <string>
#include <vector>

using namespace JetEngine;

namespace {

struct SubsystemTrace final {
    std::vector<std::string> events;
    int worldOpened = 0;
    int worldClosing = 0;
    int tickPhases = 0;
    int renderPhases = 0;
    EngineRuntime::SubsystemSlotId observedSlot = EngineRuntime::kInvalidSubsystemSlot;
    const char* observedNameFromGame = nullptr;
};

class RecordingSubsystem final : public EngineRuntime::IEngineSubsystem {
public:
    RecordingSubsystem(const char* name, EngineRuntime::FramePhaseMask mask, SubsystemTrace* trace,
                       bool failInit = false)
        : name_(name), mask_(mask), trace_(trace), failInit_(failInit) {
    }

    const char* Name() const noexcept override {
        return name_;
    }

    EngineRuntime::FramePhaseMask PhaseMask() const noexcept override {
        return mask_;
    }

    Core::RuntimeResult Initialize(const EngineRuntime::SubsystemInitContext&) override {
        if (trace_) {
            trace_->events.push_back(std::string("init:") + name_);
        }
        if (failInit_) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InitializationFailed,
                                                "Test.Subsystem.Init", "Injected init failure.",
                                                Core::RuntimeResultSeverity::Recoverable);
        }
        return Core::RuntimeResult::Success();
    }

    void Shutdown() noexcept override {
        if (trace_) {
            trace_->events.push_back(std::string("shutdown:") + name_);
        }
    }

    void OnWorldOpened(World::World&) noexcept override {
        if (trace_) {
            ++trace_->worldOpened;
            trace_->events.push_back(std::string("world_open:") + name_);
        }
    }

    void OnWorldClosing(World::World&) noexcept override {
        if (trace_) {
            ++trace_->worldClosing;
            trace_->events.push_back(std::string("world_close:") + name_);
        }
    }

    Core::RuntimeResult OnPhase(EngineRuntime::FramePhase phase,
                                EngineRuntime::SubsystemFrameContext&) override {
        if (trace_) {
            if (phase == EngineRuntime::FramePhase::Tick) {
                ++trace_->tickPhases;
            }
            if (phase == EngineRuntime::FramePhase::Render) {
                ++trace_->renderPhases;
            }
            trace_->events.push_back(std::string("phase:") + name_ + ":" +
                                     EngineRuntime::FramePhaseName(phase));
        }
        return Core::RuntimeResult::Success();
    }

    int Tag() const noexcept {
        return 42;
    }

private:
    const char* name_;
    EngineRuntime::FramePhaseMask mask_;
    SubsystemTrace* trace_;
    bool failInit_;
};

SubsystemTrace* gSubsystemTrace = nullptr;

class SubsystemObservingGame final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& ctx) override {
        if (gSubsystemTrace &&
            gSubsystemTrace->observedSlot != EngineRuntime::kInvalidSubsystemSlot) {
            auto* sub = ctx.Subsystem<RecordingSubsystem>(gSubsystemTrace->observedSlot);
            auto* byName = ctx.FindSubsystem<RecordingSubsystem>("Physics");
            if (sub != nullptr && sub->Tag() == 42 && (byName == nullptr || byName == sub)) {
                gSubsystemTrace->observedNameFromGame = sub->Name();
            }
        }
        return Core::RuntimeResult::Success();
    }

    World::WorldDesc StartupWorld() const override {
        World::WorldDesc desc;
        desc.name = "SubsystemTestWorld";
        return desc;
    }

    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&,
                                       Asset::AssetAccess) override {
        return Core::RuntimeResult::Success();
    }

    EngineRuntime::GameCleanupResult OnShutdown() override {
        if (gSubsystemTrace) {
            gSubsystemTrace->events.push_back("game:shutdown");
        }
        return {};
    }
};

EngineRuntime::GameInstancePtr CreateSubsystemObservingGame() {
    return std::make_unique<SubsystemObservingGame>();
}

} // namespace

JET_TEST("SubsystemRegistry enforces fixed capacity, O(1) slot lookup, and null rejection") {
    EngineRuntime::SubsystemRegistry registry;
    EngineRuntime::SubsystemSlotId slot = 999;

    auto nullRes = registry.Register(nullptr, &slot);
    JET_CHECK(!nullRes);
    JET_CHECK(nullRes.Code() == Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(slot == EngineRuntime::kInvalidSubsystemSlot);
    JET_CHECK(registry.Count() == 0);

    for (std::uint32_t i = 0; i < EngineRuntime::kMaxEngineSubsystems; ++i) {
        EngineRuntime::SubsystemSlotId assigned = EngineRuntime::kInvalidSubsystemSlot;
        auto res = registry.Register(
            std::make_unique<RecordingSubsystem>("Sub", EngineRuntime::kFramePhaseMaskNone, nullptr),
            &assigned);
        JET_CHECK(res);
        JET_CHECK(assigned == i);
        auto* fetched = registry.Get<RecordingSubsystem>(assigned);
        JET_CHECK(fetched != nullptr);
        JET_CHECK(fetched->Tag() == 42);
    }

    JET_CHECK(registry.Count() == EngineRuntime::kMaxEngineSubsystems);
    JET_CHECK(registry.Get<RecordingSubsystem>(EngineRuntime::kMaxEngineSubsystems) == nullptr);
    JET_CHECK(registry.Get<RecordingSubsystem>(EngineRuntime::kInvalidSubsystemSlot) == nullptr);

    EngineRuntime::SubsystemSlotId overflowSlot = 0;
    auto overflow = registry.Register(
        std::make_unique<RecordingSubsystem>("Overflow", EngineRuntime::kFramePhaseMaskNone,
                                             nullptr),
        &overflowSlot);
    JET_CHECK(!overflow);
    JET_CHECK(overflow.Code() == Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(overflowSlot == EngineRuntime::kInvalidSubsystemSlot);
}

JET_TEST("SubsystemRegistry rolls back initialized subsystems in reverse order on init failure") {
    SubsystemTrace trace;
    auto registry = std::make_unique<EngineRuntime::SubsystemRegistry>();
    JET_CHECK(registry->Register(
        std::make_unique<RecordingSubsystem>("Alpha", EngineRuntime::kFramePhaseMaskNone, &trace)));
    JET_CHECK(registry->Register(
        std::make_unique<RecordingSubsystem>("Beta", EngineRuntime::kFramePhaseMaskNone, &trace)));
    JET_CHECK(registry->Register(std::make_unique<RecordingSubsystem>(
        "GammaFail", EngineRuntime::kFramePhaseMaskNone, &trace, /*failInit=*/true)));
    JET_CHECK(registry->Register(
        std::make_unique<RecordingSubsystem>("Delta", EngineRuntime::kFramePhaseMaskNone, &trace)));

    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntimeConfig config{};
    config.renderBackend = &graphics;
    config.gameFactory = CreateSubsystemObservingGame;
    config.sessionGeneration = 1;
    config.subsystems = std::move(registry);

    EngineRuntime::EngineRuntime runtime(std::move(config));
    auto initResult = runtime.Initialize(Application::ApplicationLaunchDesc{});
    JET_CHECK(!initResult);
    JET_CHECK(initResult.Code() == Core::RuntimeResultCode::InitializationFailed);

    // Expected exact sequence: init:Alpha, init:Beta, init:GammaFail, shutdown:Beta, shutdown:Alpha
    JET_CHECK(trace.events.size() == 5);
    JET_CHECK(trace.events[0] == "init:Alpha");
    JET_CHECK(trace.events[1] == "init:Beta");
    JET_CHECK(trace.events[2] == "init:GammaFail");
    JET_CHECK(trace.events[3] == "shutdown:Beta");
    JET_CHECK(trace.events[4] == "shutdown:Alpha");
    JET_CHECK(runtime.FinalizeShutdown());
}

JET_TEST("SubsystemRegistry filters PhaseMask, exposes GameInstanceContext::Subsystem<T>, and shuts down in reverse order") {
    SubsystemTrace trace;
    gSubsystemTrace = &trace;

    auto registry = std::make_unique<EngineRuntime::SubsystemRegistry>();
    EngineRuntime::SubsystemSlotId physicsSlot = EngineRuntime::kInvalidSubsystemSlot;
    EngineRuntime::SubsystemSlotId audioSlot = EngineRuntime::kInvalidSubsystemSlot;

    JET_CHECK(registry->Register(
        std::make_unique<RecordingSubsystem>(
            "Physics", EngineRuntime::FramePhaseBit(EngineRuntime::FramePhase::Tick), &trace),
        &physicsSlot));
    JET_CHECK(registry->Register(
        std::make_unique<RecordingSubsystem>(
            "Audio", EngineRuntime::FramePhaseBit(EngineRuntime::FramePhase::EndFrame), &trace),
        &audioSlot));

    trace.observedSlot = physicsSlot;

    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntimeConfig config{};
    config.renderBackend = &graphics;
    config.gameFactory = CreateSubsystemObservingGame;
    config.sessionGeneration = 77;
    config.subsystems = std::move(registry);

    EngineRuntime::EngineRuntime runtime(std::move(config));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(trace.observedNameFromGame != nullptr);
    JET_CHECK(std::string(trace.observedNameFromGame) == "Physics");
    JET_CHECK(trace.worldOpened == 2);

    Application::InputSnapshot input{};
    JET_CHECK(runtime.Tick(0.016, input));
    JET_CHECK(trace.tickPhases == 1);
    JET_CHECK(trace.renderPhases == 0);

    // Verify Audio was NOT invoked during Tick (only Physics has FramePhase::Tick in PhaseMask)
    bool audioSawTick = false;
    bool physicsSawTick = false;
    for (const auto& ev : trace.events) {
        if (ev == "phase:Audio:Tick") {
            audioSawTick = true;
        }
        if (ev == "phase:Physics:Tick") {
            physicsSawTick = true;
        }
    }
    JET_CHECK(physicsSawTick);
    JET_CHECK(!audioSawTick);

    JET_CHECK(runtime.BeginShutdown());
    JET_CHECK(runtime.FinalizeShutdown());

    // Verify OnWorldClosing fired on shutdown for both subsystems in reverse order,
    // followed by Game::OnShutdown, followed by Subsystem::Shutdown in reverse order.
    JET_CHECK(trace.worldClosing == 2);
    std::size_t audioCloseIdx = trace.events.size();
    std::size_t physicsCloseIdx = trace.events.size();
    std::size_t gameShutdownIdx = trace.events.size();
    std::size_t audioShutdownIdx = trace.events.size();
    std::size_t physicsShutdownIdx = trace.events.size();
    for (std::size_t i = 0; i < trace.events.size(); ++i) {
        if (trace.events[i] == "world_close:Audio") {
            audioCloseIdx = i;
        }
        if (trace.events[i] == "world_close:Physics") {
            physicsCloseIdx = i;
        }
        if (trace.events[i] == "game:shutdown") {
            gameShutdownIdx = i;
        }
        if (trace.events[i] == "shutdown:Audio") {
            audioShutdownIdx = i;
        }
        if (trace.events[i] == "shutdown:Physics") {
            physicsShutdownIdx = i;
        }
    }
    JET_CHECK(audioCloseIdx < physicsCloseIdx);
    JET_CHECK(physicsCloseIdx < gameShutdownIdx);
    JET_CHECK(gameShutdownIdx < audioShutdownIdx);
    JET_CHECK(audioShutdownIdx < physicsShutdownIdx);
    JET_CHECK(physicsShutdownIdx < trace.events.size());
    gSubsystemTrace = nullptr;
}

JET_TEST("SubsystemRegistry FindSlot lookup, post-init guards, and shared-phase dispatch order") {
    SubsystemTrace trace;
    auto registry = std::make_unique<EngineRuntime::SubsystemRegistry>();
    EngineRuntime::SubsystemSlotId firstSlot = EngineRuntime::kInvalidSubsystemSlot;
    EngineRuntime::SubsystemSlotId secondSlot = EngineRuntime::kInvalidSubsystemSlot;

    const auto tickMask = EngineRuntime::FramePhaseBit(EngineRuntime::FramePhase::Tick);
    JET_CHECK(registry->Register(
        std::make_unique<RecordingSubsystem>("FirstTick", tickMask, &trace), &firstSlot));
    JET_CHECK(registry->Register(
        std::make_unique<RecordingSubsystem>("SecondTick", tickMask, &trace), &secondSlot));

    JET_CHECK(registry->FindSlot("FirstTick") == firstSlot);
    JET_CHECK(registry->FindSlot("SecondTick") == secondSlot);
    JET_CHECK(registry->FindSlot("Missing") == EngineRuntime::kInvalidSubsystemSlot);
    JET_CHECK(registry->FindSlot("") == EngineRuntime::kInvalidSubsystemSlot);
    JET_CHECK(registry->Find<RecordingSubsystem>("SecondTick") ==
              registry->Get<RecordingSubsystem>(secondSlot));

    // Safe no-op shutdown when uninitialized.
    registry->ShutdownAllReverse();
    JET_CHECK(!registry->IsInitialized());

    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntimeConfig config{};
    config.renderBackend = &graphics;
    config.gameFactory = CreateSubsystemObservingGame;
    config.sessionGeneration = 88;
    config.subsystems = std::move(registry);

    EngineRuntime::EngineRuntime runtime(std::move(config));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));

    // Post-init Register and double InitializeAll are rejected on an initialized registry.
    EngineRuntime::SubsystemRegistry standalone;
    JET_CHECK(standalone.Register(std::make_unique<RecordingSubsystem>("Solo", tickMask, &trace)));
    const EngineRuntime::SubsystemInitContext initCtx{88, runtime, standalone};
    JET_CHECK(standalone.InitializeAll(initCtx));
    auto doubleInit = standalone.InitializeAll(initCtx);
    JET_CHECK(!doubleInit);
    JET_CHECK(doubleInit.Code() == Core::RuntimeResultCode::InvalidTransition);
    auto lateReg = standalone.Register(
        std::make_unique<RecordingSubsystem>("Late", tickMask, &trace));
    JET_CHECK(!lateReg);
    JET_CHECK(lateReg.Code() == Core::RuntimeResultCode::InvalidTransition);
    standalone.ShutdownAllReverse();

    Application::InputSnapshot input{};
    JET_CHECK(runtime.Tick(0.016, input));

    std::size_t firstTickIdx = trace.events.size();
    std::size_t secondTickIdx = trace.events.size();
    for (std::size_t i = 0; i < trace.events.size(); ++i) {
        if (trace.events[i] == "phase:FirstTick:Tick") {
            firstTickIdx = i;
        }
        if (trace.events[i] == "phase:SecondTick:Tick") {
            secondTickIdx = i;
        }
    }
    JET_CHECK(firstTickIdx < secondTickIdx);
    JET_CHECK(secondTickIdx < trace.events.size());

    JET_CHECK(runtime.FinalizeShutdown());
}
