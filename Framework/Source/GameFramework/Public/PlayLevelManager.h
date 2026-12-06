#pragma once
// @je-contract: Docs/Architecture/Contracts/level-management.md | @je-adr: 0025, 0026, 0040
#include "PlayLevel.h"
#include <string_view>
namespace JetEngine::GameFramework {
// Non-owning application-root borrow, valid only in the issuing outer callback.
// Reacquire each invocation; retain inert request IDs and copied observations.
// Copies allocate/pin nothing. Use after application-root destruction is unsupported.
class PlayLevelManager final {
    friend class Detail::PlaySessionAdapter;
    friend class Detail::PlayWorldState;

public:
    PlayLevelManager() = default;
    PlayContentResult OpenLevel(Asset::AssetId) const;
    Core::RuntimeResult ResolveLevelSlot(std::string_view slotKey, Asset::AssetId& outId) const;
    PlayContentResult LoadStreamLevel(Asset::AssetId) const;
    PlayContentResult LoadStreamLevel(std::string_view slotKey) const;
    PlayContentResult PreloadStreamLevel(Asset::AssetId) const;
    PlayContentResult PreloadStreamLevel(std::string_view slotKey) const;
    PlayContentResult UnloadStreamLevel(Asset::AssetId) const;
    PlayContentResult UnloadStreamLevel(std::string_view slotKey) const;
    Core::RuntimeResult LevelStatus(Asset::AssetId, PlayLevelStatus&) const;
    Core::RuntimeResult LevelStatus(std::string_view slotKey, PlayLevelStatus&) const;
    Core::RuntimeResult RequestStatus(PlayContentRequestId, PlayLevelStatus&) const;
    Core::RuntimeResult StartupStatus(PlayStartupStatus&) const;
    Core::RuntimeResult GetLevel(Asset::AssetId, PlayLevel&) const;
    Core::RuntimeResult GetLevel(std::string_view slotKey, PlayLevel&) const;
    Core::RuntimeResult GetPersistentLevel(PlayLevel&) const;
    Core::RuntimeResult SetLevelVisible(Asset::AssetId, bool) const;
    Core::RuntimeResult SetLevelVisible(std::string_view slotKey, bool visible) const;
    [[nodiscard]] bool IsLevelReady(Asset::AssetId id,
                                    bool requireVisualReady = true) const noexcept;
    [[nodiscard]] bool IsLevelReady(std::string_view slotKey,
                                    bool requireVisualReady = true) const noexcept;
    Core::RuntimeResult ContentStatistics(PlayContentStatistics&) const;
    Core::RuntimeResult ContentRetention(PlayContentRetention&) const;
    Core::RuntimeResult TrimContentCache() const;

private:
    Detail::PlaySessionAdapter* Resolve(Core::RuntimeResult&, bool requireWorld = false,
                                        bool denyCandidate = false) const;
    Core::RuntimeResult ValidateAsset(const Detail::PlaySessionAdapter&, Asset::AssetId) const;
    Core::RuntimeResult FindSlot(const Detail::PlaySessionAdapter&, Asset::AssetId,
                                 std::uint32_t&) const;
    PlayLevelRef CurrentCeiling(const Detail::PlaySessionAdapter&) const noexcept;
    bool AllowsTarget(const Detail::PlaySessionAdapter&, Asset::AssetId) const noexcept;
    PlayContentResult RequestStream(Asset::AssetId, PlayLevelState) const;
    Detail::AccessKey key_{};
    ObjectRuntime::ObjectId issuer_{}, getter_{};
    PlayLevelRef ceiling_{};
    bool denied_ = true;
};
}
