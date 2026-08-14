#include "SandboxGameInstance.h"

// Including the World contract here is itself part of the check: this target's
// include path has no GraphicsRHI, so if World's public headers ever pulled in
// a graphics device, frame, command-recording, or presentation-surface type,
// this file would stop compiling.
#include "EntityId.h"
#include "EntityTransform.h"
#include "World.h"

#include <cstddef>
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

} // namespace

int main() {
    auto game = JetEngine::Sandbox::CreateSandboxGameInstance();
    return game ? 0 : 1;
}
