#include "TestFramework.h"

#include "ForgeSurfaceBindingState.h"

#include <cstdint>
#include <thread>

namespace {

using namespace JetEngine;
using ForgeBackend::Private::ForgeSurfaceBindingPhase;
using ForgeBackend::Private::ForgeSurfaceBindingState;

JET_TEST("Forge surface binding rejects invalid transitions without mutation") {
    ForgeSurfaceBindingState state;

    const auto zero = state.Bind(0, true);
    JET_CHECK(!zero);
    JET_CHECK(zero.Code() == Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::Unbound);
    JET_CHECK(state.WindowValue() == 0);

    const auto unboundLoad = state.PrepareSurfaceLoad();
    JET_CHECK(!unboundLoad);
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::Unbound);

    JET_CHECK(state.Bind(0x1234, true));
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::Bound);
    JET_CHECK(state.WindowValue() == 0x1234);

    const auto doubleBind = state.Bind(0x5678, true);
    JET_CHECK(!doubleBind);
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::Bound);
    JET_CHECK(state.WindowValue() == 0x1234);

    JET_CHECK(state.PrepareSurfaceLoad());
    JET_CHECK(state.CommitSurfaceLoad());
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::SurfaceLoaded);

    const auto clearLoaded = state.Clear();
    JET_CHECK(!clearLoaded);
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::SurfaceLoaded);
    JET_CHECK(state.WindowValue() == 0x1234);

    JET_CHECK(state.CommitSurfaceUnload());
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::Bound);
    JET_CHECK(state.Clear());
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::Unbound);
    JET_CHECK(state.WindowValue() == 0);
    JET_CHECK(state.Clear());
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::Unbound);
}

JET_TEST("Forge surface binding validates initialization and owner thread") {
    ForgeSurfaceBindingState state;

    const auto beforeInitialize = state.Bind(0x1234, false);
    JET_CHECK(!beforeInitialize);
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::Unbound);

#if JETENGINE_ENABLE_THREAD_VALIDATION
    Core::RuntimeResult wrongThread = Core::RuntimeResult::Success();
    std::thread worker([&state, &wrongThread]() { wrongThread = state.Bind(0x1234, true); });
    worker.join();
    JET_CHECK(!wrongThread);
    JET_CHECK(wrongThread.Code() == Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(state.Phase() == ForgeSurfaceBindingPhase::Unbound);
    JET_CHECK(state.WindowValue() == 0);
#endif
}

} // namespace
