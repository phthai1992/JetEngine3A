// Headless suite for the sample game's viewpoint steering.
//
// Two things are measured here and nowhere else: that input reaches a real
// consumer and changes something observable (FR-024), and that a frame with no
// input performs **no world write at all**, so every gate features 005 through
// 007 established keeps its meaning (FR-026, SC-005, research R11).
#include "TestFramework.h"

#include "ApplicationLaunchDesc.h"
#include "EngineRuntime.h"
#include "FrameTime.h"
#include "HeadlessHost.h"
#include "InputSnapshot.h"
#include "NullRenderBackend.h"
#include "SandboxGameInstance.h"
#include "World.h"

#include <cmath>
#include <cstdint>
#include <memory>

#include <type_traits>
namespace {
template <typename GameArg>
JetEngine::EngineRuntime::EngineRuntimeConfig MakeTestRuntimeConfig(
    JetEngine::RenderBackend::IRenderBackend& backend, GameArg&& game,
    JetEngine::EngineRuntime::RuntimeSessionGeneration generation,
    JetEngine::EngineRuntime::RuntimeFailureInjection failureInjection = JetEngine::EngineRuntime::RuntimeFailureInjection{},
    JetEngine::Asset::IAssetByteSource* bytes = nullptr,
    const JetEngine::Asset::ProjectContentDesc* content = nullptr,
    JetEngine::Asset::ProjectContentLimits contentLimits = {},
    JetEngine::EngineRuntime::IGameDiagnosticSink* observer = nullptr,
    std::uint32_t preparationWorkers = 0) {
    JetEngine::EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &backend;
    if constexpr (std::is_base_of_v<JetEngine::EngineRuntime::IGameInstanceSource,
                                    std::remove_cv_t<std::remove_reference_t<GameArg>>>) {
        cfg.gameSource = &game;
    } else {
        cfg.gameFactory = game;
    }
    cfg.sessionGeneration = generation;
    cfg.failureInjection = failureInjection;
    cfg.assetBytes = bytes;
    cfg.startupContent = content;
    cfg.contentLimits = contentLimits;
    cfg.diagnosticObserver = observer;
    cfg.preparationWorkers = preparationWorkers;
    return cfg;
}
} // namespace
namespace {

using namespace JetEngine;
using Application::InputButton;
using Application::InputSnapshot;
using Application::ToInputButtonMask;

EngineRuntime::GameInstancePtr NoopGameFactory() {
    return nullptr;
}

// The instance the session is currently driving. A factory hands its product
// to the engine, so a test that needs to ask the running game a question keeps
// a non-owning pointer to it -- the same shape HeadlessSessionTests uses.
Sandbox::SandboxGameInstance* gLiveSandbox = nullptr;

EngineRuntime::GameInstancePtr CreateTrackedSandbox() {
    auto instance = std::make_unique<Sandbox::SandboxGameInstance>();
    gLiveSandbox = instance.get();
    return instance;
}

constexpr double kFixedStep = 1.0 / 60.0;

// The math value types' element accessors return a SIMD scalar wrapper, not a
// float: `Mat4::getElem` yields a FloatInVec and `Vec3::getX` yields the same.
// Comparing two of those compares lane-wise through an operator that is not
// the ordinary float `==`, and passing one through varargs is undefined. Every
// read in this file goes through here, so a comparison is always a comparison
// of two floats. The upstream wrapper type is deliberately never named.
template <typename Scalar> float Value(const Scalar& scalar) {
    return static_cast<float>(scalar);
}

// A snapshot holding exactly the named buttons.
InputSnapshot Holding(Application::InputButtonMask down) {
    InputSnapshot input{};
    input.down = down;
    return input;
}

// One frame's game update, driven directly against a World the test owns.
// Deliberately not through EngineRuntime for most cases: these are about what
// the game does with a sample, and a session would add a graphics device and a
// frame schedule none of them are measuring. The same-frame case below does
// drive a real session, because that one is about the schedule.
Core::RuntimeResult TickGame(Sandbox::SandboxGameInstance& sandbox, World::World& world,
                             const InputSnapshot& input, std::uint64_t tickIndex = 0) {
    Application::FrameTime time{};
    time.realDeltaSeconds = kFixedStep;
    time.deltaSeconds = kFixedStep;
    time.tickIndex = tickIndex;
    time.frameIndex = tickIndex;
    return sandbox.OnTick(EngineRuntime::GameUpdateContext{time, input, &world, nullptr});
}

bool NearlyEqual(float lhs, float rhs, float epsilon = 1e-5F) {
    return std::fabs(lhs - rhs) <= epsilon;
}

// Exact, field for field. Not an epsilon comparison: the property under test
// is that nothing was written, so "close enough" would pass for a write that
// happened to land nearby.
bool SameTransform(const Math::Transform& lhs, const Math::Transform& rhs) {
    return Value(lhs.translation.x) == Value(rhs.translation.x) &&
           Value(lhs.translation.y) == Value(rhs.translation.y) &&
           Value(lhs.translation.z) == Value(rhs.translation.z) &&
           Value(lhs.rotation.x) == Value(rhs.rotation.x) &&
           Value(lhs.rotation.y) == Value(rhs.rotation.y) &&
           Value(lhs.rotation.z) == Value(rhs.rotation.z) &&
           Value(lhs.rotation.w) == Value(rhs.rotation.w) &&
           Value(lhs.scale.x) == Value(rhs.scale.x) && Value(lhs.scale.y) == Value(rhs.scale.y) &&
           Value(lhs.scale.z) == Value(rhs.scale.z);
}

bool SameMatrix(const Math::Mat4& lhs, const Math::Mat4& rhs) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            if (Value(lhs.Elem(column, row)) != Value(rhs.Elem(column, row))) {
                return false;
            }
        }
    }
    return true;
}

// The translation column of a world placement.
float WorldZ(const Math::Mat4& matrix) {
    return Value(matrix.Elem(3, 2));
}

// Opens a World the way the engine does, so the viewpoint entity exists.
struct SteeringFixture final {
    Tests::NullRenderBackend graphics;
    EngineRuntime::EngineRuntime engineForContext;
    Sandbox::SandboxGameInstance sandbox;
    World::World world;

    SteeringFixture()
        : engineForContext(MakeTestRuntimeConfig(graphics, &NoopGameFactory, 0)),
          world(World::WorldId{1}, 1) {
        (void)sandbox.OnInit(EngineRuntime::GameInstanceContext{1, engineForContext});
        (void)sandbox.OnWorldOpening(world, sandbox.StartupWorld(), {});
        world.UpdateTransforms();
    }

    [[nodiscard]] World::EntityId Viewpoint() const {
        return sandbox.CurrentViewpoint().entity;
    }

    [[nodiscard]] Math::Transform ViewpointLocal() const {
        Math::Transform local = Math::Transform::Identity();
        (void)world.GetLocalTransform(Viewpoint(), local);
        return local;
    }

    [[nodiscard]] Math::Mat4 WorldMatrixOf(World::EntityId id) const {
        Math::Mat4 matrix = Math::Mat4::Identity();
        (void)world.GetWorldMatrix(id, matrix);
        return matrix;
    }
};

// ---------------------------------------------------------------------------
// T016 -- input reaches the game and changes the viewpoint (FR-024)
// ---------------------------------------------------------------------------

JET_TEST("A movement button accumulates into the viewpoint and moves its transform") {
    SteeringFixture fixture;
    JET_CHECK(fixture.Viewpoint().IsValid());
    const Math::Transform before = fixture.ViewpointLocal();
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 0);

    JET_CHECK(TickGame(fixture.sandbox, fixture.world, Holding(ToInputButtonMask(InputButton::W))));

    // The viewpoint starts unrotated and the engine's view convention is
    // right-handed with -Z forward, so "forward" is -Z and nothing else moved.
    JET_CHECK(fixture.sandbox.ViewPositionZ() < 0.0F);
    JET_CHECK(NearlyEqual(fixture.sandbox.ViewPositionX(), 0.0F));
    JET_CHECK(NearlyEqual(fixture.sandbox.ViewPositionY(), 0.0F));
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 1);

    const Math::Transform after = fixture.ViewpointLocal();
    JET_CHECK(!SameTransform(before, after));
    JET_CHECK(NearlyEqual(Value(after.translation.z), fixture.sandbox.ViewPositionZ()));

    // Holding it for a second frame keeps moving in the same direction.
    JET_CHECK(
        TickGame(fixture.sandbox, fixture.world, Holding(ToInputButtonMask(InputButton::W)), 1));
    JET_CHECK(Value(fixture.ViewpointLocal().translation.z) < Value(after.translation.z));
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 2);
}

JET_TEST("Opposed movement buttons and opposed look keys cancel without a write") {
    // The no-write property is about the accumulated change being zero, not
    // about the snapshot being empty: W and S together are input, and they
    // still perform no write.
    SteeringFixture fixture;
    const Math::Transform before = fixture.ViewpointLocal();

    JET_CHECK(TickGame(
        fixture.sandbox, fixture.world,
        Holding(ToInputButtonMask(InputButton::W) | ToInputButtonMask(InputButton::S) |
                ToInputButtonMask(InputButton::Left) | ToInputButtonMask(InputButton::Right))));

    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 0);
    JET_CHECK(SameTransform(before, fixture.ViewpointLocal()));
}

JET_TEST("Look keys turn the view and pitch is clamped short of inverting") {
    SteeringFixture fixture;

    JET_CHECK(
        TickGame(fixture.sandbox, fixture.world, Holding(ToInputButtonMask(InputButton::Right))));
    JET_CHECK(fixture.sandbox.ViewYawRadians() > 0.0F);
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 1);

    JET_CHECK(
        TickGame(fixture.sandbox, fixture.world, Holding(ToInputButtonMask(InputButton::Left)), 1));
    JET_CHECK(NearlyEqual(fixture.sandbox.ViewYawRadians(), 0.0F));

    // Drive pitch hard against its limit for far longer than it could take, in
    // both directions, and confirm the viewpoint never reaches a quarter turn.
    for (std::uint64_t frame = 0; frame < 600; ++frame) {
        JET_CHECK(TickGame(fixture.sandbox, fixture.world,
                           Holding(ToInputButtonMask(InputButton::Up)), frame + 2));
    }
    const float pitchUp = fixture.sandbox.ViewPitchRadians();
    JET_CHECK(pitchUp > 0.0F);
    JET_CHECK(pitchUp < 1.5708F);

    for (std::uint64_t frame = 0; frame < 1200; ++frame) {
        JET_CHECK(TickGame(fixture.sandbox, fixture.world,
                           Holding(ToInputButtonMask(InputButton::Down)), frame + 602));
    }
    const float pitchDown = fixture.sandbox.ViewPitchRadians();
    JET_CHECK(pitchDown < 0.0F);
    JET_CHECK(pitchDown > -1.5708F);
}

JET_TEST("Look keys held against a saturated pitch perform no world write") {
    // The clamp turns a requested turn into no turn at all, and the no-write
    // rule is about the change that actually happened rather than the one that
    // was asked for. Holding Up against the limit must be as quiet as holding
    // nothing: a write that lands on the placement already there still dirties
    // the entity's subtree and re-enters the settle path, which is the machinery
    // features 005 through 007 gate on (FR-026, SC-005, research R11).
    SteeringFixture fixture;

    for (std::uint64_t frame = 0; frame < 600; ++frame) {
        JET_CHECK(TickGame(fixture.sandbox, fixture.world,
                           Holding(ToInputButtonMask(InputButton::Up)), frame));
    }
    const float saturated = fixture.sandbox.ViewPitchRadians();
    const std::uint64_t writesAtSaturation = fixture.sandbox.ViewpointWriteCount();
    const Math::Transform before = fixture.ViewpointLocal();

    for (std::uint64_t frame = 0; frame < 20; ++frame) {
        JET_CHECK(TickGame(fixture.sandbox, fixture.world,
                           Holding(ToInputButtonMask(InputButton::Up)), frame + 600));
    }
    JET_CHECK(fixture.sandbox.ViewPitchRadians() == saturated);
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == writesAtSaturation);
    JET_CHECK(SameTransform(before, fixture.ViewpointLocal()));

    // A turn that still has somewhere to go is unaffected: the quiet case must
    // not be bought by making the control stop responding.
    JET_CHECK(TickGame(fixture.sandbox, fixture.world,
                       Holding(ToInputButtonMask(InputButton::Down)), 620));
    JET_CHECK(fixture.sandbox.ViewPitchRadians() < saturated);
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == writesAtSaturation + 1);

    // And a move still writes while pitch is pinned, because the placement
    // genuinely changes.
    for (std::uint64_t frame = 0; frame < 600; ++frame) {
        JET_CHECK(TickGame(fixture.sandbox, fixture.world,
                           Holding(ToInputButtonMask(InputButton::Up)), frame + 621));
    }
    const std::uint64_t writesBeforeMove = fixture.sandbox.ViewpointWriteCount();
    JET_CHECK(TickGame(
        fixture.sandbox, fixture.world,
        Holding(ToInputButtonMask(InputButton::Up) | ToInputButtonMask(InputButton::W)), 1221));
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == writesBeforeMove + 1);
}

JET_TEST("Pitching up points the view upward, and forward follows it") {
    // Pins the pitch sign. Without this the clamp test above would pass just
    // as happily with the view pointing at the floor.
    SteeringFixture fixture;

    for (std::uint64_t frame = 0; frame < 20; ++frame) {
        JET_CHECK(TickGame(fixture.sandbox, fixture.world,
                           Holding(ToInputButtonMask(InputButton::Up)), frame));
    }
    JET_CHECK(fixture.sandbox.ViewPitchRadians() > 0.0F);

    JET_CHECK(
        TickGame(fixture.sandbox, fixture.world, Holding(ToInputButtonMask(InputButton::W)), 20));
    // Walking forward while looking up gains height and moves along -Z.
    JET_CHECK(fixture.sandbox.ViewPositionY() > 0.0F);
    JET_CHECK(fixture.sandbox.ViewPositionZ() < 0.0F);
}

JET_TEST("A pointer drag turns the view while the primary button is held") {
    SteeringFixture fixture;

    // The pointer moving with nothing held changes nothing at all.
    InputSnapshot hover{};
    hover.pointerDeltaX = 40.0F;
    hover.pointerDeltaY = -25.0F;
    JET_CHECK(TickGame(fixture.sandbox, fixture.world, hover));
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 0);
    JET_CHECK(NearlyEqual(fixture.sandbox.ViewYawRadians(), 0.0F));

    // The same movement with the primary button held turns the view: right,
    // and up, because surface y increases downward.
    InputSnapshot drag = hover;
    drag.down = ToInputButtonMask(InputButton::MouseLeft);
    JET_CHECK(TickGame(fixture.sandbox, fixture.world, drag, 1));
    JET_CHECK(fixture.sandbox.ViewYawRadians() > 0.0F);
    JET_CHECK(fixture.sandbox.ViewPitchRadians() > 0.0F);
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 1);
}

JET_TEST("Movement follows where the view is pointing") {
    // The one property that would break silently if the placement's rotation
    // and the movement basis ever disagreed about a sign.
    SteeringFixture fixture;

    InputSnapshot turn{};
    turn.down = ToInputButtonMask(InputButton::MouseLeft);
    turn.pointerDeltaX = 10.0F;
    std::uint64_t frame = 0;
    while (fixture.sandbox.ViewYawRadians() < 1.5707F && frame < 4096) {
        JET_CHECK(TickGame(fixture.sandbox, fixture.world, turn, frame));
        ++frame;
    }
    JET_CHECK(fixture.sandbox.ViewYawRadians() >= 1.5707F);
    JET_CHECK(fixture.sandbox.ViewYawRadians() < 1.6F);

    const float startZ = fixture.sandbox.ViewPositionZ();
    JET_CHECK(TickGame(fixture.sandbox, fixture.world, Holding(ToInputButtonMask(InputButton::W)),
                       frame));

    // Facing very nearly +X after a quarter turn to the right, so forward is
    // +X and Z barely changes.
    JET_CHECK(fixture.sandbox.ViewPositionX() > 0.0F);
    JET_CHECK(NearlyEqual(fixture.sandbox.ViewPositionZ(), startZ, 1e-3F));
}

// ---------------------------------------------------------------------------
// T016 -- the case that carries US6 (FR-026, SC-005, research R11)
// ---------------------------------------------------------------------------

JET_TEST("A zero snapshot performs no world write at all") {
    SteeringFixture fixture;
    const Math::Transform beforeLocal = fixture.ViewpointLocal();
    const Math::Mat4 beforeWorld = fixture.WorldMatrixOf(fixture.Viewpoint());

    for (std::uint64_t frame = 0; frame < 120; ++frame) {
        JET_CHECK(TickGame(fixture.sandbox, fixture.world, InputSnapshot{}, frame));
    }

    // Not "the transform ends up unchanged" -- that is the weaker property. A
    // write would dirty the entity's subtree and re-enter the settle path,
    // which is precisely the machinery four features' gates measure. The
    // requirement is that no write happened.
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 0);
    JET_CHECK(fixture.sandbox.ViewYawRadians() == 0.0F);
    JET_CHECK(fixture.sandbox.ViewPitchRadians() == 0.0F);
    JET_CHECK(fixture.sandbox.ViewPositionX() == 0.0F);
    JET_CHECK(fixture.sandbox.ViewPositionY() == 0.0F);
    JET_CHECK(fixture.sandbox.ViewPositionZ() == 0.0F);

    JET_CHECK(SameTransform(beforeLocal, fixture.ViewpointLocal()));

    // The cached world placement is untouched, and a settle pass leaves it
    // untouched too: the dirty flag was never set, so there is nothing to
    // recompute.
    fixture.world.UpdateTransforms();
    JET_CHECK(SameMatrix(beforeWorld, fixture.WorldMatrixOf(fixture.Viewpoint())));
}

JET_TEST("A zero snapshot leaves the marker and drawable placements exactly as authored") {
    // The two payloads the integration gates compare field for field are built
    // from these, so a steering change that disturbed them would fail SC-005
    // on a machine nobody is touching.
    SteeringFixture fixture;
    const World::EntityId marker = fixture.sandbox.MarkerEntity();
    JET_CHECK(marker.IsValid());
    const Math::Mat4 markerBefore = fixture.WorldMatrixOf(marker);

    for (std::uint64_t frame = 0; frame < 60; ++frame) {
        JET_CHECK(TickGame(fixture.sandbox, fixture.world, InputSnapshot{}, frame));
    }
    fixture.world.UpdateTransforms();

    JET_CHECK(SameMatrix(markerBefore, fixture.WorldMatrixOf(marker)));
}

// ---------------------------------------------------------------------------
// T024a -- the same-frame latency case (SC-007)
// ---------------------------------------------------------------------------

JET_TEST("A tick carrying input yields a moved viewpoint in that same frame") {
    // SC-007 in its measurable form. The engine settles transforms during the
    // DeferredRelease phase -- after the game update and before Extract -- so
    // the world placement the frame is drawn from already carries the input
    // that arrived with that same tick. A visual check cannot establish that;
    // this can.
    gLiveSandbox = nullptr;
    Tests::HeadlessHost host(&CreateTrackedSandbox, 1);
    JET_CHECK(host.Initialize(Application::ApplicationLaunchDesc{}));
    JET_CHECK(gLiveSandbox != nullptr);
    JET_CHECK(host.LoadRenderSurface(
        Application::ReloadReason::InitialLoad,
        RenderBackend::RenderSurfaceDesc{1280, 720, RenderBackend::SurfaceFormat::Unknown, 0, 1}));

    // A quiet frame first, so the baseline is a settled World -- and so the
    // no-input path is exercised inside a real session, not only in isolation.
    JET_CHECK(host.Tick(kFixedStep, InputSnapshot{}));
    JET_CHECK(gLiveSandbox->ViewpointWriteCount() == 0);

    World::World* world = host.Runtime().CurrentWorld();
    JET_CHECK(world != nullptr);
    const World::EntityId viewpoint = gLiveSandbox->CurrentViewpoint().entity;
    JET_CHECK(viewpoint.IsValid());

    Math::Mat4 before = Math::Mat4::Identity();
    JET_CHECK(world->GetWorldMatrix(viewpoint, before));

    // One tick carrying a movement input. Nothing else runs in between: no
    // RenderFrame, no second tick, no manual settle.
    JET_CHECK(host.Tick(kFixedStep, Holding(ToInputButtonMask(InputButton::W))));
    JET_CHECK(gLiveSandbox->ViewpointWriteCount() == 1);

    Math::Mat4 after = Math::Mat4::Identity();
    JET_CHECK(world->GetWorldMatrix(viewpoint, after));
    // Already moved, by the end of the very tick that carried the input. The
    // frame presented immediately after this sample shows the result.
    JET_CHECK(WorldZ(after) < WorldZ(before));
    JET_CHECK(NearlyEqual(WorldZ(after), gLiveSandbox->ViewPositionZ()));

    // And the frame that draws it reads exactly this placement.
    JET_CHECK(host.RenderFrame());
    JET_CHECK(SameMatrix(after, [&] {
        Math::Mat4 drawn = Math::Mat4::Identity();
        (void)world->GetWorldMatrix(viewpoint, drawn);
        return drawn;
    }()));

    JET_CHECK(host.Shutdown());
    gLiveSandbox = nullptr;
}

JET_TEST("Touch steering uses an independent contact delta without a mouse button") {
    SteeringFixture touch, mouse;
    InputSnapshot contact{};
    contact.contactCount = 2;
    contact.contacts[0].id = {1, 1};
    contact.contacts[0].x = 100;
    contact.contacts[0].y = 200;
    contact.contacts[0].deltaX = 10;
    contact.contacts[0].deltaY = -6;
    contact.contacts[1].id = {1, 2};
    contact.contacts[1].deltaX = 900;
    contact.pointerDeltaX = 700; // No mouse drag: this must not affect touch.
    JET_CHECK(TickGame(touch.sandbox, touch.world, contact));
    auto drag = Holding(ToInputButtonMask(InputButton::MouseLeft));
    drag.pointerDeltaX = 10;
    drag.pointerDeltaY = -6;
    JET_CHECK(TickGame(mouse.sandbox, mouse.world, drag));
    JET_CHECK(touch.sandbox.ViewpointWriteCount() == 1);
    JET_CHECK(NearlyEqual(touch.sandbox.ViewYawRadians(), mouse.sandbox.ViewYawRadians()));
    JET_CHECK(NearlyEqual(touch.sandbox.ViewPitchRadians(), mouse.sandbox.ViewPitchRadians()));
}

JET_TEST("A complete touch drag between ticks still changes the viewpoint") {
    SteeringFixture fixture;
    InputSnapshot input{};
    input.events.count = 3;
    auto& down = input.events.values[0];
    down.kind = Application::InputEventKind::ContactDown;
    down.contact = {1, 1};
    auto& move = input.events.values[1];
    move.kind = Application::InputEventKind::ContactMove;
    move.contact = {1, 1};
    move.deltaX = 12;
    auto& up = input.events.values[2];
    up.kind = Application::InputEventKind::ContactUp;
    up.contact = {1, 1};
    JET_CHECK(TickGame(fixture.sandbox, fixture.world, input));
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 1 && fixture.sandbox.ViewYawRadians() > 0);
}

JET_TEST("A complete mouse drag between ticks uses event ordering rather than final held state") {
    SteeringFixture fixture;
    InputSnapshot input{};
    input.events.count = 3;
    auto& down = input.events.values[0];
    down.kind = Application::InputEventKind::ButtonDown;
    down.button = InputButton::MouseLeft;
    auto& move = input.events.values[1];
    move.kind = Application::InputEventKind::PointerMove;
    move.deltaX = 12;
    auto& up = input.events.values[2];
    up.kind = Application::InputEventKind::ButtonUp;
    up.button = InputButton::MouseLeft;
    JET_CHECK(TickGame(fixture.sandbox, fixture.world, input));
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 1 && fixture.sandbox.ViewYawRadians() > 0);
}

JET_TEST("Touch lift cancel and a distant new activation never create a viewpoint jump") {
    SteeringFixture fixture;
    InputSnapshot input{};
    input.contactCount = 1;
    input.contacts[0].id = {1, 1};
    input.contacts[0].x = 10;
    input.contacts[0].y = 20;
    JET_CHECK(TickGame(fixture.sandbox, fixture.world, input));
    input.contactCount = 0;
    input.events.count = 1;
    input.events.values[0].kind = Application::InputEventKind::ContactCancel;
    input.events.values[0].contact = {1, 1};
    JET_CHECK(TickGame(fixture.sandbox, fixture.world, input));
    input.contactCount = 1;
    input.events.count = 0;
    input.contacts[0].id = {1, 2};
    input.contacts[0].x = 900;
    input.contacts[0].y = 800;
    JET_CHECK(TickGame(fixture.sandbox, fixture.world, input));
    JET_CHECK(fixture.sandbox.ViewpointWriteCount() == 0);
}

} // namespace
