#pragma once
#include "AssetId.h"
#include "LevelId.h"
#include "RuntimeResult.h"
namespace JetEngine::Asset {struct ProjectContentDesc;}
namespace JetEngine::EngineRuntime {
enum class WorldStartupPolicy : std::uint8_t {Eager,Deferred};
enum class StartupState : std::uint8_t {Preparing,Ready,Failed};
enum class LevelActualState : std::uint8_t {Unloaded,Loading,Loaded,Activating,Active,Unloading,Failed};
enum class LevelTarget : std::uint8_t {Unloaded,Loaded,Active};
enum class ContentOperationState : std::uint8_t {Queued,Running,Succeeded,Failed,Cancelled};
// Non-owning values, qualified by the session/open attempt and declared slot.
// They never expose apply/close authority and never wrap/rebind after eviction.
struct ContentOperationId {std::uint64_t domain=0,world=0,attempt=0;std::uint32_t slot=UINT32_MAX,generation=0;bool IsValid()const noexcept{return domain&&attempt&&generation;}};
struct LevelOperationStatus {ContentOperationId operation{};LevelActualState actual=LevelActualState::Unloaded;LevelTarget target=LevelTarget::Unloaded;ContentOperationState state=ContentOperationState::Queued;Core::RuntimeResultCode code=Core::RuntimeResultCode::Success;};
struct LevelPreparationRequest {ContentOperationId operation{};Asset::AssetId world{},level{};LevelTarget target=LevelTarget::Active;};
struct SourceResourceRequirements {std::uint64_t planBytes=0;};
struct SourceBootOptions {Asset::AssetId world{};WorldStartupPolicy policy=WorldStartupPolicy::Eager;const Asset::ProjectContentDesc* catalog=nullptr;};
struct InitialLevelDesc {std::array<char,65> key{};Asset::AssetId asset{};bool required=false;};
struct InitialLevelSet {std::array<InitialLevelDesc,16> levels{};std::uint32_t count=0;};
struct StartupStatus {StartupState state=StartupState::Preparing;Asset::AssetId world{};Core::RuntimeResultCode code=Core::RuntimeResultCode::Success;};
}
