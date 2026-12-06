#include "PlayLevelManager.h"
#include "PlayInternalAccess.h"
#include "PlaySessionAdapter.h"
#include "EngineRuntime.h"
namespace JetEngine::GameFramework {
namespace {
using Code = Core::RuntimeResultCode;
Core::RuntimeResult Fail(Code code) {
    return Detail::PlayAccessArena::Result(code, "Play.LevelManager");
}
Core::RuntimeResult UnsupportedMode() {
    return Core::RuntimeResult::Failure(
        Code::Unsupported, "Play.LevelManager",
        "Level-centric management requires a Level-root package; migrate source and recook explicitly.",
        Core::RuntimeResultSeverity::Recoverable);
}
bool SameLevel(PlayLevelRef a, PlayLevelRef b) {
    return a.world == b.world && a.worldGeneration == b.worldGeneration && a.index == b.index &&
           a.generation == b.generation;
}
PlayContentResult Receipt(const Core::RuntimeResult& result,
                          const EngineRuntime::LevelRequestReceipt& receipt) {
    if (!result)
        return {result};
    auto id = receipt.operation;
    return {result,
            {id.domain, id.world, id.attempt, id.slot, id.generation},
            static_cast<PlayContentDisposition>(receipt.disposition)};
}
}
PlayLevelManager PlayGame::GetLevelManager() const noexcept {
    return owner_ ? owner_->IssuedManager() : PlayLevelManager{};
}
PlayLevelManager PlayObject::GetLevelManager() const noexcept {
    return owner_ ? owner_->ActorManager(*this) : PlayLevelManager{};
}
PlayLevelManager
Detail::PlaySessionAdapter::IssuedManager(ObjectRuntime::ObjectId extra) const noexcept {
    PlayLevelManager out;
    if (!arena_.OnOwnerThread())
        return out;
    const auto origin = arena_.Origin();
    auto* scope = arena_.OwnedSlot(origin.key);
    if (!scope || !scope->active || scope->session != this)
        return out;
    out.key_ = arena_.Capture(origin.key);
    out.issuer_ = origin.issuer.owner;
    out.getter_ = extra;
    const auto stage = scope->stage == Stage::Visitor ? scope->baseStage : scope->stage;
    out.denied_ = stage != Stage::LevelSetup && stage != Stage::Prepare && stage != Stage::Start &&
                  stage != Stage::GameFrame && stage != Stage::Update;
    out.ceiling_ = out.CurrentCeiling(*this);
    return out;
}
PlayLevelManager Detail::PlayWorldState::ActorManager(const PlayObject& object) const noexcept {
    if (!arena_.OnOwnerThread() || !arena_.Origin().key.arena || PlayInternalAccess::Owner(object) != this ||
        PlayInternalAccess::RecordIndex(object) >= limits_.maxObjects)
        return {};
    const auto& record = records_[PlayInternalAccess::RecordIndex(object)];
    return adapter_->IssuedManager(record.id);
}
PlayLevelRef
PlayLevelManager::CurrentCeiling(const Detail::PlaySessionAdapter& adapter) const noexcept {
    const auto& world = adapter.world_;
    if (!world.native_)
        return {};
    auto* scope = key_.arena->OwnedSlot(key_);
    if (!scope)
        return {};
    if (scope->ceilingSlot != UINT32_MAX) {
        for (const auto& key : world.levelKeys_)
            if (key.slot == scope->ceilingSlot) {
                auto* level = key_.arena->OwnedSlot(key);
                if (level)
                    return {world.key_.world, world.key_.worldGeneration, level->levelIndex,
                            level->levelGeneration};
            }
    }
    if (!world.ready_) {
        auto id = world.native_->PersistentLevel();
        return {world.key_.world, world.key_.worldGeneration, id.index, id.generation};
    }
    return {};
}
bool PlayLevelManager::AllowsTarget(const Detail::PlaySessionAdapter& adapter,
                                    Asset::AssetId asset) const noexcept {
    const auto current = CurrentCeiling(adapter);
    for (const auto ceiling : {ceiling_, current})
        if (ceiling.IsValid()) {
            bool own = false;
            for (const auto& info : adapter.levelInfo_)
                if (SameLevel(info.instance, ceiling) && info.levelAsset == asset)
                    own = true;
            if (!own)
                return false;
        }
    return true;
}
Detail::PlaySessionAdapter* PlayLevelManager::Resolve(Core::RuntimeResult& result,
                                                      bool requireWorld, bool denyCandidate) const {
    if (!key_.arena) {
        result = Fail(Code::InvalidArgument);
        return nullptr;
    }
    Detail::ScopeSlot* scope = nullptr;
    auto code = key_.arena->CheckManagerEpoch(key_, &scope);
    if (code != Code::Success) {
        result = Fail(code);
        return nullptr;
    }
    auto* adapter = scope->session;
    if (!adapter) {
        result = Fail(Code::Cancelled);
        return nullptr;
    }
    auto& world = adapter->world_;
    auto live = [&](ObjectRuntime::ObjectId id) {
        if (!id.IsValid())
            return true;
        if (!world.native_ || world.key_.world != key_.world ||
            world.key_.worldGeneration != key_.worldGeneration)
            return false;
        Detail::IssuerIdentity owner;
        owner.kind = Detail::IssuerKind::Owner;
        owner.owner = id;
        return world.ValidateIssuer(owner);
    };
    if (!live(issuer_) || !live(getter_) ||
        (ceiling_.IsValid() &&
         (!world.native_ || !world.native_->IsLevelOpen(world.NativeLevel(ceiling_))))) {
        result = Fail(Code::Cancelled);
        return nullptr;
    }
    if (denied_) {
        result = Fail(Code::InvalidTransition);
        return nullptr;
    }
    code = key_.arena->CheckCode(key_, Detail::Operation::RequestLevel);
    if (code != Code::Success) {
        result = Fail(code);
        return nullptr;
    }
    if (!world.engine_) {
        result = Fail(Code::Cancelled);
        return nullptr;
    }
    if (requireWorld && !world.native_) {
        result = Fail(Code::InvalidTransition);
        return nullptr;
    }
    if (denyCandidate && (ceiling_.IsValid() || CurrentCeiling(*adapter).IsValid())) {
        result = Fail(Code::InvalidTransition);
        return nullptr;
    }
    result = Core::RuntimeResult::Success();
    return adapter;
}
Core::RuntimeResult PlayLevelManager::ValidateAsset(const Detail::PlaySessionAdapter& adapter,
                                                    Asset::AssetId asset) const {
    if (!asset.IsValid())
        return Fail(Code::InvalidArgument);
    const auto* catalog = adapter.world_.content_;
    if (!catalog)
        return UnsupportedMode();
    for (const auto& file : catalog->Files())
        if (file.payload.id == asset)
            return file.payload.kind == Asset::AssetKind::LevelDocument
                       ? Core::RuntimeResult::Success()
                       : Fail(Code::InvalidArgument);
    return Fail(Code::NotFound);
}
Core::RuntimeResult PlayLevelManager::FindSlot(const Detail::PlaySessionAdapter& adapter,
                                               Asset::AssetId asset, std::uint32_t& slot) const {
    for (std::uint32_t i = 0; i < 16; ++i)
        if (adapter.levelInfo_[i].levelAsset == asset && adapter.levelInfo_[i].instance.IsValid()) {
            slot = i;
            return Core::RuntimeResult::Success();
        }
    return Fail(Code::NotFound);
}
PlayContentResult PlayLevelManager::OpenLevel(Asset::AssetId asset) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result);
    if (!adapter)
        return {result};
    result = ValidateAsset(*adapter, asset);
    if (!result)
        return {result};
    if (!adapter->content_ ||
        adapter->boot_.rootKind != EngineRuntime::ContentRootKind::LevelDocument)
        return {UnsupportedMode()};
    EngineRuntime::LevelRequestReceipt receipt;
    result = adapter->world_.engine_->RequestOpenLevel(asset, receipt);
    return Receipt(result, receipt);
}
PlayContentResult PlayLevelManager::RequestStream(Asset::AssetId asset,
                                                  PlayLevelState target) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return {result};
    result = ValidateAsset(*adapter, asset);
    if (!result)
        return {result};
    if (!adapter->content_ ||
        adapter->boot_.rootKind != EngineRuntime::ContentRootKind::LevelDocument)
        return {UnsupportedMode()};
    EngineRuntime::LevelRequestReceipt receipt;
    const auto native = target == PlayLevelState::Active   ? EngineRuntime::LevelTarget::Active
                        : target == PlayLevelState::Loaded ? EngineRuntime::LevelTarget::Loaded
                                                           : EngineRuntime::LevelTarget::Unloaded;
    result = adapter->world_.engine_->RequestStreamLevel(asset, native, receipt);
    return Receipt(result, receipt);
}
PlayContentResult PlayLevelManager::LoadStreamLevel(Asset::AssetId asset) const {
    return RequestStream(asset, PlayLevelState::Active);
}
PlayContentResult PlayLevelManager::PreloadStreamLevel(Asset::AssetId asset) const {
    return RequestStream(asset, PlayLevelState::Loaded);
}
PlayContentResult PlayLevelManager::UnloadStreamLevel(Asset::AssetId asset) const {
    return RequestStream(asset, PlayLevelState::Unloaded);
}
Core::RuntimeResult PlayLevelManager::ResolveLevelSlot(std::string_view slotKey,
                                                       Asset::AssetId& outId) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return result;
    if (!adapter->world_.streaming_)
        return Fail(Code::Unsupported);
    if (slotKey.empty() || slotKey.size() > 64)
        return Fail(Code::InvalidArgument);
    const auto& set = adapter->activeDeclarations_;
    for (std::uint32_t i = 0; i < set.count; ++i) {
        if (slotKey == set.levels[i].key.data()) {
            if (!set.levels[i].asset.IsValid())
                return Fail(Code::NotFound);
            outId = set.levels[i].asset;
            return Core::RuntimeResult::Success();
        }
    }
    return Fail(Code::NotFound);
}
PlayContentResult PlayLevelManager::LoadStreamLevel(std::string_view slotKey) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return {result};
    if (adapter->boot_.rootKind == EngineRuntime::ContentRootKind::WorldDocument)
        return adapter->world_.RequestContent(slotKey, EngineRuntime::LevelTarget::Active);
    Asset::AssetId id{};
    result = ResolveLevelSlot(slotKey, id);
    return result ? LoadStreamLevel(id) : PlayContentResult{result};
}
PlayContentResult PlayLevelManager::PreloadStreamLevel(std::string_view slotKey) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return {result};
    if (adapter->boot_.rootKind == EngineRuntime::ContentRootKind::WorldDocument)
        return adapter->world_.RequestContent(slotKey, EngineRuntime::LevelTarget::Loaded);
    Asset::AssetId id{};
    result = ResolveLevelSlot(slotKey, id);
    return result ? PreloadStreamLevel(id) : PlayContentResult{result};
}
PlayContentResult PlayLevelManager::UnloadStreamLevel(std::string_view slotKey) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return {result};
    if (adapter->boot_.rootKind == EngineRuntime::ContentRootKind::WorldDocument)
        return adapter->world_.RequestContent(slotKey, EngineRuntime::LevelTarget::Unloaded);
    Asset::AssetId id{};
    result = ResolveLevelSlot(slotKey, id);
    return result ? UnloadStreamLevel(id) : PlayContentResult{result};
}
Core::RuntimeResult PlayLevelManager::LevelStatus(Asset::AssetId asset,
                                                  PlayLevelStatus& out) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return result;
    result = ValidateAsset(*adapter, asset);
    if (!result)
        return result;
    return adapter->world_.AssetContentStatus(asset, out);
}
Core::RuntimeResult PlayLevelManager::LevelStatus(std::string_view slotKey,
                                                  PlayLevelStatus& out) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return result;
    if (adapter->boot_.rootKind == EngineRuntime::ContentRootKind::WorldDocument)
        return adapter->world_.ContentStatus(slotKey, out);
    Asset::AssetId id{};
    result = ResolveLevelSlot(slotKey, id);
    return result ? LevelStatus(id, out) : result;
}
Core::RuntimeResult PlayLevelManager::RequestStatus(PlayContentRequestId id,
                                                    PlayLevelStatus& out) const {
    auto r = Core::RuntimeResult::Success();
    auto* adapter = Resolve(r);
    return adapter ? adapter->RequestStatus(id, out) : r;
}
Core::RuntimeResult PlayLevelManager::StartupStatus(PlayStartupStatus& out) const {
    auto r = Core::RuntimeResult::Success();
    auto* adapter = Resolve(r);
    return adapter ? adapter->StartupStatus(out) : r;
}
Core::RuntimeResult PlayLevelManager::ContentStatistics(PlayContentStatistics& out) const {
    auto r = Core::RuntimeResult::Success();
    auto* adapter = Resolve(r);
    return adapter ? adapter->ContentStatistics(out) : r;
}
Core::RuntimeResult PlayLevelManager::ContentRetention(PlayContentRetention& out) const {
    auto r = Core::RuntimeResult::Success();
    auto* adapter = Resolve(r);
    return adapter ? adapter->ContentRetention(out) : r;
}
Core::RuntimeResult PlayLevelManager::GetLevel(Asset::AssetId asset, PlayLevel& out) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return result;
    if (!AllowsTarget(*adapter, asset))
        return Fail(Code::InvalidTransition);
    result = ValidateAsset(*adapter, asset);
    if (!result)
        return result;
    std::uint32_t slot = 0;
    result = FindSlot(*adapter, asset, slot);
    if (!result)
        return result;
    auto& world = adapter->world_;
    auto id = world.NativeLevel(adapter->levelInfo_[slot].instance);
    if (!id.IsValid() || !world.native_->IsLevelOpen(id))
        return Fail(Code::NotFound);
    out = world.LevelView(id, key_);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayLevelManager::GetPersistentLevel(PlayLevel& out) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return result;
    auto& world = adapter->world_;
    auto id = world.native_->PersistentLevel();
    PlayLevelRef ref{world.key_.world, world.key_.worldGeneration, id.index, id.generation};
    for (const auto ceiling : {ceiling_, CurrentCeiling(*adapter)})
        if (ceiling.IsValid() && !SameLevel(ceiling, ref))
            return Fail(Code::InvalidTransition);
    if (!id.IsValid() || !world.native_->IsLevelOpen(id))
        return Fail(Code::NotFound);
    out = world.LevelView(id, key_);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PlayLevelManager::SetLevelVisible(Asset::AssetId asset, bool visible) const {
    PlayLevel level;
    auto r = GetLevel(asset, level);
    return r ? level.SetVisible(visible) : r;
}
Core::RuntimeResult PlayLevelManager::GetLevel(std::string_view slotKey, PlayLevel& out) const {
    auto result = Core::RuntimeResult::Success();
    auto* adapter = Resolve(result, true);
    if (!adapter)
        return result;
    if (adapter->boot_.rootKind == EngineRuntime::ContentRootKind::WorldDocument) {
        std::uint32_t slot = 0;
        result = adapter->world_.DeclaredSlot(slotKey, slot);
        if (!result)
            return result;
        const auto asset = adapter->levelInfo_[slot].levelAsset;
        if (asset.IsValid() && !AllowsTarget(*adapter, asset))
            return Fail(Code::InvalidTransition);
        auto& world = adapter->world_;
        const auto id = world.NativeLevel(adapter->levelInfo_[slot].instance);
        if (!id.IsValid() || !world.native_->IsLevelOpen(id))
            return Fail(Code::NotFound);
        out = world.LevelView(id, key_);
        return Core::RuntimeResult::Success();
    }
    Asset::AssetId id{};
    result = ResolveLevelSlot(slotKey, id);
    return result ? GetLevel(id, out) : result;
}
Core::RuntimeResult PlayLevelManager::SetLevelVisible(std::string_view slotKey,
                                                      bool visible) const {
    PlayLevel level;
    auto r = GetLevel(slotKey, level);
    return r ? level.SetVisible(visible) : r;
}
bool PlayLevelManager::IsLevelReady(Asset::AssetId id, bool requireVisualReady) const noexcept {
    PlayLevelStatus status;
    if (!LevelStatus(id, status))
        return false;
    if (status.code != Core::RuntimeResultCode::Success)
        return false;
    return requireVisualReady
               ? status.actual == PlayLevelState::Active
               : (status.actual == PlayLevelState::Active ||
                  status.actual == PlayLevelState::Loaded);
}
bool PlayLevelManager::IsLevelReady(std::string_view slotKey,
                                    bool requireVisualReady) const noexcept {
    PlayLevelStatus status;
    if (!LevelStatus(slotKey, status))
        return false;
    if (status.code != Core::RuntimeResultCode::Success)
        return false;
    return requireVisualReady
               ? status.actual == PlayLevelState::Active
               : (status.actual == PlayLevelState::Active ||
                  status.actual == PlayLevelState::Loaded);
}
Core::RuntimeResult PlayLevelManager::TrimContentCache() const {
    auto r = Core::RuntimeResult::Success();
    auto* adapter = Resolve(r, true, true);
    return adapter ? adapter->world_.engine_->TrimContentCache() : r;
}
}
