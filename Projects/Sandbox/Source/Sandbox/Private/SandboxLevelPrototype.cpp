// Verification target composes the actual Sandbox game; owns no simulation World.
#include "SandboxGameInstance.h"
#include "IGameInstanceSource.h"
#include "SandboxLevelPrototypeRecords.h"
#include "World.h"
#include "FrameTime.h"
#include <cstring>
#include <cmath>
#include <cstdio>
namespace JetEngine::Sandbox::LevelPrototype {
bool Decode(const std::uint8_t* data, std::size_t size, Records& out) noexcept {
    if (!data || size < 12 || std::memcmp(data, "SBXPOP01", 8))
        return false;
    auto u32 = [](const std::uint8_t* p) {
        return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
               (std::uint32_t(p[3]) << 24);
    };
    Records next;
    next.count = u32(data + 8);
    if (!next.count || next.count > 8 || size != 12 + 24 * next.count)
        return false;
    std::array<unsigned, 3> groups{};
    for (unsigned i = 0; i < next.count; ++i) {
        auto& r = next.objects[i];
        const auto* p = data + 12 + 24 * i;
        r.id = u32(p);
        r.room = u32(p + 4);
        if (!r.id || r.room > 2)
            return false;
        for (unsigned j = 0; j < i; ++j)
            if (next.objects[j].id == r.id)
                return false;
        float values[4];
        for (unsigned j = 0; j < 4; ++j) {
            auto bits = u32(p + 8 + 4 * j);
            std::memcpy(&values[j], &bits, 4);
            if (!std::isfinite(values[j]) || std::abs(values[j]) > (j == 3 ? 10 : 10000))
                return false;
        }
        r.x = values[0];
        r.y = values[1];
        r.z = values[2];
        r.speed = values[3];
        ++groups[r.room];
    }
    if (!groups[0] || !groups[1] || !groups[2])
        return false;
    out = next;
    return true;
}
class Game final : public EngineRuntime::IGameInstance {
public:
    Game(Records records, Witness& witness)
        : records_(records), witness_(witness), game_(CreateSandboxGameInstance()) {
    }
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& c) override {
        return game_->OnInit(c);
    }
    World::WorldDesc StartupWorld() const override {
        return game_->StartupWorld();
    }
    void OnWorldAssetScope(Asset::AssetAccess a) override {
        game_->OnWorldAssetScope(a);
    }
    Core::RuntimeResult OnWorldOpening(World::World& w, const World::WorldDesc& d) override {
        auto result = game_->OnWorldOpening(w, d);
        if (!result)
            return result;
        world_ = w.Id();
        baseCount_ = w.AliveEntityCount();
        return Load(w, 0) && Load(w, 1) ? Core::RuntimeResult::Success() : Fail();
    }
    Core::RuntimeResult OnWorldReady(World::World& w) override {
        viewpoint_ = game_->CurrentViewpoint().entity;
        return game_->OnWorldReady(w);
    }
    EngineRuntime::ViewpointDesc CurrentViewpoint() const override {
        return game_->CurrentViewpoint();
    }
    EngineRuntime::GameCleanupResult
    OnWorldClosingChecked(World::World& w, ObjectRuntime::ObjectCloseAccess a,
                          EngineRuntime::WorldCloseReason reason) override {
        for (auto id : entities_)
            if (w.IsAlive(id))
                w.DestroyEntity(id);
        return game_->OnWorldClosingChecked(w, a, reason);
    }
    EngineRuntime::GameCleanupResult OnShutdownChecked() override {
        return game_->OnShutdownChecked();
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext& c) override {
        auto result = game_->OnTick(c);
        if (!result)
            return result;
        if (!c.world || c.world->Id() != world_ || game_->CurrentViewpoint().entity != viewpoint_)
            return Fail();
        auto& w = *c.world;
        const auto frame = ++witness_.frames;
        if (frame == 2 && !Load(w, 2))
            return Fail();
        if ((frame == 4 || frame == 12) && !Unload(w, 1))
            return Fail();
        if (frame == 8 && !Unload(w, 2))
            return Fail();
        if ((frame == 5 || frame == 13) && !Gone(w, 1))
            return Fail();
        if (frame == 9 && !Gone(w, 2))
            return Fail();
        if (frame == 6 && !Load(w, 1))
            return Fail();
        if (frame == 10 && !Load(w, 2))
            return Fail();
        for (unsigned i = 0; i < records_.count; ++i)
            if (records_.objects[i].room == 0) {
                if (!w.IsAlive(entities_[i]))
                    return Fail();
                Math::Transform t = Math::Transform::Identity();
                if (!w.GetLocalTransform(entities_[i], t))
                    return Fail();
                t.translation += Math::Vec3(
                    records_.objects[i].speed * static_cast<float>(c.time.deltaSeconds), 0, 0);
                if (!w.SetLocalTransform(entities_[i], t))
                    return Fail();
            }
        if (frame >= 13) {
            unsigned retained = 0;
            for (unsigned i = 0; i < records_.count; ++i)
                if (records_.objects[i].room != 1)
                    ++retained;
            witness_.complete = w.AliveEntityCount() == baseCount_ + retained;
        }
        return Core::RuntimeResult::Success();
    }

private:
    static Core::RuntimeResult Fail() {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                            "Sandbox.Prototype",
                                            "Saved population/lifetime invariant failed.");
    }
    bool Load(World::World& w, unsigned room) {
        for (unsigned i = 0; i < records_.count; ++i)
            if (records_.objects[i].room == room) {
                if (w.IsAlive(entities_[i]))
                    return false;
                const auto prior = entities_[i];
                const auto& r = records_.objects[i];
                auto id = w.CreateEntity();
                if (!id.IsValid() || id == prior)
                    return false;
                entities_[i] = id;
                auto t = Math::Transform::Identity();
                t.translation = Math::Vec3(r.x, r.y, r.z);
                if (!w.SetLocalTransform(id, t))
                    return false;
            }
        ++witness_.loads;
        return true;
    }
    bool Unload(World::World& w, unsigned room) {
        for (unsigned i = 0; i < records_.count; ++i)
            if (records_.objects[i].room == room && !w.DestroyEntity(entities_[i]))
                return false;
        ++witness_.unloads;
        return true;
    }
    bool Gone(World::World& w, unsigned room) {
        for (unsigned i = 0; i < records_.count; ++i)
            if (records_.objects[i].room == room && w.IsAlive(entities_[i]))
                return false;
        return true;
    }
    Records records_;
    Witness& witness_;
    EngineRuntime::GameInstancePtr game_;
    std::array<World::EntityId, 8> entities_{};
    World::WorldId world_{};
    World::EntityId viewpoint_{};
    std::size_t baseCount_ = 0;
};
class Source final : public EngineRuntime::IGameInstanceSource {
public:
    Source(Records data, Witness& w) : records_(data), witness_(w) {
    }
    Core::RuntimeResult Create(EngineRuntime::GameInstancePtr& out) override {
        auto candidate = std::make_unique<Game>(records_, witness_);
        out = std::move(candidate);
        return Core::RuntimeResult::Success();
    }

private:
    Records records_;
    Witness& witness_;
};
bool RunSavedPopulationSmoke(EngineRuntime::IGameInstanceSource&, Witness&);
}
int main() {
    using namespace JetEngine::Sandbox::LevelPrototype;
    Records records;
    if (!ReadPrototype(records))
        return 1;
    Witness witness;
    Source source(records, witness);
    const bool pass = RunSavedPopulationSmoke(source, witness);
    if (pass) {
        std::puts("[PASS] Sandbox bounded cooked records decode");
        std::puts("[PASS] Sandbox corrupt and truncated records reject unchanged output");
        std::puts("[PASS] Sandbox actual game retains Common through additive load unload reload");
    }
    std::puts(pass ? "3/3 tests passed" : "0/3 tests passed");
    return pass ? 0 : 1;
}
