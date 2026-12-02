#include "SandboxGameInstance.h"

#include "ClassRegistry.h"
#include "EntityTransform.h"
#include "FrameTime.h"
#include "InputSnapshot.h"
#include "ObjectTable.h"
#include "World.h"
#include "DrawableStorage.h"

#include <cstdio>
#include <memory>

namespace JetEngine::Sandbox {
namespace {

// The marker entity's placement. Deliberately non-identity in every field --
// three distinct translation components, a rotation that is neither identity
// nor a quarter turn, and three distinct non-unit scale components -- so that
// a reset to identity, a dropped field, or two fields swapped by a surface
// event all show up as a changed trace value rather than hiding behind a
// symmetric number. Explicitly initialized from identity: the math value types
// leave garbage in a default-constructed value on purpose.
constexpr float kMarkerRotationRadians = 0.375f;

Math::Transform MarkerPlacement() {
    Math::Transform placement = Math::Transform::Identity();
    placement.translation = Math::Vec3(2.5f, -3.25f, 4.75f);
    placement.rotation = Math::Quaternion::RotationZ(kMarkerRotationRadians);
    placement.scale = Math::Vec3(2.0f, 3.0f, 0.5f);
    return placement;
}

Math::Transform TranslationPlacement(float x, float y, float z) {
    Math::Transform placement = Math::Transform::Identity();
    placement.translation = Math::Vec3(x, y, z);
    return placement;
}

// The two drawable placements are deliberately asymmetric -- different X and
// different Y, on both sides of both axes -- so a mirrored or inverted image
// on either platform cannot pass the cross-platform comparison (US3). Both
// sit inside the default one-radian vertical field of view seen from the
// viewpoint entity at the origin.
//
// They also overlap on screen at distinct view depths, which is what makes
// occlusion measurable at all: a non-overlapping or coplanar pair lets the
// depth check pass while proving nothing.
//
// Hand-computed before the first frame was drawn, so the expected winner is a
// prediction rather than a reading. The viewpoint is at the origin with an
// identity placement in right-handed coordinates (+X right, +Y up, -Z forward),
// so view space is world space; the vertical field of view is one radian and
// the triangle's local vertices are (0, +0.65), (+0.60, -0.55), (-0.60, -0.55).
// With fy = cot(0.5) = 1.830488 and fx = fy / aspect, NDC = (fx * X / (-Z),
// fy * Y / (-Z)) at 16:9:
//
//   first  (nearer, Z = -3): apex (-0.069, +0.580), base (-0.275 .. +0.137) at y = -0.153
//   second (farther, Z = -6): apex (+0.051, +0.076), base (-0.051 .. +0.154) at y = -0.290
//
// Between y = +0.076 (the far item's apex) and y = -0.153 (the near item's
// base edge) the far item's whole width lies inside the near item's -- at
// y = 0, for instance, near spans x in [-0.232, +0.094] and far spans
// [+0.030, +0.073]. The far item's lower third, below y = -0.153, protrudes
// clear of the near one, so both remain on screen.
//
// EXPECTED WINNER: the first drawable, at Z = -3 (closer to the origin along
// -Z than the second drawable at Z = -6).
constexpr float kFirstDrawableX = -0.20f;
constexpr float kFirstDrawableY = 0.30f;
constexpr float kFirstDrawableZ = -3.0f;
constexpr float kSecondDrawableX = 0.30f;
constexpr float kSecondDrawableY = -0.40f;
constexpr float kSecondDrawableZ = -6.0f;

// The steering rules. Every one of these is a GAME decision and lives nowhere
// else: the engine delivers a sample and interprets none of it, and there is
// no action, binding, mapping, or sensitivity mechanism below this file
// (FR-025, contract C14). There is also no platform branch here -- the same
// four lines drive the desktop and the phone (SC-009).
constexpr float kMoveUnitsPerSecond = 3.0f;
constexpr float kKeyLookRadiansPerSecond = 1.2f;
// Radians per surface pixel of pointer movement. Deliberately expressed per
// pixel rather than per second: a pointer delta is a distance the player
// already moved, not a rate, so scaling it by frame time would make the same
// drag turn by different amounts at different frame rates.
constexpr float kPointerLookRadiansPerPixel = 0.0025f;
// Just under a quarter turn, so the viewpoint can look nearly straight up or
// down and can never invert. A game rule, not an engine one.
constexpr float kMaxPitchRadians = 1.5533430f; // 89 degrees

// The viewpoint's orientation for an accumulated yaw and pitch in right-handed
// coordinates (+X right, +Y up, -Z forward).
//
// Yaw turns about the world up axis (+Y): positive yawRadians turns RIGHT
// (rotating -Z toward +X), which is a negative right-hand rotation about +Y.
// Pitch then turns about the view's own right axis (+X): positive pitchRadians
// looks UP (rotating -Z toward +Y), which is a positive right-hand rotation
// about +X.
Math::Quaternion ViewOrientation(float yawRadians, float pitchRadians) {
    return Math::Quaternion::RotationY(-yawRadians) * Math::Quaternion::RotationX(pitchRadians);
}

} // namespace

JET_OBJECT_IMPL(SandboxConfiguredObject, ObjectRuntime::Object)

Core::RuntimeResult SandboxGameInstance::OnInit(const EngineRuntime::GameInstanceContext& context) {
    engine_ = &context.engine;
    startupContent_ = context.startupContent;
    // Explicit registration, here and nowhere else: the declaration macros
    // install class identity and a factory but register nothing anywhere, so
    // what this project's configuration can name is decided in one visible
    // place rather than by static initialisers running in an undefined order.
    // Registering the same class twice reports success, so this is safe to run
    // for every play session the process creates.
    if (!EngineRuntime::SessionClasses(*engine_).Register(SandboxConfiguredObject::StaticClass())) {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::GameFailure, "Sandbox.Init",
            "A different class already answers to the Sandbox configured type name.");
    }
    return Core::RuntimeResult::Success();
}

World::WorldDesc SandboxGameInstance::StartupWorld() const {
    World::WorldDesc desc;
    desc.name = "SandboxStartup";
    return desc;
}

Core::RuntimeResult SandboxGameInstance::OnWorldOpening(World::World& world,
                                                        const World::WorldDesc&,
                                                        Asset::AssetAccess worldAssets) {
    assets_ = worldAssets;
    if (startupContent_)
        for (std::size_t i = 0; i < contentDemands_.size(); ++i) {
            auto result =
                assets_.Request(startupContent_->Files()[i].payload.id, contentDemands_[i]);
            if (!result)
                return result;
        }
    currentWorldId_ = world.Id();
    worldPlaying_ = true;

    // Configuration names a type and the engine builds it. The name is a
    // string this project supplies; nothing here parses a file.
    if (engine_ == nullptr) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.WorldOpening",
                                            "Sandbox has no engine reference; OnInit did not run.");
    }
    configuredObject_ = EngineRuntime::SessionObjects(*engine_).CreateByName(
        EngineRuntime::SessionClasses(*engine_), kConfiguredObjectTypeName);
    if (!configuredObject_.IsValid()) {
        return Core::RuntimeResult::Failure(
            Core::RuntimeResultCode::GameFailure, "Sandbox.WorldOpening",
            "Sandbox configured object could not be built by name.");
    }

    // Population happens while the World is in phase Created, before
    // begin-play -- the documented seat for everything a World needs at open.
    markerEntity_ = world.CreateEntity();
    if (!markerEntity_.IsValid()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.WorldOpening",
                                            "Sandbox marker entity could not be created.");
    }
    if (!world.SetLocalTransform(markerEntity_, MarkerPlacement())) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.WorldOpening",
                                            "Sandbox marker placement could not be stored.");
    }

    // The visible content: two drawable entities and the entity the world is
    // seen through. The marker stays invisible -- it is a diagnostics
    // subject, not content.
    firstDrawable_ = world.CreateEntity();
    secondDrawable_ = world.CreateEntity();
    viewpointEntity_ = world.CreateEntity();
    if (!firstDrawable_.IsValid() || !secondDrawable_.IsValid() || !viewpointEntity_.IsValid()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.WorldOpening",
                                            "Sandbox scene entities could not be created.");
    }
    const bool placed =
        world.SetLocalTransform(
            firstDrawable_,
            TranslationPlacement(kFirstDrawableX, kFirstDrawableY, kFirstDrawableZ)) &&
        world.SetLocalTransform(
            secondDrawable_,
            TranslationPlacement(kSecondDrawableX, kSecondDrawableY, kSecondDrawableZ)) &&
        world.SetLocalTransform(viewpointEntity_, Math::Transform::Identity());
    if (!placed || !world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(firstDrawable_, true) ||
        !world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(secondDrawable_, true)) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.WorldOpening",
                                            "Sandbox scene placements could not be stored.");
    }
    if (startupContent_) {
        const RenderCore::RenderContent content{startupContent_->Files()[0].payload.id,
                                                startupContent_->Files()[2].payload.id};
        if (!world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(firstDrawable_, content) ||
            !world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(secondDrawable_, content))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Sandbox.Content",
                                                "Drawable content references failed.");
        for (std::uint32_t index = 0; index < 192; ++index) {
            const auto entity = world.CreateEntity();
            auto local = Math::Transform::Identity();
            local.translation = Math::Vec3((static_cast<float>(index % 16) - 7.5f) * 0.16f,
                                           (static_cast<float>(index / 16) - 5.5f) * 0.13f, -2.0f);
            local.scale = Math::Vec3(0.08f, 0.08f, 0.08f);
            if (!world.SetLocalTransform(entity, local) || !world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetDrawable(entity, true) ||
                !world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->SetRenderContent(entity, content))
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                    "Sandbox.Content",
                                                    "Content population failed.");
        }
    }
    return Core::RuntimeResult::Success();
}

EngineRuntime::GameCleanupResult
SandboxGameInstance::OnWorldClosing(World::World&, ObjectRuntime::ObjectCloseAccess closeAccess,
                                    EngineRuntime::WorldCloseReason) {
    for (auto& demand : contentDemands_)
        if (demand.IsValid()) {
            (void)assets_.Release(demand);
            demand = {};
        }
    worldPlaying_ = false;
    // Every owned object must be released by someone: that is the cost of
    // having no collector, and the reason the table's live count is a leak
    // guard. Destruction is a request, applied at the next release flush, so
    // nothing mid-traversal sees the object disappear.
    if (engine_ != nullptr && configuredObject_.IsValid()) {
        (void)EngineRuntime::SessionObjects(*engine_).Destroy(configuredObject_);
    }
    configuredObject_ = ObjectRuntime::ObjectId{};
    currentWorldId_ = World::WorldId{0};
    // The identities are dropped with the World that issued them: retaining
    // one would name nothing, and presenting it to the next World is rejected
    // by its world tag anyway.
    markerEntity_ = World::EntityId{};
    firstDrawable_ = World::EntityId{};
    secondDrawable_ = World::EntityId{};
    viewpointEntity_ = World::EntityId{};
    // The next World issues its own viewpoint entity at its own authored
    // placement, so the accumulated steering starts from nothing again. Left
    // standing it would silently offset the next World's opening frame.
    viewYawRadians_ = 0.0F;
    lookContact_ = {};
    viewPitchRadians_ = 0.0F;
    viewPositionX_ = 0.0F;
    viewPositionY_ = 0.0F;
    viewPositionZ_ = 0.0F;
    viewpointWriteCount_ = 0;
    return {};
}

EngineRuntime::ViewpointDesc SandboxGameInstance::CurrentViewpoint() const {
    // The whole of the game's involvement in rendering beyond the drawable
    // marks: which entity the world is seen through, with the default
    // one-radian vertical field of view and depth range.
    EngineRuntime::ViewpointDesc viewpoint{};
    viewpoint.entity = viewpointEntity_;
    return viewpoint;
}

void SandboxGameInstance::RecordMarker(World::World& world,
                                       EngineRuntime::IGameDiagnosticSink& diagnostics) const {
    const bool alive = world.IsAlive(markerEntity_);
    Math::Transform local = Math::Transform::Identity();
    const bool readLocal = alive && world.GetLocalTransform(markerEntity_, local);
    Math::Mat4 worldMatrix = Math::Mat4::Identity();
    const bool readWorld = alive && world.GetWorldMatrix(markerEntity_, worldMatrix);

    // Flat key=value pairs: the integration scripts parse this without a JSON
    // parser for the message payload, and every field is greppable on device
    // logcat as well as in the desktop lifecycle report.
    char message[512] = {};
    // NOLINTNEXTLINE(cert-err33-c) -- truncation is not possible for this fixed
    // field set, and a diagnostic must never fail a frame.
    (void)std::snprintf(
        message, sizeof(message),
        "worldId=%llu;entityWorld=%u;entityIndex=%u;entityGeneration=%u;alive=%d;"
        "tx=%.6f;ty=%.6f;tz=%.6f;rx=%.6f;ry=%.6f;rz=%.6f;rw=%.6f;sx=%.6f;sy=%.6f;sz=%.6f;"
        "w30=%.6f;w31=%.6f;w32=%.6f",
        static_cast<unsigned long long>(world.Id().Value()),
        static_cast<unsigned>(markerEntity_.world), static_cast<unsigned>(markerEntity_.index),
        static_cast<unsigned>(markerEntity_.generation), alive ? 1 : 0,
        readLocal ? local.translation.x : 0.0f, readLocal ? local.translation.y : 0.0f,
        readLocal ? local.translation.z : 0.0f, readLocal ? local.rotation.x : 0.0f,
        readLocal ? local.rotation.y : 0.0f, readLocal ? local.rotation.z : 0.0f,
        readLocal ? local.rotation.w : 0.0f, readLocal ? local.scale.x : 0.0f,
        readLocal ? local.scale.y : 0.0f, readLocal ? local.scale.z : 0.0f,
        readWorld ? worldMatrix.Elem(3, 0) : 0.0f, readWorld ? worldMatrix.Elem(3, 1) : 0.0f,
        readWorld ? worldMatrix.Elem(3, 2) : 0.0f);

    diagnostics.Record("Sandbox.MarkerEntity", message);

    // The drawn item set: both drawable entities' identities and world
    // placements, in one payload the integration scripts compare byte-for-
    // byte across surface generations (006 US5) -- survival of what is
    // actually drawn, reported by the only party that can name it.
    Math::Mat4 firstWorld = Math::Mat4::Identity();
    Math::Mat4 secondWorld = Math::Mat4::Identity();
    const bool firstAlive = world.IsAlive(firstDrawable_) && world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(firstDrawable_) &&
                            world.GetWorldMatrix(firstDrawable_, firstWorld);
    const bool secondAlive = world.IsAlive(secondDrawable_) && world.Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(secondDrawable_) &&
                             world.GetWorldMatrix(secondDrawable_, secondWorld);
    char sceneMessage[512] = {};
    // NOLINTNEXTLINE(cert-err33-c) -- truncation is not possible for this
    // fixed field set, and a diagnostic must never fail a frame.
    (void)std::snprintf(
        sceneMessage, sizeof(sceneMessage),
        "firstIndex=%u;firstGeneration=%u;firstDrawable=%d;fx=%.6f;fy=%.6f;fz=%.6f;"
        "secondIndex=%u;secondGeneration=%u;secondDrawable=%d;sx=%.6f;sy=%.6f;sz=%.6f",
        static_cast<unsigned>(firstDrawable_.index),
        static_cast<unsigned>(firstDrawable_.generation), firstAlive ? 1 : 0,
        firstAlive ? firstWorld.Elem(3, 0) : 0.0f, firstAlive ? firstWorld.Elem(3, 1) : 0.0f,
        firstAlive ? firstWorld.Elem(3, 2) : 0.0f, static_cast<unsigned>(secondDrawable_.index),
        static_cast<unsigned>(secondDrawable_.generation), secondAlive ? 1 : 0,
        secondAlive ? secondWorld.Elem(3, 0) : 0.0f, secondAlive ? secondWorld.Elem(3, 1) : 0.0f,
        secondAlive ? secondWorld.Elem(3, 2) : 0.0f);
    diagnostics.Record("Sandbox.SceneEntities", sceneMessage);
}

Core::RuntimeResult SandboxGameInstance::OnTick(const EngineRuntime::GameUpdateContext& context) {
    if (!worldPlaying_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Sandbox.Tick",
                                            "Sandbox World is not playing.");
    }
    for (auto demand : contentDemands_)
        if (demand.IsValid()) {
            Asset::AssetRequestStatus status;
            auto result = context.assets.Poll(demand, status);
            if (!result)
                return result;
            if (status.state == Asset::AssetRequestState::Failed)
                return Core::RuntimeResult::Failure(status.result.Code(), "Sandbox.Content",
                                                    "Required cooked content failed.");
        }

    // Sampled on a tick cadence rather than on a surface event: the game
    // contract deliberately hides presentation state, so the game reports what
    // it owns and the host's own surface events give the trace the reload
    // boundaries to compare across.
    if (context.world != nullptr && context.diagnostics != nullptr &&
        context.time.tickIndex % kMarkerTickInterval == 0) {
        RecordMarker(*context.world, *context.diagnostics);
    }

    // The consumer that makes the input path real. A World is not guaranteed
    // to exist -- input is delivered whether or not one is playing (FR-011) --
    // so steering is skipped rather than assumed.
    if (context.world != nullptr) {
        SteerViewpoint(*context.world, context.input,
                       static_cast<float>(context.time.deltaSeconds));
    }
    if (context.diagnostics && (context.input.events.count || context.input.discontinuity ||
                                context.time.tickIndex % kMarkerTickInterval == 0)) {
        char message[256] = {};
        (void)std::snprintf(message, sizeof(message),
                            "sample=%llu;epoch=%llu;events=%u;writes=%llu;yaw=%.6f;pitch=%.6f",
                            static_cast<unsigned long long>(context.input.sampleSequence),
                            static_cast<unsigned long long>(context.input.inputEpoch),
                            context.input.events.count,
                            static_cast<unsigned long long>(viewpointWriteCount_), viewYawRadians_,
                            viewPitchRadians_);
        context.diagnostics->Record("Sandbox.InputEffect", message);
    }

    // A real use of the live instance, resolved through its identity each time
    // rather than held as a pointer: the identity is the supported way to keep
    // a reference, and resolving it is what makes a stale one a rejection
    // instead of a dangling read.
    if (engine_ != nullptr) {
        if (auto* configured = ObjectRuntime::Cast<SandboxConfiguredObject>(
                EngineRuntime::SessionObjects(*engine_).Resolve(configuredObject_))) {
            configured->NoteTick();
        }
    }
    return Core::RuntimeResult::Success();
}

void SandboxGameInstance::SteerViewpoint(World::World& world,
                                         const Application::InputSnapshot& input,
                                         float deltaSeconds) {
    if (!viewpointEntity_.IsValid()) {
        return;
    }
    using Application::InputButton;

    // Arrow keys turn at a rate. Mouse drag and the oldest active touch turn
    // by distance. Touch deltas already compare one contact activation; a new
    // distant finger never inherits the previous finger's position.
    float yawDelta = 0.0f;
    float pitchDelta = 0.0f;
    if (input.IsDown(InputButton::Right)) {
        yawDelta += kKeyLookRadiansPerSecond * deltaSeconds;
    }
    if (input.IsDown(InputButton::Left)) {
        yawDelta -= kKeyLookRadiansPerSecond * deltaSeconds;
    }
    if (input.IsDown(InputButton::Up)) {
        pitchDelta += kKeyLookRadiansPerSecond * deltaSeconds;
    }
    if (input.IsDown(InputButton::Down)) {
        pitchDelta -= kKeyLookRadiansPerSecond * deltaSeconds;
    }
    using Kind = Application::InputEventKind;
    bool mouseEvents = false, touchEvents = false, touchDown = false;
    const auto eventCount = input.events.count < input.events.values.size()
                                ? input.events.count
                                : input.events.values.size();
    for (std::size_t i = 0; i < eventCount; ++i) {
        const auto& event = input.events.values[i];
        mouseEvents |= event.kind == Kind::PointerMove ||
                       ((event.kind == Kind::ButtonDown || event.kind == Kind::ButtonUp) &&
                        event.button == InputButton::MouseLeft);
        touchEvents |= event.kind == Kind::ContactDown || event.kind == Kind::ContactMove ||
                       event.kind == Kind::ContactUp || event.kind == Kind::ContactCancel;
        touchDown |= event.kind == Kind::ContactDown;
    }
    float mouseX = 0, mouseY = 0, touchX = 0, touchY = 0;
    if (mouseEvents) {
        bool held = input.IsDown(InputButton::MouseLeft);
        for (std::size_t i = eventCount; i > 0; --i) {
            const auto& event = input.events.values[i - 1];
            if (event.button != InputButton::MouseLeft)
                continue;
            if (event.kind == Kind::ButtonDown)
                held = false;
            else if (event.kind == Kind::ButtonUp)
                held = true;
        }
        for (std::size_t i = 0; i < eventCount; ++i) {
            const auto& event = input.events.values[i];
            if (event.button == InputButton::MouseLeft) {
                if (event.kind == Kind::ButtonDown)
                    held = true;
                else if (event.kind == Kind::ButtonUp)
                    held = false;
            }
            if (held && event.kind == Kind::PointerMove) {
                mouseX += event.deltaX;
                mouseY += event.deltaY;
            }
        }
    } else if (input.IsDown(InputButton::MouseLeft)) {
        mouseX = input.pointerDeltaX;
        mouseY = input.pointerDeltaY;
    }
    const Application::InputContactSnapshot* touch = nullptr;
    for (std::size_t i = 0; i < input.contactCount && i < input.contacts.size(); ++i) {
        const auto& contact = input.contacts[i];
        if (!contact.id.IsValid())
            continue;
        if (!touch || contact.id.activation < touch->id.activation)
            touch = &contact;
    }
    if (input.discontinuity)
        lookContact_ = {};
    if (touchEvents) {
        if (!lookContact_.IsValid() && !touchDown && touch)
            lookContact_ = touch->id;
        for (std::size_t i = 0; i < eventCount; ++i) {
            const auto& event = input.events.values[i];
            if (event.kind == Kind::ContactDown && !lookContact_.IsValid())
                lookContact_ = event.contact;
            if (event.kind == Kind::ContactMove && event.contact == lookContact_) {
                touchX += event.deltaX;
                touchY += event.deltaY;
            }
            if ((event.kind == Kind::ContactUp || event.kind == Kind::ContactCancel) &&
                event.contact == lookContact_)
                lookContact_ = {};
        }
    } else {
        lookContact_ = touch ? touch->id : Application::InputContactId{};
        if (touch) {
            touchX = touch->deltaX;
            touchY = touch->deltaY;
        }
    }
    if (!input.discontinuity) {
        yawDelta += (mouseX + touchX) * kPointerLookRadiansPerPixel;
        pitchDelta -= (mouseY + touchY) * kPointerLookRadiansPerPixel;
    }

    // Move. Forward and strafe, relative to where the view is pointing.
    float forwardAxis = 0.0f;
    float strafeAxis = 0.0f;
    if (input.IsDown(InputButton::W)) {
        forwardAxis += 1.0f;
    }
    if (input.IsDown(InputButton::S)) {
        forwardAxis -= 1.0f;
    }
    if (input.IsDown(InputButton::D)) {
        strafeAxis += 1.0f;
    }
    if (input.IsDown(InputButton::A)) {
        strafeAxis -= 1.0f;
    }

    // The whole of FR-026, in one branch. With no accumulated change this
    // frame -- no input at all, or inputs that cancel -- the game performs NO
    // WORLD WRITE. Not a write that happens to be identity: a write dirties
    // the entity's subtree and re-enters the settle path, which is exactly the
    // machinery four features' gates measure (research R11).
    const bool moved = forwardAxis != 0.0f || strafeAxis != 0.0f;
    if (yawDelta == 0.0f && pitchDelta == 0.0f && !moved) {
        return;
    }

    // Accumulate first, then ask what actually changed. The clamp below can
    // turn a requested turn into no turn at all -- a player holding "look up"
    // against the limit asks every frame and moves nothing -- and R11's
    // argument applies to that case exactly as it does to the no-input one:
    // what matters is the change that happened, not the one that was asked
    // for. Comparing the accumulators against their previous values is also
    // the only form that stays right if a second limit is ever added.
    const float previousYaw = viewYawRadians_;
    const float previousPitch = viewPitchRadians_;
    viewYawRadians_ += yawDelta;
    viewPitchRadians_ += pitchDelta;
    if (viewPitchRadians_ > kMaxPitchRadians) {
        viewPitchRadians_ = kMaxPitchRadians;
    }
    if (viewPitchRadians_ < -kMaxPitchRadians) {
        viewPitchRadians_ = -kMaxPitchRadians;
    }
    const bool turned = viewYawRadians_ != previousYaw || viewPitchRadians_ != previousPitch;
    if (!turned && !moved) {
        return;
    }

    const Math::Quaternion orientation = ViewOrientation(viewYawRadians_, viewPitchRadians_);
    if (moved) {
        // Derived from the same quaternion the placement carries, so the
        // direction the view faces and the direction W walks can never
        // disagree about a sign.
        const Math::Vec3 forward =
            Math::Quaternion::Rotate(orientation, Math::Vec3(0.0f, 0.0f, -1.0f));
        const Math::Vec3 right =
            Math::Quaternion::Rotate(orientation, Math::Vec3(1.0f, 0.0f, 0.0f));
        const float step = kMoveUnitsPerSecond * deltaSeconds;
        const Math::Vec3 offset = (forward * forwardAxis + right * strafeAxis) * step;
        viewPositionX_ += static_cast<float>(offset.x);
        viewPositionY_ += static_cast<float>(offset.y);
        viewPositionZ_ += static_cast<float>(offset.z);
    }

    Math::Transform placement = Math::Transform::Identity();
    placement.rotation = orientation;
    placement.translation = Math::Vec3(viewPositionX_, viewPositionY_, viewPositionZ_);
    if (world.SetLocalTransform(viewpointEntity_, placement)) {
        ++viewpointWriteCount_;
    }
}

EngineRuntime::GameCleanupResult SandboxGameInstance::OnShutdown() {
    engine_ = nullptr;
    return {};
}

EngineRuntime::GameInstancePtr CreateSandboxGameInstance() {
    return std::make_unique<SandboxGameInstance>();
}

} // namespace JetEngine::Sandbox
