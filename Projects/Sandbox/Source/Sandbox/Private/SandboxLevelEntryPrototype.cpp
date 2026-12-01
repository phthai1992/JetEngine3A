// Independent non-shipping v1 provider. No SceneFramework Private headers,
// shared production provider, World body or native World construction.
#include "SandboxLevelEntryPrototype.h"
#include "WorldTypeRegistry.h"
#include <cstring>
#include <cstdio>
#include <cmath>
namespace JetEngine::Sandbox {
Core::RuntimeResult RegisterSandboxContentTypes(SceneFramework::WorldTypeRegistry&);
Core::Owned<GameFramework::PlayGame> CreateSandboxLevelStreamingGame();
namespace {
namespace R = EngineRuntime;
namespace G = GameFramework;
namespace S = SceneFramework;
using EntryWitness = SandboxEntryWitness;
class SandboxPlan {
public:
    explicit SandboxPlan(S::PlanPool& pool) : storage(pool) {
    }
    Core::RuntimeResult Decode(const Asset::CookedPayloadView& payload,
                               const Asset::ProjectContentDesc& catalog,
                               const S::WorldTypeRegistry& types) {
        S::LevelDocument checked;
        auto r = S::DecodeCookedLevel(payload, catalog, checked);
        if (!r)
            return r;
        auto chunk = payload.chunks[0];
        void* copy = nullptr;
        r = storage.Allocate(std::size_t(chunk.length), alignof(std::max_align_t), copy);
        if (!r)
            return r;
        std::memcpy(copy, payload.bytes.data + chunk.offset, std::size_t(chunk.length));
        S::WorldValue body;
        r = S::DecodeWorldValue({static_cast<const std::uint8_t*>(copy), std::size_t(chunk.length)},
                                body);
        if (r)
            r = S::DecodeLevelDocument(body, doc);
        if (!r)
            return r;
        if (doc.objects.Size() > 2048)
            return S::DocumentError("Sandbox proof object cap",
                                    Core::RuntimeResultCode::CapacityExceeded);
        if (doc.objects.Size()) {
            void* block = nullptr;
            r = storage.Allocate(sizeof(Object) * doc.objects.Size(), alignof(Object), block);
            if (!r)
                return r;
            objects = static_cast<Object*>(block);
        }
        for (unsigned i = 0; i < doc.objects.Size(); ++i) {
            auto& object = *new (objects + i) Object{};
            r = S::DecodeLevelObject(doc.objects.At(i), object.source);
            if (r)
                r = types.Decode(object.source, doc, storage, object.codec, object.config);
            if (!r)
                return r;
            const auto bytes = object.codec->type->size;
            if (bytes > 64 * 1024 || bytes > 8 * 1024 * 1024 - nativeBytes)
                return S::DocumentError("Sandbox proof native admission",
                                        Core::RuntimeResultCode::CapacityExceeded);
            nativeBytes += bytes;
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Populate(G::PlayLevel level, unsigned slot, EntryWitness& witness) {
        for (unsigned i = 0; i < doc.objects.Size(); ++i) {
            const auto& object = objects[i];
            auto made = object.codec->construct(level, object.source.spawn, object.config);
            if (!made)
                return made.result;
            ++witness.constructed;
            if (i == 0) {
                if (!slot) {
                    witness.main = made.object;
                    witness.mainView = level;
                } else
                    witness.stream = made.object;
            }
            if (object.source.type == "sandbox.saved_mover")
                object.source.data.Get("speed").Number(witness.speed);
        }
        return Core::RuntimeResult::Success();
    }
    S::LevelDocument doc{};
    std::size_t nativeBytes = 0;

private:
    struct Object {
        S::LevelObject source{};
        const S::WorldTypeCodec* codec = nullptr;
        const void* config = nullptr;
    };
    S::PlanDecodeContext storage;
    Object* objects = nullptr;
};
class SandboxEntryProvider final : public G::IPlayLevelContentSession {
public:
    SandboxEntryProvider(G::PlayPlanStorage storage, const Asset::ProjectContentDesc& catalog,
                         const S::WorldTypeRegistry& types, EntryWitness& witness)
        : catalog_(catalog), types_(types), pool_(storage), w_(witness) {
    }
    Core::RuntimeResult Configure(G::PlayTypeRegistry& types) override {
        ++w_.configured;
        for (unsigned n = 0; n < types_.Count(); ++n) {
            auto r = types.RegisterClass(*types_.At(n).type);
            if (!r)
                return r;
        }
        return Core::RuntimeResult::Success();
    }
    std::string_view WorldName() const noexcept override {
        return "Sandbox direct v1 Level proof";
    }
    R::InitialLevelSet InitialLevels() const noexcept override {
        return opening_.IsValid() ? pending_ : committed_;
    }
    Core::RuntimeResult PrepareOpening(const R::ContentOpeningRequest& request,
                                       Asset::AssetAccess access,
                                       R::LevelOperationStatus& status) override {
        if (!request.IsValid() || request.rootKind != R::ContentRootKind::LevelDocument)
            return S::DocumentError("Sandbox proof tagged root");
        if (!opening_.IsValid()) {
            pending_ = {};
            pending_.levels[0].asset = request.level;
            pending_.levels[0].required = true;
            std::strcpy(pending_.levels[0].key.data(), "persistent");
            pending_.count = 1;
            bool included = false;
            for (const auto& file : catalog_.Files())
                if (file.payload.kind == Asset::AssetKind::LevelDocument) {
                    if (file.payload.id == request.level) {
                        included = true;
                        continue;
                    }
                    if (pending_.count == 16)
                        return S::DocumentError("Sandbox fixed proof slots",
                                                Core::RuntimeResultCode::CapacityExceeded);
                    auto& entry = pending_.levels[pending_.count++];
                    entry.asset = file.payload.id;
                    std::snprintf(entry.key.data(), entry.key.size(), "proof_%u",
                                  pending_.count - 1);
                }
            if (!included)
                return S::DocumentError("Sandbox proof included main",
                                        Core::RuntimeResultCode::NotFound);
            opening_ = request.operation;
            w_.set = pending_;
        }
        if (opening_ != request.operation || pending_.levels[0].asset != request.level)
            return S::DocumentError("Sandbox proof opening attempt");
        return Prepare(request.operation, request.level, 0, access, status);
    }
    R::GameCleanupResult FinishOpening(const R::ContentOpeningRequest& request,
                                       bool committed) override {
        if (request.operation != opening_)
            return {};
        auto dropped = Drop(request.operation);
        if (!dropped.releaseReady)
            return dropped;
        if (committed)
            committed_ = pending_;
        pending_ = {};
        opening_ = {};
        return dropped;
    }
    Core::RuntimeResult PrepareLevel(const G::PlayContentAttempt& request,
                                     Asset::AssetAccess access,
                                     R::LevelOperationStatus& status) override {
        auto slot = request.operation.slot;
        if (request.rootKind != R::ContentRootKind::LevelDocument || request.world.IsValid() ||
            !request.operation.world || !slot || slot >= committed_.count ||
            committed_.levels[slot].asset != request.level)
            return S::DocumentError("Sandbox fixed entry qualification");
        return Prepare(request.operation, request.level, slot, access, status);
    }
    R::GameCleanupResult ReleaseLevel(R::ContentOperationId id) override {
        return Drop(id);
    }
    Core::RuntimeResult HoldLevel(std::uint32_t slot, Asset::AssetAccess access) override {
        auto* owner = ForSlot(slot);
        auto set = InitialLevels();
        if (!owner || !owner->plan || slot >= set.count)
            return S::DocumentError("Sandbox resident proof plan");
        ReleaseResident(slot);
        auto& resident = resident_[slot];
        resident.access = access;
        auto r = access.Request(set.levels[slot].asset, resident.demands[0]);
        for (unsigned i = 0; r && i < owner->plan->doc.dependencyCount; ++i)
            r = access.Request(owner->plan->doc.dependencies[i], resident.demands[i + 1]);
        return r;
    }
    void ReleaseResident(std::uint32_t slot) noexcept override {
        if (slot >= 16)
            return;
        auto& r = resident_[slot];
        for (auto& d : r.demands)
            if (d.IsValid()) {
                (void)r.access.Release(d);
                d = {};
            }
        r = {};
    }
    Core::RuntimeResult PopulationRequirements(std::uint32_t slot, std::uint32_t& count,
                                               std::size_t& bytes) const override {
        auto* p = ForSlot(slot);
        if (!p || !p->plan)
            return S::DocumentError("Sandbox population proof plan");
        count = p->plan->doc.objects.Size();
        bytes = p->plan->nativeBytes;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Populate(std::uint32_t slot, G::PlayLevel level,
                                 G::PlayViewpoint&) override {
        auto* p = ForSlot(slot);
        return p && p->plan ? p->plan->Populate(level, slot, w_)
                            : S::DocumentError("Sandbox missing proof population");
    }
    R::ContentMemoryStatistics ContentMemory() const noexcept override {
        R::ContentMemoryStatistics m;
        m.planReserved = 4 * 1024 * 1024;
        m.planCurrent = pool_.UsedBytes();
        m.planPeak = pool_.PeakBytes();
        for (const auto& p : owners_)
            if (p.id.IsValid())
                ++m.retainedOwners;
        return m;
    }
    R::GameCleanupResult CloseChecked() override {
        for (auto& p : owners_)
            if (p.id.IsValid()) {
                auto r = Drop(p.id);
                if (!r.releaseReady)
                    return r;
            }
        for (unsigned n = 0; n < 16; ++n)
            ReleaseResident(n);
        return {};
    }

private:
    struct Owner {
        R::ContentOperationId id{};
        unsigned slot = UINT32_MAX;
        Asset::AssetAccess access{};
        Asset::AssetDemand demand{};
        std::array<Asset::AssetDemand, 64> dependencies{};
        Core::Owned<SandboxPlan> plan;
    };
    struct Resident {
        Asset::AssetAccess access{};
        std::array<Asset::AssetDemand, 65> demands{};
    };
    Owner* ForSlot(unsigned slot) {
        for (auto& p : owners_)
            if (p.id.IsValid() && p.slot == slot)
                return &p;
        return nullptr;
    }
    const Owner* ForSlot(unsigned slot) const {
        for (auto& p : owners_)
            if (p.id.IsValid() && p.slot == slot)
                return &p;
        return nullptr;
    }
    Core::RuntimeResult Prepare(R::ContentOperationId id, Asset::AssetId asset, unsigned slot,
                                Asset::AssetAccess access, R::LevelOperationStatus& status) {
        Owner* owner = nullptr;
        for (auto& p : owners_)
            if (p.id == id)
                owner = &p;
        if (!owner)
            for (auto& p : owners_)
                if (!p.id.IsValid()) {
                    owner = &p;
                    p.id = id;
                    p.slot = slot;
                    p.access = access;
                    break;
                }
        if (!owner)
            return S::DocumentError("Sandbox four-owner proof bound",
                                    Core::RuntimeResultCode::CapacityExceeded);
        const auto old = owner->access.Scope(), fresh = access.Scope();
        if (old.domain != fresh.domain || old.index != fresh.index ||
            old.generation != fresh.generation)
            return S::DocumentError("Sandbox proof scope");
        status.operation = id;
        status.actual = R::LevelActualState::Loading;
        if (!owner->plan) {
            if (!owner->demand.IsValid()) {
                auto r = access.Request(asset, owner->demand);
                if (!r)
                    return r;
            }
            Asset::AssetRequestStatus polled;
            auto r = access.Poll(owner->demand, polled);
            if (!r)
                return r;
            if (polled.state == Asset::AssetRequestState::Pending)
                return Core::RuntimeResult::Success();
            if (polled.state != Asset::AssetRequestState::Ready)
                return S::DocumentError("Sandbox proof bytes");
            auto plan = std::make_unique<SandboxPlan>(pool_);
            r = plan->Decode(*polled.payload, catalog_, types_);
            if (!r)
                return r;
            for (unsigned n = 0; n < plan->doc.dependencyCount; ++n) {
                r = access.Request(plan->doc.dependencies[n], owner->dependencies[n]);
                if (!r)
                    return r;
            }
            owner->plan = std::move(plan);
        }
        status.actual = R::LevelActualState::Loaded;
        return Core::RuntimeResult::Success();
    }
    R::GameCleanupResult Drop(R::ContentOperationId id) {
        for (auto& p : owners_)
            if (p.id == id) {
                for (auto& d : p.dependencies)
                    if (d.IsValid()) {
                        auto r = p.access.Release(d);
                        if (!r)
                            return {r, false};
                        d = {};
                    }
                if (p.demand.IsValid()) {
                    auto r = p.access.Release(p.demand);
                    if (!r)
                        return {r, false};
                    p.demand = {};
                }
                p.plan.reset();
                p = {};
                return {};
            }
        return {};
    }
    const Asset::ProjectContentDesc& catalog_;
    const S::WorldTypeRegistry& types_;
    S::PlanPool pool_;
    EntryWitness& w_;
    std::array<Owner, 4> owners_{};
    std::array<Resident, 16> resident_{};
    R::ContentOperationId opening_{};
    R::InitialLevelSet pending_{}, committed_{};
};
class SandboxEntryFactory final : public G::IPlayLevelContentFactory {
public:
    SandboxEntryFactory(const Asset::ProjectContentDesc& catalog, EntryWitness& witness)
        : catalog_(catalog), w_(witness) {
        registered_ = RegisterSandboxContentTypes(types_);
    }
    Core::RuntimeResult Registered() const {
        return registered_;
    }
    std::size_t MetadataBytes() const noexcept override {
        return sizeof(*this) + sizeof(SandboxEntryProvider) + 4 * sizeof(SandboxPlan);
    }
    Core::RuntimeResult CreateSession(G::PlayPlanStorage storage,
                                      Core::Owned<G::IPlayLevelContentSession>& out) override {
        out = std::make_unique<SandboxEntryProvider>(storage, catalog_, types_, w_);
        return Core::RuntimeResult::Success();
    }

private:
    const Asset::ProjectContentDesc& catalog_;
    EntryWitness& w_;
    S::WorldTypeRegistry types_;
    Core::RuntimeResult registered_ = Core::RuntimeResult::Success();
};
}
Core::RuntimeResult
CreateSandboxLevelEntryPrototype(const EngineRuntime::SourceBootOptions& boot,
                                 SandboxEntryWitness& witness,
                                 Core::Owned<EngineRuntime::IGameInstanceSource>& out) {
    if (!boot.catalog)
        return SceneFramework::DocumentError("Sandbox proof immutable catalog");
    auto factory = std::make_unique<SandboxEntryFactory>(*boot.catalog, witness);
    auto registered = factory->Registered();
    if (!registered)
        return registered;
    return GameFramework::CreatePlayApplication(CreateSandboxLevelStreamingGame, {},
                                                std::move(factory), boot, out);
}
}
