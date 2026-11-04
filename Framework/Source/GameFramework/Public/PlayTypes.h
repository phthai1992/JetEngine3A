#pragma once
#include "Core/Public/Math.h"
#include "ObjectId.h"
#include "AssetId.h"
#include "RuntimeResult.h"
#include <cstdint>
#include <string>

namespace JetEngine::GameFramework {
namespace Detail { class PlayAccessArena; class PlayWorldState; class PlaySessionAdapter; }
class PlayWorld;class PlayLevel;class PlayObject;

enum class PlayEndReason : std::uint8_t { None, Removed, LevelChanged, SessionEnded, StartupFailed, PrepareFailed, StartFailed, UpdateFailed, LevelUnloaded, LevelActivationFailed };
enum class PlayReferenceState : std::uint8_t { Pending, Ready, Ending, Expired };
enum class PlayRequestDisposition : std::uint8_t { Accepted, AlreadyEnding };

enum class PlayLevelState : std::uint8_t {Unloaded,Loading,Loaded,Activating,Active,Unloading,Failed};
struct PlayLevelRef final {std::uint64_t world=0,worldGeneration=0;std::uint32_t index=UINT32_MAX,generation=0;bool IsValid()const noexcept{return world&&worldGeneration&&index<16&&generation;}};
struct PlayLevelInstanceInfo final {Asset::AssetId worldAsset{},levelAsset{};std::array<char,65> key{};PlayLevelRef instance{};};
// Inert identity data. It neither resolves globally nor keeps a scope alive.
class PlayObjectRef final {
public:
    PlayObjectRef() = default;
    bool IsValid() const noexcept { return object_.IsValid() && world_ && worldGeneration_; }
    ObjectRuntime::ObjectId Object() const noexcept { return object_; }
    std::uint64_t WorldId() const noexcept { return world_; }
    std::uint64_t WorldGeneration() const noexcept { return worldGeneration_; }
    friend bool operator==(PlayObjectRef a, PlayObjectRef b) noexcept {
        return a.object_==b.object_ && a.world_==b.world_ && a.worldGeneration_==b.worldGeneration_;
    }
    friend bool operator!=(PlayObjectRef a, PlayObjectRef b) noexcept { return !(a==b); }
private:
    friend class Detail::PlayWorldState;
    std::uint32_t levelIndex_=UINT32_MAX,levelGeneration_=0;
    ObjectRuntime::ObjectId object_{};
    std::uint64_t world_=0, worldGeneration_=0;
};
struct PlayVisual final { Asset::AssetId mesh{}, material{}; };
enum class PlayVisualState : std::uint8_t { None, NotRequested, Loading, Ready, Failed, Unavailable };
struct PlayVisualStatus final {
    PlayVisualState state=PlayVisualState::None;
    Core::RuntimeResultCode code=Core::RuntimeResultCode::Success;
    std::uint32_t stage=0;
    std::uint64_t frame=0, deviceEpoch=0, surfaceGeneration=0;
};
struct PlaySpawnDesc final {
    Math::Transform transform=Math::Transform::identity();
    bool updateEnabled=false, visible=true;
    PlayVisual visual{};
};
struct PlayViewpoint final {
    PlayObjectRef object{};
    float verticalFovRadians=1.0f, nearPlane=0.1f, farPlane=1000.0f;
};
struct PlayLevelDesc final { std::string name="Startup"; };
struct PlayLimits final {
    std::uint32_t maxObjects=2048, maxPendingPreparations=2048, maxCommands=4096;
    std::uint32_t maxTypes=128, maxVisualTuples=64, maxScopeSlots=64;
    std::size_t metadataBytes=4*1024*1024, nativeObjectBytes=8*1024*1024, maxObjectBytes=64*1024;
    // Counter ceilings may be lowered for deterministic saturation fixtures.
    std::uint32_t maxScopeGeneration=UINT32_MAX;
    std::uint64_t maxInvocationEpoch=UINT64_MAX;
};
// Non-result fields are usable only on success. Failure never grants a borrow.
struct PlayRequestResult final {
    Core::RuntimeResult result=Core::RuntimeResult::Success();
    PlayRequestDisposition disposition=PlayRequestDisposition::Accepted;
    explicit operator bool() const noexcept { return result.Succeeded(); }
};
struct PlayCreateResult final {
    Core::RuntimeResult result=Core::RuntimeResult::Success(); PlayObjectRef object{};
    explicit operator bool() const noexcept { return result.Succeeded(); }
};
struct PlayInspectResult final {
    Core::RuntimeResult result=Core::RuntimeResult::Success(); PlayObjectRef object{};
    PlayReferenceState state=PlayReferenceState::Expired;
    explicit operator bool() const noexcept { return result.Succeeded(); }
};
namespace Detail {
// Layout-only payload, held privately by issued values. No public operation
// accepts a caller-created key. Copying a view allocates no validation state.
struct AccessKey final {
    PlayAccessArena* arena=nullptr;
    std::uint32_t slot=UINT32_MAX, generation=0;
    std::uint64_t domain=0, world=0, worldGeneration=0, epoch=0;
    bool cleanup=false;
};
}
} // namespace JetEngine::GameFramework
