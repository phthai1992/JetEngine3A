#include "SandboxGameInstance.h"

// Including the World contract here is itself part of the check: this target's
// include path has no GraphicsRHI, so if World's public headers ever pulled in
// a graphics device, frame, command-recording, or presentation-surface type,
// this file would stop compiling.
#include "EntityId.h"
#include "EntityTransform.h"
#include "World.h"

// Every ObjectRuntime public header, for the same reason: this target's
// include path has no GraphicsRHI, so a foundation or graphics type leaking
// into any of them would stop this file compiling. Each header is proven
// includable on its own by a translation unit in ObjectRuntime/Tests that puts
// it first and alone; here they are proven includable *together*, in
// alphabetical order, with no required order between them.
#include "ClassInfo.h"
#include "ClassRegistry.h"
#include "Object.h"
#include "ObjectId.h"
#include "ObjectTable.h"

// The public input contract, for the same reason and for the shape guard
// below: a game reads a snapshot without any graphics type in scope.
#include "InputSnapshot.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

static_assert(std::is_base_of_v<JetEngine::EngineRuntime::IGameInstance,
                                JetEngine::Sandbox::SandboxGameInstance>);

// This target's build manifest entry deliberately omits
// Engine/Source/Runtime/GraphicsRHI/Public from its include path (T059): the
// game entry contract must be reachable -- and this file must compile --
// without any graphics device, frame, command-recording, or
// presentation-surface type in scope.

namespace {

using JetEngine::World::EntityId;
using JetEngine::World::World;
namespace Math = JetEngine::Math;

// FR-012: every public World operation exchanges identities and value copies
// only. A result that is a pointer or a reference would hand the caller a view
// into World-owned storage, which stays alive exactly as long as World decides
// -- the failure mode handles exist to remove.
template <typename T>
inline constexpr bool IsValueResult = !std::is_pointer_v<T> && !std::is_reference_v<T>;

using CreateEntityResult = decltype(std::declval<World&>().CreateEntity());
using IsAliveResult = decltype(std::declval<const World&>().IsAlive(EntityId{}));
using DestroyEntityResult = decltype(std::declval<World&>().DestroyEntity(EntityId{}));
using SetLocalTransformResult = decltype(std::declval<World&>().SetLocalTransform(
    EntityId{}, std::declval<const Math::Transform&>()));
using GetLocalTransformResult = decltype(std::declval<const World&>().GetLocalTransform(
    EntityId{}, std::declval<Math::Transform&>()));
using SetParentResult = decltype(std::declval<World&>().SetParent(EntityId{}, EntityId{}));
using ClearParentResult = decltype(std::declval<World&>().ClearParent(EntityId{}));
using GetParentResult =
    decltype(std::declval<const World&>().GetParent(EntityId{}, std::declval<EntityId&>()));
using UpdateTransformsResult = decltype(std::declval<World&>().UpdateTransforms());
using GetWorldMatrixResult = decltype(std::declval<const World&>().GetWorldMatrix(
    EntityId{}, std::declval<Math::Mat4&>()));
using AliveEntityCountResult = decltype(std::declval<const World&>().AliveEntityCount());
using PendingDestroyCountResult = decltype(std::declval<const World&>().PendingDestroyCount());

// Creation yields an identity by value; nothing else in the API returns one.
static_assert(std::is_same_v<CreateEntityResult, EntityId>);
static_assert(IsValueResult<CreateEntityResult>);

// Narrow predicates and commands report success as a plain bool.
static_assert(std::is_same_v<IsAliveResult, bool>);
static_assert(std::is_same_v<DestroyEntityResult, bool>);
static_assert(std::is_same_v<SetLocalTransformResult, bool>);
static_assert(std::is_same_v<SetParentResult, bool>);
static_assert(std::is_same_v<ClearParentResult, bool>);

// Reads report success as bool and deliver the value through a caller-owned
// out-parameter -- never as a returned pointer or reference into storage.
static_assert(std::is_same_v<GetLocalTransformResult, bool>);
static_assert(std::is_same_v<GetParentResult, bool>);
static_assert(std::is_same_v<GetWorldMatrixResult, bool>);
static_assert(IsValueResult<GetLocalTransformResult>);
static_assert(IsValueResult<GetParentResult>);
static_assert(IsValueResult<GetWorldMatrixResult>);

static_assert(std::is_same_v<UpdateTransformsResult, void>);
static_assert(std::is_same_v<AliveEntityCountResult, std::size_t>);
static_assert(std::is_same_v<PendingDestroyCountResult, std::size_t>);

// The identity is a small, copyable value that carries no lifetime: three
// 32-bit fields and nothing else. A handle that grew a pointer, a destructor,
// or an ordering would stop being observation-only.
static_assert(sizeof(EntityId) == 12);
static_assert(std::is_trivially_copyable_v<EntityId>);
static_assert(std::is_trivially_destructible_v<EntityId>);
static_assert(std::is_standard_layout_v<EntityId>);
static_assert(std::is_same_v<decltype(EntityId::world), std::uint32_t>);
static_assert(std::is_same_v<decltype(EntityId::index), std::uint32_t>);
static_assert(std::is_same_v<decltype(EntityId::generation), std::uint32_t>);
static_assert(!std::is_convertible_v<EntityId, bool>);
static_assert(!std::is_convertible_v<EntityId, std::uint32_t>);
static_assert(EntityId{} == EntityId{});
static_assert(!EntityId{}.IsValid());

// The transform helper composes values; it never reaches into World storage.
static_assert(std::is_same_v<decltype(JetEngine::World::ToWorldMatrix(
                                 std::declval<const Math::Transform&>())),
                             Math::Mat4>);

// ---------------------------------------------------------------------------
// ObjectRuntime public contract (ADR-0011, FR-021, FR-025).
// ---------------------------------------------------------------------------

namespace ObjectRuntime = JetEngine::ObjectRuntime;
using ObjectRuntime::ClassInfo;
using ObjectRuntime::Object;
using ObjectRuntime::ObjectId;
using ObjectRuntime::ObjectTable;

// The identity is a small, copyable value that carries no lifetime: two 32-bit
// fields and nothing else. One that grew a pointer, a destructor, or an
// ordering would stop being observation-only.
static_assert(sizeof(ObjectId) == 16);
static_assert(std::is_trivially_copyable_v<ObjectId>);
static_assert(std::is_trivially_destructible_v<ObjectId>);
static_assert(std::is_standard_layout_v<ObjectId>);
static_assert(std::is_same_v<decltype(ObjectId::index), std::uint32_t>);
static_assert(std::is_same_v<decltype(ObjectId::generation), std::uint32_t>);
static_assert(!std::is_convertible_v<ObjectId, bool>);
static_assert(!std::is_convertible_v<ObjectId, std::uint32_t>);
static_assert(!ObjectId{}.IsValid());

// FR-021: a class description carries exactly a name, a parent, a size, and a
// factory. Adding per-field reflection data becomes a deliberate, failing
// change here rather than a silent one -- which is the line ADR-0011 draws
// between class-level identity and property reflection.
static_assert(sizeof(ClassInfo) == 3 * sizeof(void*) + sizeof(std::size_t));
static_assert(std::is_standard_layout_v<ClassInfo>);
static_assert(std::is_same_v<decltype(ClassInfo::name), const char*>);
static_assert(std::is_same_v<decltype(ClassInfo::parent), const ClassInfo*>);
static_assert(std::is_same_v<decltype(ClassInfo::size), std::size_t>);
static_assert(std::is_same_v<decltype(ClassInfo::create), Object* (*)()>);

// An object cannot be copied or moved: its identity names a table slot holding
// *this* instance, so a copy would be a second instance answering to one
// identity and a move would leave the slot pointing at a hollow one.
static_assert(!std::is_copy_constructible_v<Object>);
static_assert(!std::is_copy_assignable_v<Object>);
static_assert(!std::is_move_constructible_v<Object>);
static_assert(!std::is_move_assignable_v<Object>);
static_assert(std::has_virtual_destructor_v<Object>);
// Only the table produces one: the base is not publicly constructible.
static_assert(!std::is_default_constructible_v<Object>);

// The table is neither copyable nor movable either: identities name slots in
// one table, and a second copy of a table would answer for objects it does not
// own.
static_assert(!std::is_copy_constructible_v<ObjectTable>);
static_assert(!std::is_move_constructible_v<ObjectTable>);

// FR-025 / contract C10: no shared-ownership smart pointer anywhere in the
// public surface. Creation yields an identity by value and resolution yields a
// borrowed raw pointer whose terms the header states; neither is a shared_ptr,
// and Core::Owned is unique ownership, which is what the repository's pointer
// conventions permit. The absence itself is checked mechanically by
// Tests/Architecture/verify-foundation-boundary.ps1 over the module's public
// headers; these assertions pin the shapes that absence has to hold.
using CreateResult = decltype(std::declval<ObjectTable&>().Create<Object>());
using ResolveResult = decltype(std::declval<ObjectTable&>().Resolve(ObjectId{}));
using ConstResolveResult = decltype(std::declval<const ObjectTable&>().Resolve(ObjectId{}));
using RegisterResult = decltype(std::declval<ObjectRuntime::ObjectControl>().Register(std::declval<Object&>()));
using DestroyResult = decltype(std::declval<ObjectTable&>().Destroy(ObjectId{}));
using AliveCountResult = decltype(std::declval<const ObjectTable&>().AliveCount());
static_assert(std::is_same_v<CreateResult, ObjectId>);
static_assert(std::is_same_v<RegisterResult, ObjectId>);
static_assert(std::is_same_v<ResolveResult, Object*>);
static_assert(std::is_same_v<ConstResolveResult, const Object*>);
static_assert(std::is_same_v<DestroyResult, bool>);
static_assert(std::is_same_v<AliveCountResult, std::size_t>);
static_assert(std::is_same_v<JetEngine::Core::Owned<Object>, std::unique_ptr<Object>>);


// ---------------------------------------------------------------------------
// Application input contract (feature 009, FR-021, contract C14).
// ---------------------------------------------------------------------------

namespace Application = JetEngine::Application;
using Application::InputButton;
using Application::InputButtonMask;
using Application::InputSnapshot;

// FR-021 fixes the snapshot's shape. Every field below has exactly one
// producer -- the private host's InputSampleAssembler -- and every consumer
// reads it as a plain value. Widening the snapshot is an architecture change
// under FR-022, not an implementation detail, so it must fail *here*, loudly,
// rather than compile quietly and leave the assembler silently not filling a
// new field. This is the same guard 008 applied to ClassInfo.
//
// ADR0014 supersedes the56-byte poll-only shape. Pin event layout/capacities
// and a bounded snapshot footprint, independently of its implementation.
static_assert(sizeof(InputSnapshot) <= 24 * 1024);
static_assert(sizeof(JetEngine::Application::InputEvent) == 64);
static_assert(JetEngine::Application::kInputEventCapacity == 256);
static_assert(JetEngine::Application::kInputContactCapacity == 10);
static_assert(alignof(InputSnapshot) == 8);
static_assert(std::is_standard_layout_v<InputSnapshot>);
static_assert(std::is_trivially_copyable_v<InputSnapshot>);
static_assert(std::is_trivially_destructible_v<InputSnapshot>);

// Presence and type of each declared field. A field that is renamed, removed,
// or retyped fails one of these; a field that is *added* fails the size pin
// above.
static_assert(std::is_same_v<decltype(InputSnapshot::sampleSequence), std::uint64_t>);
static_assert(std::is_same_v<decltype(InputSnapshot::down), InputButtonMask>);
static_assert(std::is_same_v<decltype(InputSnapshot::pressed), InputButtonMask>);
static_assert(std::is_same_v<decltype(InputSnapshot::released), InputButtonMask>);
static_assert(std::is_same_v<decltype(InputSnapshot::pointerX), float>);
static_assert(std::is_same_v<decltype(InputSnapshot::pointerY), float>);
static_assert(std::is_same_v<decltype(InputSnapshot::pointerDeltaX), float>);
static_assert(std::is_same_v<decltype(InputSnapshot::pointerDeltaY), float>);
static_assert(std::is_same_v<decltype(InputSnapshot::scrollDelta), float>);
static_assert(std::is_same_v<InputButtonMask, std::uint64_t>);

// The mask must keep holding every declared button, and the button set itself
// is part of the pinned shape: a fifteenth button changes what a saved
// binding table means and what every producer must fill.
static_assert(static_cast<std::uint8_t>(InputButton::Count) == 14);
static_assert(static_cast<std::uint8_t>(InputButton::Count) <= 64);

// The three readers are const, value-returning, and constexpr -- the snapshot
// lends nothing and computes nothing that could observe outside itself.
static_assert(std::is_same_v<decltype(std::declval<const InputSnapshot&>().IsDown(
                                 InputButton::W)),
                             bool>);
static_assert(std::is_same_v<decltype(std::declval<const InputSnapshot&>().WasPressed(
                                 InputButton::W)),
                             bool>);
static_assert(std::is_same_v<decltype(std::declval<const InputSnapshot&>().WasReleased(
                                 InputButton::W)),
                             bool>);

// A default-constructed snapshot is the defined "nothing happened" value that
// contract C12 requires a session to report before its first tick.
static_assert(InputSnapshot{}.sampleSequence == 0);
static_assert(InputSnapshot{}.down == 0);
static_assert(InputSnapshot{}.pressed == 0);
static_assert(InputSnapshot{}.released == 0);
static_assert(!InputSnapshot{}.IsDown(InputButton::W));
static_assert(!InputSnapshot{}.WasPressed(InputButton::W));
static_assert(!InputSnapshot{}.WasReleased(InputButton::W));

} // namespace

int main() {
    auto game = JetEngine::Sandbox::CreateSandboxGameInstance();
    return game ? 0 : 1;
}
