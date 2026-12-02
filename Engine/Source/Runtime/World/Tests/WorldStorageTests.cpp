#include "DrawableStorage.h"
#include "FrameTime.h"
#include "IWorldStorage.h"
#include "LevelDesc.h"
#include "LightStorage.h"
#include "RenderSceneBuilder.h"
#include "SkyLightStorage.h"
#include "TestFramework.h"
#include "WorldTestAccess.h"

#include <cmath>
#include <memory>
#include <vector>

namespace {

using namespace JetEngine;

class RecordingStorage final : public World::IWorldStorage {
public:
    RecordingStorage(World::WorldStorageSlot slot, std::vector<World::WorldStorageSlot>* teardownLog)
        : slot_(slot), teardownLog_(teardownLog) {
    }
    ~RecordingStorage() override {
        if (teardownLog_) {
            teardownLog_->push_back(slot_);
        }
    }

    void OnBind(const World::World& world) noexcept override {
        boundWorld_ = &world;
    }

    void OnEntityDestroyed(std::uint32_t slotIndex, std::uint32_t generation) noexcept override {
        destroyedEntities_.push_back({slotIndex, generation});
    }

    void OnLevelClosing(World::LevelId level) noexcept override {
        closedLevels_.push_back(level);
    }

    void ClearAll() noexcept override {
        ++clearCount_;
    }

    void ExtractRenderScene(const World::WorldExtractContext& context,
                            RenderCore::RenderSceneBuilder&) const override {
        if (context.world == boundWorld_) {
            ++extractCount_;
        }
    }

    struct DestroyedRecord final {
        std::uint32_t slotIndex = 0;
        std::uint32_t generation = 0;
    };

    const World::World* boundWorld_ = nullptr;
    std::vector<DestroyedRecord> destroyedEntities_;
    std::vector<World::LevelId> closedLevels_;
    std::uint32_t clearCount_ = 0;
    mutable std::uint32_t extractCount_ = 0;

private:
    World::WorldStorageSlot slot_ = 0;
    std::vector<World::WorldStorageSlot>* teardownLog_ = nullptr;
};

} // namespace

JET_TEST("WorldStorage O(1) slot lookup, bounds, duplicate rejection, and reverse teardown") {
    std::vector<JetEngine::World::WorldStorageSlot> teardownOrder;
    {
        JetEngine::World::World world(JetEngine::World::WorldId{1201}, 1);

        // Default DrawableStorage is registered at slot 0.
        JET_CHECK(world.FindStorage(JetEngine::World::kDrawableStorageSlot) != nullptr);
        JET_CHECK(world.Storage<JetEngine::World::DrawableStorage>(
                      JetEngine::World::kDrawableStorageSlot) != nullptr);

        // Duplicate slot, null pointer, and out-of-range slots are rejected.
        JET_CHECK(!world.RegisterStorage(
            JetEngine::World::kDrawableStorageSlot,
            std::make_unique<RecordingStorage>(0, nullptr)));
        JET_CHECK(!world.RegisterStorage(1, nullptr));
        JET_CHECK(!world.RegisterStorage(
            static_cast<JetEngine::World::WorldStorageSlot>(
                JetEngine::World::kMaxWorldStorageChannels),
            std::make_unique<RecordingStorage>(99, nullptr)));
        JET_CHECK(world.FindStorage(static_cast<JetEngine::World::WorldStorageSlot>(
                      JetEngine::World::kMaxWorldStorageChannels)) == nullptr);

        // Built-in slots 0 (Drawable), 1 (Light), 2 (SkyLight) are pre-registered.
        JET_CHECK(world.Storage<JetEngine::World::LightStorage>(
                      JetEngine::World::kLightStorageSlot) != nullptr);
        JET_CHECK(world.Storage<JetEngine::World::SkyLightStorage>(
                      JetEngine::World::kSkyLightStorageSlot) != nullptr);

        // Register custom channels at unoccupied slots 3, 5, and 31.
        JET_CHECK(world.RegisterStorage(3, std::make_unique<RecordingStorage>(3, &teardownOrder)));
        JET_CHECK(world.RegisterStorage(5, std::make_unique<RecordingStorage>(5, &teardownOrder)));
        JET_CHECK(
            world.RegisterStorage(31, std::make_unique<RecordingStorage>(31, &teardownOrder)));

        auto* s3 = world.Storage<RecordingStorage>(3);
        auto* s5 = world.Storage<RecordingStorage>(5);
        auto* s31 = world.Storage<RecordingStorage>(31);
        JET_CHECK(s3 != nullptr && s3->boundWorld_ == &world);
        JET_CHECK(s5 != nullptr && s5->boundWorld_ == &world);
        JET_CHECK(s31 != nullptr && s31->boundWorld_ == &world);
        JET_CHECK(world.FindStorage(4) == nullptr);
    }

    // Strict reverse slot teardown order: 31 -> 5 -> 3.
    JET_CHECK(teardownOrder.size() == 3u);
    JET_CHECK(teardownOrder[0] == 31u);
    JET_CHECK(teardownOrder[1] == 5u);
    JET_CHECK(teardownOrder[2] == 3u);
}

JET_TEST("WorldStorage receives auto-cleanup on DestroyEntity flush, ReleaseLevel, and extraction") {
    JetEngine::World::World world(JetEngine::World::WorldId{1202}, 1);
    JET_CHECK(world.RegisterStorage(3, std::make_unique<RecordingStorage>(3, nullptr)));
    auto* rec = world.Storage<RecordingStorage>(3);
    auto* drawables = world.Storage<JetEngine::World::DrawableStorage>(
        JetEngine::World::kDrawableStorageSlot);
    JET_CHECK(rec != nullptr && drawables != nullptr);

    // Entity destruction notification on deferred flush.
    const auto e1 = world.CreateEntity();
    JET_CHECK(drawables->SetDrawable(e1, true));
    JET_CHECK(drawables->IsDrawable(e1));
    JET_CHECK(world.DestroyEntity(e1));
    JET_CHECK(rec->destroyedEntities_.empty());
    JetEngine::World::WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(rec->destroyedEntities_.size() == 1u);
    JET_CHECK(rec->destroyedEntities_[0].slotIndex == e1.index);
    JET_CHECK(rec->destroyedEntities_[0].generation == e1.generation);
    JET_CHECK(!drawables->IsDrawable(e1));

    // Level close + release notification.
    JetEngine::World::LevelId level{};
    JET_CHECK(JetEngine::World::WorldTestAccess::CreateLevel(world, {}, level));
    const auto e2 = world.CreateEntity(level);
    JET_CHECK(drawables->SetDrawable(e2, true));
    JET_CHECK(JetEngine::World::WorldTestAccess::CloseLevel(world, level));
    JetEngine::World::WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(JetEngine::World::WorldTestAccess::ReleaseLevel(world, level));
    JET_CHECK(rec->closedLevels_.size() == 1u);
    JET_CHECK(rec->closedLevels_[0] == level);

    // Render extraction dispatches across all registered storages.
    JetEngine::RenderCore::RenderScene scene;
    JetEngine::RenderCore::RenderSceneBuilder builder(scene);
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(rec->extractCount_ == 1u);
}

JET_TEST("LightStorage and SkyLightStorage gate level visibility/closing/destroy and extract RH -Z forward") {
    JetEngine::World::World world(JetEngine::World::WorldId{1203}, 1);
    auto* lights =
        world.Storage<JetEngine::World::LightStorage>(JetEngine::World::kLightStorageSlot);
    auto* skyLights =
        world.Storage<JetEngine::World::SkyLightStorage>(JetEngine::World::kSkyLightStorageSlot);
    JET_CHECK(lights != nullptr && skyLights != nullptr);

    // Root-level directional light rotated +90 deg around Y: RH -Z forward becomes (-1, 0, 0).
    const auto dirEnt = world.CreateEntity();
    JetEngine::Math::Transform dirTf = JetEngine::Math::Transform::Identity();
    dirTf.translation = JetEngine::Math::Vec3{1.0F, 2.0F, 3.0F};
    constexpr float kHalfPi = 1.5707963267948966F;
    dirTf.rotation = JetEngine::Math::Quaternion::RotationY(kHalfPi);
    JET_CHECK(world.SetLocalTransform(dirEnt, dirTf));

    JetEngine::World::WorldLightDesc dirDesc{};
    dirDesc.type = JetEngine::RenderBackend::RenderLightType::Directional;
    dirDesc.intensity = 90000.0F;
    dirDesc.castShadows = true;
    JET_CHECK(lights->SetLight(dirEnt, dirDesc));

    // Streaming sublevel light + SkyLight: unpublished -> not extracted.
    JetEngine::World::LevelId subLevel{};
    JET_CHECK(JetEngine::World::WorldTestAccess::CreateLevel(world, {}, subLevel));
    const auto ptEnt = world.CreateEntity(subLevel);
    JetEngine::World::WorldLightDesc ptDesc{};
    ptDesc.type = JetEngine::RenderBackend::RenderLightType::Point;
    ptDesc.intensity = 2500.0F;
    JET_CHECK(lights->SetLight(ptEnt, ptDesc));

    const auto skyEnt = world.CreateEntity(subLevel);
    JetEngine::World::WorldSkyLightDesc skyDesc{};
    skyDesc.intensityLux = 35000.0F;
    skyDesc.enabled = true;
    JET_CHECK(skyLights->SetSkyLight(skyEnt, skyDesc));

    JET_CHECK(JetEngine::World::WorldTestAccess::BeginPlay(world));
    world.UpdateTransforms();
    JetEngine::World::WorldTestAccess::Tick(world, JetEngine::Application::FrameTime{});

    JetEngine::RenderCore::RenderScene scene;
    JetEngine::RenderCore::RenderSceneBuilder builder(scene);
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.lightCount == 1u);
    JET_CHECK(scene.lights[0].type == JetEngine::RenderBackend::RenderLightType::Directional);
    JET_CHECK(std::fabs(scene.lights[0].position.x - 1.0F) < 1e-4F &&
              std::fabs(scene.lights[0].position.y - 2.0F) < 1e-4F &&
              std::fabs(scene.lights[0].position.z - 3.0F) < 1e-4F);
    JET_CHECK(std::fabs(scene.lights[0].direction.x - (-1.0F)) < 1e-4F &&
              std::fabs(scene.lights[0].direction.y) < 1e-4F &&
              std::fabs(scene.lights[0].direction.z) < 1e-4F);
    JET_CHECK(!scene.skyLight.enabled);

    // Publish sublevel -> both lights and SkyLight extract.
    JET_CHECK(JetEngine::World::WorldTestAccess::PublishLevel(world, subLevel));
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.lightCount == 2u);
    JET_CHECK(scene.skyLight.enabled && std::fabs(scene.skyLight.intensityLux - 35000.0F) < 1e-4F);

    // Hide sublevel -> gated out after CommitLevelVisibility commits visibility.
    JET_CHECK(world.QueueLevelVisible(subLevel, false));
    JetEngine::World::WorldTestAccess::CommitLevelVisibility(world);
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.lightCount == 1u && !scene.skyLight.enabled);

    // Restore visible, then close sublevel -> gated out & cleaned on release.
    JET_CHECK(world.QueueLevelVisible(subLevel, true));
    JetEngine::World::WorldTestAccess::CommitLevelVisibility(world);
    JET_CHECK(JetEngine::World::WorldTestAccess::CloseLevel(world, subLevel));
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.lightCount == 1u && !scene.skyLight.enabled);
    JetEngine::World::WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(JetEngine::World::WorldTestAccess::ReleaseLevel(world, subLevel));
    JET_CHECK(!lights->HasLight(ptEnt) && !skyLights->HasSkyLight(skyEnt));

    // Destroy directional entity -> cleaned on flush.
    JET_CHECK(world.DestroyEntity(dirEnt));
    JetEngine::World::WorldTestAccess::FlushPendingRelease(world);
    JET_CHECK(!lights->HasLight(dirEnt));
    builder.Begin();
    world.ExtractRenderScene(builder);
    JET_CHECK(scene.lightCount == 0u);
}
