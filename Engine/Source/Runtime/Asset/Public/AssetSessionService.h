#pragma once
// @je-contract: Docs/Architecture/Contracts/assets-and-resources.md | @je-adr: 0016, 0037
#include "ProjectContent.h"
#include <memory>
namespace JetEngine::Asset {
struct AssetScope final {
    std::uint64_t domain = 0;
    std::uint32_t index = UINT32_MAX, generation = 0;
    bool IsValid() const noexcept {
        return domain && index != UINT32_MAX && generation;
    }
};
struct AssetDemand final {
    std::uint64_t domain = 0;
    std::uint32_t index = UINT32_MAX, generation = 0;
    bool IsValid() const noexcept {
        return domain && index != UINT32_MAX && generation;
    }
};
enum class AssetRequestState : std::uint8_t { Pending, Ready, Failed, Cancelled };
struct AssetRequestStatus final {
    AssetRequestState state = AssetRequestState::Pending;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    // Service-owned immutable bytes. Borrow only while this demand and its
    // scope remain open; copied handles do not extend storage lifetime.
    const CookedPayloadView* payload = nullptr;
};
struct MaterialPackageStatus final {
    AssetRequestState state = AssetRequestState::Pending;
    Core::RuntimeResult result = Core::RuntimeResult::Success();
    CookedMaterialPackageDesc descriptor{};
    // Service-owned immutable bytes. Borrow only while this demand and its
    // scope remain open; copied handles do not extend storage lifetime.
    ByteView bytes{};
};
struct AssetServiceLimits final {
    ProjectContentLimits content;
    std::uint32_t demands = 1024, requests = 64, scopes = 32;
    std::uint32_t maxGeneration = UINT32_MAX;
};
struct AssetServiceStats final {
    std::uint64_t allocatedBytes = 0, peakBytes = 0, metadataBytes = 0, cacheHits = 0,
                  readBytes = 0;
    std::uint32_t demands = 0, requests = 0, scopes = 0, pending = 0;
};
enum class AssetRetentionReason : std::uint32_t {
    None = 0,
    LevelDemand = 1u << 0,
    Preparation = 1u << 1,
    Cancellation = 1u << 2,
    ReusableCache = 1u << 3,
    RetiringFailure = 1u << 4,
};
inline constexpr AssetRetentionReason operator|(AssetRetentionReason a,
                                                AssetRetentionReason b) noexcept {
    return static_cast<AssetRetentionReason>(static_cast<std::uint32_t>(a) |
                                             static_cast<std::uint32_t>(b));
}
inline constexpr AssetRetentionReason& operator|=(AssetRetentionReason& a,
                                                  AssetRetentionReason b) noexcept {
    return a = (a | b);
}
inline constexpr bool HasReason(std::uint32_t mask, AssetRetentionReason bit) noexcept {
    return (mask & static_cast<std::uint32_t>(bit)) != 0u;
}
inline constexpr bool HasReason(AssetRetentionReason mask, AssetRetentionReason bit) noexcept {
    return HasReason(static_cast<std::uint32_t>(mask), bit);
}
struct AssetRetentionEntry final {
    AssetId asset{};
    std::uint64_t generation = 0;
    std::uint32_t reasons = 0;
    std::uint32_t demands = 0;
    std::uint64_t currentBytes = 0;
    std::uint64_t pendingBytes = 0;
};
struct AssetRetentionObservation final {
    std::uint64_t session = 0, domain = 0;
    std::uint32_t reasons = 0;
    std::uint32_t entryCount = 0;
    std::array<AssetRetentionEntry, 64> entries{};
    std::uint64_t allocatedBytes = 0, metadataBytes = 0, pendingBytes = 0;
};
class AssetSessionService;
// Graphics-free scoped request seat. Borrowed until session shutdown, owner
// thread only. Closing scopes reject requests/reads but permit demand release.
class AssetAccess final {
public:
    AssetAccess() = default;
    Core::RuntimeResult Request(AssetId, AssetDemand&) const;
    Core::RuntimeResult Poll(AssetDemand, AssetRequestStatus&) const;
    Core::RuntimeResult Release(AssetDemand) const;
    Core::RuntimeResult Shader(ContentKey, CookedShaderVariant&) const;
    Core::RuntimeResult MaterialPackage(ContentKey, CookedMaterialPackageDesc&) const;
    Core::RuntimeResult RequestMaterialPackage(ContentKey, AssetDemand&) const;
    Core::RuntimeResult PollMaterialPackage(AssetDemand, MaterialPackageStatus&) const;
    Core::RuntimeResult ReleaseMaterialPackage(AssetDemand) const;
    AssetScope Scope() const noexcept {
        return scope_;
    }
    bool IsValid() const noexcept {
        return owner_ && scope_.IsValid();
    }
    bool IsOpen() const noexcept;
    Core::RuntimeResult Descriptor(AssetId, CookedPayloadDesc&) const;

private:
    friend class AssetSessionService;
    AssetSessionService* owner_ = nullptr;
    AssetScope scope_{};
};
// Runtime owns one service; injected IO outlives it. No worker receives a World
// pointer or invokes gameplay. Pump applies validated completions on the owner
// thread. Close/Drain await IO acknowledgement before session destruction.
class AssetSessionService final {
public:
    // Captured CPU bytes/metadata and result; no live service pointer on workers.
    class PreparationWork final {
    public:
        PreparationWork() = default;
        ~PreparationWork();
        PreparationWork(PreparationWork&&) noexcept;
        PreparationWork& operator=(PreparationWork&&) noexcept;
        struct MemoryRange {
            std::uintptr_t begin = 0;
            std::size_t size = 0;
            bool write = false;
        };
        std::array<MemoryRange, 8> Access() const noexcept;
        PreparationWork(const PreparationWork&) = delete;
        PreparationWork& operator=(const PreparationWork&) = delete;

    private:
        friend class AssetSessionService;
        struct Data;
        Data* data_ = nullptr;
        void Reset() noexcept;
    };
    Core::RuntimeResult CapturePreparation(PreparationWork&);
    static void Prepare(PreparationWork&);
    Core::RuntimeResult ApplyPreparation(PreparationWork&);

    AssetSessionService(IAssetByteSource*, std::uint64_t session, const ProjectContentDesc*,
                        AssetServiceLimits = {});
    ~AssetSessionService();
    Core::RuntimeResult Initialize();
    Core::RuntimeResult OpenScope(AssetScope&);
    Core::RuntimeResult BeginCloseScope(AssetScope);
    Core::RuntimeResult CloseScope(AssetScope);
    AssetAccess Access(AssetScope) noexcept;
    Core::RuntimeResult Pump(bool deferPreparation = false);
    Core::RuntimeResult Drain();
    Core::RuntimeResult TrimCache();
    Core::RuntimeResult BeginShutdown();
    Core::RuntimeResult Shutdown();
    AssetServiceStats Stats() const noexcept;
    Core::RuntimeResult ObserveRetention(AssetRetentionObservation&) const;

private:
    friend class AssetAccess;
    Core::RuntimeResult Request(AssetScope, AssetId, AssetDemand&);
    Core::RuntimeResult Poll(AssetScope, AssetDemand, AssetRequestStatus&);
    Core::RuntimeResult Release(AssetScope, AssetDemand);
    Core::RuntimeResult Shader(AssetScope, ContentKey, CookedShaderVariant&);
    Core::RuntimeResult MaterialPackage(AssetScope, ContentKey, CookedMaterialPackageDesc&) const;
    Core::RuntimeResult RequestMaterialPackage(AssetScope, ContentKey, AssetDemand&);
    Core::RuntimeResult PollMaterialPackage(AssetScope, AssetDemand, MaterialPackageStatus&) const;
    Core::RuntimeResult ReleaseMaterialPackage(AssetScope, AssetDemand);
    bool IsOpen(AssetScope) const noexcept;
    Core::RuntimeResult Descriptor(AssetScope, AssetId, CookedPayloadDesc&) const;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
