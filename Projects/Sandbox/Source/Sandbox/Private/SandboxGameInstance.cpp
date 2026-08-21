#include "SandboxGameInstance.h"

#include "ClassRegistry.h"
#include "EntityTransform.h"
#include "FrameTime.h"
#include "ObjectTable.h"
#include "World.h"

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
    Math::Transform placement = Math::Transform::identity();
    placement.translation = Math::Vec3(2.5f, -3.25f, 4.75f);
    placement.rotation = Math::Quaternion::rotationZ(kMarkerRotationRadians);
    placement.scale = Math::Vec3(2.0f, 3.0f, 0.5f);
    return placement;
}

Math::Transform TranslationPlacement(float x, float y, float z) {
    Math::Transform placement = Math::Transform::identity();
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
// identity placement, so view space is world space; the vertical field of view
// is one radian and the built-in triangle's local vertices are (0, +0.65),
// (+0.60, -0.55), (-0.60, -0.55). With fy = cot(0.5) = 1.830488 and
// fx = fy / aspect, NDC = (fx * X / Z, fy * Y / Z) at 16:9:
//
//   first  (nearer, Z = 3): apex (-0.069, +0.580), base (-0.275 .. +0.137) at y = -0.153
//   second (farther, Z = 6): apex (+0.051, +0.076), base (-0.051 .. +0.154) at y = -0.290
//
// Between y = +0.076 (the far item's apex) and y = -0.153 (the near item's
// base edge) the far item's whole width lies inside the near item's -- at
// y = 0, for instance, near spans x in [-0.232, +0.094] and far spans
// [+0.030, +0.073]. The far item's lower third, below y = -0.153, protrudes
// clear of the near one, so both remain on screen.
//
// EXPECTED WINNER: the first drawable, at Z = 3. Under reverse-Z with a 0.1 /
// 1000 depth range its NDC depth is 0.033237 against the second's 0.016568,
// and the convention keeps the greater value -- so where the two overlap, the
// first drawable is what the frame shows.
constexpr float kFirstDrawableX = -0.20f;
constexpr float kFirstDrawableY = 0.30f;
constexpr float kFirstDrawableZ = 3.0f;
constexpr float kSecondDrawableX = 0.30f;
constexpr float kSecondDrawableY = -0.40f;
constexpr float kSecondDrawableZ = 6.0f;

} // namespace

JET_OBJECT_IMPL(SandboxConfiguredObject, ObjectRuntime::Object)

Core::RuntimeResult SandboxGameInstance::OnInit(
    const EngineRuntime::GameInstanceContext& context) {
    engine_ = &context.engine;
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
                                                         const World::WorldDesc&) {
    currentWorldId_ = world.Id();
    worldPlaying_ = true;

    // Configuration names a type and the engine builds it. The name is a
    // string this project supplies; nothing here parses a file.
    if (engine_ == nullptr) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.WorldOpening",
                                            "Sandbox has no engine reference; OnInit did not run.");
    }
    configuredObject_ =
        EngineRuntime::SessionObjects(*engine_).CreateByName(
            EngineRuntime::SessionClasses(*engine_), kConfiguredObjectTypeName);
    if (!configuredObject_.IsValid()) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.WorldOpening",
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
        world.SetLocalTransform(firstDrawable_, TranslationPlacement(kFirstDrawableX,
                                                                     kFirstDrawableY,
                                                                     kFirstDrawableZ)) &&
        world.SetLocalTransform(secondDrawable_, TranslationPlacement(kSecondDrawableX,
                                                                      kSecondDrawableY,
                                                                      kSecondDrawableZ)) &&
        world.SetLocalTransform(viewpointEntity_, Math::Transform::identity());
    if (!placed || !world.SetDrawable(firstDrawable_, true) ||
        !world.SetDrawable(secondDrawable_, true)) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.WorldOpening",
                                            "Sandbox scene placements could not be stored.");
    }
    return Core::RuntimeResult::Success();
}

void SandboxGameInstance::OnWorldClosing(World::World&) noexcept {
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
    Math::Transform local = Math::Transform::identity();
    const bool readLocal = alive && world.GetLocalTransform(markerEntity_, local);
    Math::Mat4 worldMatrix = Math::Mat4::identity();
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
        readLocal ? local.translation.getX() : 0.0f,
        readLocal ? local.translation.getY() : 0.0f,
        readLocal ? local.translation.getZ() : 0.0f, readLocal ? local.rotation.getX() : 0.0f,
        readLocal ? local.rotation.getY() : 0.0f, readLocal ? local.rotation.getZ() : 0.0f,
        readLocal ? local.rotation.getW() : 0.0f, readLocal ? local.scale.getX() : 0.0f,
        readLocal ? local.scale.getY() : 0.0f, readLocal ? local.scale.getZ() : 0.0f,
        readWorld ? worldMatrix.getElem(3, 0) : 0.0f,
        readWorld ? worldMatrix.getElem(3, 1) : 0.0f,
        readWorld ? worldMatrix.getElem(3, 2) : 0.0f);

    diagnostics.Record("Sandbox.MarkerEntity", message);

    // The drawn item set: both drawable entities' identities and world
    // placements, in one payload the integration scripts compare byte-for-
    // byte across surface generations (006 US5) -- survival of what is
    // actually drawn, reported by the only party that can name it.
    Math::Mat4 firstWorld = Math::Mat4::identity();
    Math::Mat4 secondWorld = Math::Mat4::identity();
    const bool firstAlive = world.IsAlive(firstDrawable_) && world.IsDrawable(firstDrawable_) &&
                            world.GetWorldMatrix(firstDrawable_, firstWorld);
    const bool secondAlive = world.IsAlive(secondDrawable_) && world.IsDrawable(secondDrawable_) &&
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
        firstAlive ? firstWorld.getElem(3, 0) : 0.0f,
        firstAlive ? firstWorld.getElem(3, 1) : 0.0f,
        firstAlive ? firstWorld.getElem(3, 2) : 0.0f,
        static_cast<unsigned>(secondDrawable_.index),
        static_cast<unsigned>(secondDrawable_.generation), secondAlive ? 1 : 0,
        secondAlive ? secondWorld.getElem(3, 0) : 0.0f,
        secondAlive ? secondWorld.getElem(3, 1) : 0.0f,
        secondAlive ? secondWorld.getElem(3, 2) : 0.0f);
    diagnostics.Record("Sandbox.SceneEntities", sceneMessage);
}

Core::RuntimeResult SandboxGameInstance::OnTick(
    const EngineRuntime::GameUpdateContext& context) {
    if (!worldPlaying_) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Sandbox.Tick",
                                            "Sandbox World is not playing.");
    }

    // Sampled on a tick cadence rather than on a surface event: the game
    // contract deliberately hides presentation state, so the game reports what
    // it owns and the host's own surface events give the trace the reload
    // boundaries to compare across.
    if (context.world != nullptr && context.diagnostics != nullptr &&
        context.time.tickIndex % kMarkerTickInterval == 0) {
        RecordMarker(*context.world, *context.diagnostics);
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

void SandboxGameInstance::OnShutdown() noexcept { engine_ = nullptr; }

EngineRuntime::GameInstancePtr CreateSandboxGameInstance() {
    return std::make_unique<SandboxGameInstance>();
}

} // namespace JetEngine::Sandbox
