#include "TestFramework.h"

#include "RenderScene.h"
#include "RenderSceneBuilder.h"

#include <cmath>
#include <cstdint>

namespace {

using JetEngine::RenderCore::kMaxItems;
using JetEngine::RenderCore::RenderScene;
using JetEngine::RenderCore::RenderSceneBuilder;
using JetEngine::RenderCore::RenderView;
namespace Math = JetEngine::Math;

constexpr float kEpsilon = 1e-5f;

void CheckMatrixIsIdentity(const Math::Mat4& actual) {
    const Math::Mat4 expected = Math::Mat4::Identity();
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            JET_CHECK(std::fabs(actual.Elem(column, row) - expected.Elem(column, row)) <= kEpsilon);
        }
    }
}

// Every math value is explicitly initialized: the SIMD-aligned types
// default-construct to garbage on purpose.
Math::Mat4 MakeTranslation(float x, float y, float z) {
    return Math::Mat4::Translation(Math::Vec3(x, y, z));
}

void FillToCap(RenderSceneBuilder& builder) {
    for (std::uint64_t item = 0; item < kMaxItems; ++item) {
        JET_CHECK(builder.AddItem(item, MakeTranslation(static_cast<float>(item), 0.0f, 0.0f)));
    }
}

} // namespace

JET_TEST("Item storage capacity is unchanged from the second Begin onward across 1,000 cycles") {
    // This is what SC-003 measures: after warm-up, a frame reuses storage that
    // already exists. Capacity stability is the observable form of "the
    // steady-state frame allocates nothing".
    RenderScene scene;
    scene.items.reserve(kMaxItems);
    RenderSceneBuilder builder(scene);

    builder.Begin();
    FillToCap(builder);
    const std::size_t warmCapacity = scene.items.capacity();
    JET_CHECK(warmCapacity >= kMaxItems);

    for (int cycle = 0; cycle < 1000; ++cycle) {
        builder.Begin();
        JET_CHECK(scene.items.capacity() == warmCapacity);
        FillToCap(builder);
        JET_CHECK(scene.items.capacity() == warmCapacity);
        JET_CHECK(builder.ItemCount() == kMaxItems);
    }
}

JET_TEST("The 129th item remains in snapshot order without an upload population cap") {
    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();

    FillToCap(builder);
    JET_CHECK(builder.ItemCount() == kMaxItems);
    JET_CHECK(builder.DroppedCount() == 0);

    JET_CHECK(builder.AddItem(999, MakeTranslation(9.0f, 9.0f, 9.0f)));
    JET_CHECK(builder.ItemCount() == kMaxItems + 1);
    JET_CHECK(builder.DroppedCount() == 0);

    // The accepted items are intact and in insertion order.
    JET_CHECK(scene.items.size() == kMaxItems + 1);
    JET_CHECK(scene.items.front().objectId == 0);
    JET_CHECK(scene.items.back().objectId == 999);

    // The next frame starts clean: the drop count is per-frame diagnostics.
    builder.Begin();
    JET_CHECK(builder.DroppedCount() == 0);
    JET_CHECK(builder.ItemCount() == 0);
}

JET_TEST("A frame with no SetView leaves the identity view, and Begin resets a previous one") {
    RenderScene scene;
    RenderSceneBuilder builder(scene);

    builder.Begin();
    CheckMatrixIsIdentity(scene.view.view);
    CheckMatrixIsIdentity(scene.view.projection);

    RenderView view{};
    view.view = MakeTranslation(1.0f, 2.0f, 3.0f);
    view.projection = MakeTranslation(-4.0f, 5.0f, -6.0f);
    builder.SetView(view);
    JET_CHECK(std::fabs(scene.view.view.Elem(3, 0) - 1.0f) <= kEpsilon);

    // The next frame draws nothing unless a view is resolved again -- the
    // defined outcome for a frame whose viewpoint cannot be resolved.
    builder.Begin();
    CheckMatrixIsIdentity(scene.view.view);
    CheckMatrixIsIdentity(scene.view.projection);
}

JET_TEST(
    "RenderContent enforces mutually exclusive legacy pair, selection token and None variants") {
    JetEngine::Asset::AssetId meshId{};
    meshId.bytes[0] = 1;
    JetEngine::Asset::AssetId matId{};
    matId.bytes[0] = 2;

    JetEngine::RenderCore::RenderContent legacy{meshId, matId};
    JET_CHECK(legacy.IsValid() && legacy.IsLegacyPair() && !legacy.IsSelection() &&
              !legacy.IsNone() && !legacy.IsMixedOrPartial());

    JetEngine::RenderCore::RenderContent selected{};
    selected.selection = JetEngine::RenderCore::RenderSelectionId{1u, 0u, 1u};
    JET_CHECK(selected.IsValid() && selected.IsSelection() && !selected.IsLegacyPair() &&
              !selected.IsNone() && !selected.IsMixedOrPartial());

    JetEngine::RenderCore::RenderContent none{};
    JET_CHECK(!none.IsValid() && none.IsNone() && !none.IsLegacyPair() && !none.IsSelection() &&
              !none.IsMixedOrPartial());

    JetEngine::RenderCore::RenderContent partialMesh{meshId, {}};
    JET_CHECK(!partialMesh.IsValid() && partialMesh.IsMixedOrPartial());

    JetEngine::RenderCore::RenderContent partialMat{{}, matId};
    JET_CHECK(!partialMat.IsValid() && partialMat.IsMixedOrPartial());

    JetEngine::RenderCore::RenderContent mixedBoth{
        meshId, matId, JetEngine::RenderCore::RenderSelectionId{1u, 0u, 1u}};
    JET_CHECK(!mixedBoth.IsValid() && mixedBoth.IsMixedOrPartial());

    JetEngine::RenderCore::RenderContent badGen{};
    badGen.selection = JetEngine::RenderCore::RenderSelectionId{1u, 0u, 0u};
    JET_CHECK(!badGen.IsValid() && badGen.IsMixedOrPartial());

    JetEngine::RenderCore::RenderContent badDomain{};
    badDomain.selection = JetEngine::RenderCore::RenderSelectionId{0u, 2u, 1u};
    JET_CHECK(!badDomain.IsValid() && badDomain.IsMixedOrPartial());
}

JET_TEST("RenderSceneBuilder defaults exposure/toneMapping and resolves lights & SkyLight deterministically") {
    using JetEngine::RenderCore::RenderSceneLight;
    using JetEngine::RenderCore::RenderSceneSkyLight;
    RenderScene scene;
    RenderSceneBuilder builder(scene);
    builder.Begin();

    JET_CHECK(std::fabs(scene.view.exposureEv100 - 13.5F) <= kEpsilon);
    JET_CHECK(scene.view.toneMapping == JetEngine::RenderBackend::ToneMappingMode::AcesFilmic);
    JET_CHECK(scene.lightCount == 0 && !scene.skyLight.enabled);

    // Multiple Directional lights: deterministic (priority desc, objectId asc).
    RenderSceneLight dirLow{};
    dirLow.objectId = 10;
    dirLow.type = JetEngine::RenderBackend::RenderLightType::Directional;
    dirLow.priority = 1;
    JET_CHECK(builder.AddLight(dirLow));

    RenderSceneLight dirHighB{};
    dirHighB.objectId = 20;
    dirHighB.type = JetEngine::RenderBackend::RenderLightType::Directional;
    dirHighB.priority = 5;
    JET_CHECK(builder.AddLight(dirHighB));

    RenderSceneLight dirHighA{};
    dirHighA.objectId = 15;
    dirHighA.type = JetEngine::RenderBackend::RenderLightType::Directional;
    dirHighA.priority = 5;
    JET_CHECK(builder.AddLight(dirHighA));

    JET_CHECK(builder.LightCount() == 1);
    JET_CHECK(scene.lights[0].objectId == 15);

    // 32 punctual lights + 1 overflow with higher priority replaces worst punctual light.
    for (std::uint64_t i = 0; i < JetEngine::RenderBackend::kMaxScenePunctualLights; ++i) {
        RenderSceneLight pt{};
        pt.objectId = 100 + i;
        pt.type = JetEngine::RenderBackend::RenderLightType::Point;
        pt.priority = static_cast<std::int32_t>(i);
        JET_CHECK(builder.AddLight(pt));
    }
    JET_CHECK(builder.LightCount() == JetEngine::RenderBackend::kMaxSceneLights);

    RenderSceneLight highPt{};
    highPt.objectId = 999;
    highPt.type = JetEngine::RenderBackend::RenderLightType::Spot;
    highPt.priority = 500;
    JET_CHECK(builder.AddLight(highPt));
    JET_CHECK(builder.LightCount() == JetEngine::RenderBackend::kMaxSceneLights);

    bool found999 = false;
    bool found100 = false;
    for (std::size_t i = 0; i < scene.lightCount; ++i) {
        if (scene.lights[i].objectId == 999)
            found999 = true;
        if (scene.lights[i].objectId == 100)
            found100 = true;
    }
    JET_CHECK(found999 && !found100);

    // SkyLight deterministic selection (priority desc, objectId asc) and disabled ignored.
    RenderSceneSkyLight sky1{};
    sky1.objectId = 50;
    sky1.priority = 2;
    sky1.intensityLux = 20000.0F;
    sky1.enabled = true;
    builder.SetSkyLight(sky1);
    JET_CHECK(scene.skyLight.enabled && scene.skyLight.objectId == 50);

    RenderSceneSkyLight skyDisabled{};
    skyDisabled.objectId = 1;
    skyDisabled.priority = 99;
    skyDisabled.enabled = false;
    builder.SetSkyLight(skyDisabled);
    JET_CHECK(scene.skyLight.objectId == 50);

    RenderSceneSkyLight sky2{};
    sky2.objectId = 40;
    sky2.priority = 2;
    sky2.intensityLux = 40000.0F;
    sky2.enabled = true;
    builder.SetSkyLight(sky2);
    JET_CHECK(scene.skyLight.objectId == 40 &&
              std::fabs(scene.skyLight.intensityLux - 40000.0F) <= kEpsilon);

    // Begin resets lights and skyLight without heap churn.
    builder.Begin();
    JET_CHECK(scene.lightCount == 0 && !scene.skyLight.enabled);
}
