#include "PlayComponentTestFixture.h"
#include "DrawableStorage.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include "CookedCatalogFixture.h"
#include "EngineRuntime.h"
#include "ApplicationLaunchDesc.h"
#include "InputSnapshot.h"
#include "MeshSections.h"
#include "RenderSceneBuilder.h"
#include "ResidencyTestBackend.h"
#include "TestFramework.h"
#include <fstream>
#include <iterator>
#include <thread>
#include <type_traits>
namespace {
template <typename GameArg>
JetEngine::EngineRuntime::EngineRuntimeConfig MakeTestRuntimeConfig(
    JetEngine::RenderBackend::IRenderBackend& backend, GameArg&& game,
    JetEngine::EngineRuntime::RuntimeSessionGeneration generation,
    JetEngine::EngineRuntime::RuntimeFailureInjection failureInjection = JetEngine::EngineRuntime::RuntimeFailureInjection{},
    JetEngine::Asset::IAssetByteSource* bytes = nullptr,
    const JetEngine::Asset::ProjectContentDesc* content = nullptr,
    JetEngine::Asset::ProjectContentLimits contentLimits = {},
    JetEngine::EngineRuntime::IGameDiagnosticSink* observer = nullptr,
    std::uint32_t preparationWorkers = 0) {
    JetEngine::EngineRuntime::EngineRuntimeConfig cfg{};
    cfg.renderBackend = &backend;
    if constexpr (std::is_base_of_v<JetEngine::EngineRuntime::IGameInstanceSource,
                                    std::remove_cv_t<std::remove_reference_t<GameArg>>>) {
        cfg.gameSource = &game;
    } else {
        cfg.gameFactory = game;
    }
    cfg.sessionGeneration = generation;
    cfg.failureInjection = failureInjection;
    cfg.assetBytes = bytes;
    cfg.startupContent = content;
    cfg.contentLimits = contentLimits;
    cfg.diagnosticObserver = observer;
    cfg.preparationWorkers = preparationWorkers;
    return cfg;
}
} // namespace
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Detail;
using namespace GameFramework::Tests;
namespace {
using A = PlayComponentTestAccess;
template <class F> void Mesh(ComponentScenario& s, PlayComponentRef ref, F&& f) {
    auto found = s.receiver->FindComponent<StaticMeshComponent>(ref);
    JET_CHECK(found && found.borrow);
    JET_CHECK(found.borrow.Use(std::forward<F>(f)));
}
Core::RuntimeResult OpenMeshes(GameFrameworkFixture& f, ComponentScenario& s,
                               JetEngine::Tests::CookedFixtureSource& bytes,
                               const Asset::ProjectContentDesc& content,
                               const PlayLimits& limits = {}) {
    componentSeed = &s;
    s.configure = +[](PlayTypeRegistry& t) {
        return t.RegisterComponent<StaticMeshComponent>();
    };
    return f.Open(&MakeComponentGame, limits, true, &bytes, &content);
}
JET_TEST("Mesh pair selection is atomic and conveniences require the opposite selection") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    ComponentScenario s;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        auto made = b.AddComponent<StaticMeshComponent>({"mesh"});
        s.a = made.component;
        return made.result;
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenMeshes(f, s, bytes, project.descriptor));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        PlayVisual visual;
        JET_CHECK(s.world.StartupVisual(visual));
        Mesh(s, s.a, [&](StaticMeshComponent& c) {
            PlayVisual read;
            JET_CHECK(!c.SetMesh(visual.mesh) && !c.SetMaterial(visual.material));
            JET_CHECK(c.GetVisual(read) && !read.mesh.IsValid() && !read.material.IsValid());
            JET_CHECK(c.SetVisual(visual));
            JET_CHECK(!c.SetVisual({visual.material, visual.mesh}) &&
                      !c.SetVisual({visual.mesh, {}}));
            JET_CHECK(c.GetVisual(read) && read.mesh == visual.mesh &&
                      read.material == visual.material);
            JET_CHECK(c.SetMesh(visual.mesh) && c.SetMaterial(visual.material));
            JET_CHECK(c.ClearVisual());
            PlayVisualStatus status;
            JET_CHECK(c.GetVisualStatus(status) && status.state == PlayVisualState::None);
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Mesh local and owner visibility restore content independently of parent visibility and legacy root visual") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    ComponentScenario s;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        auto a = b.AddComponent<StaticMeshComponent>({"parent"});
        JET_CHECK(a);
        s.a = a.component;
        ComponentSpawnDesc d;
        d.key = "child";
        d.scene = ScenePlacementDesc{};
        d.scene->parent = s.a;
        auto child = b.AddComponent<StaticMeshComponent>(d);
        s.b = child.component;
        return child.result;
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenMeshes(f, s, bytes, project.descriptor));
    auto& w = A::State(*s.receiver);
    auto& native = A::Native(w);
    const auto count = [&]() {
        RenderCore::RenderScene scene;
        RenderCore::RenderSceneBuilder b(scene);
        b.Begin();
        native.UpdateTransforms();
        native.ExtractRenderScene(b);
        for (const auto& item : scene.items)
            JET_CHECK(item.content.mesh.IsValid() && item.content.material.IsValid());
        return scene.items.size();
    };
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        PlayVisual visual;
        JET_CHECK(s.world.StartupVisual(visual));
        for (auto ref : {s.a, s.b})
            Mesh(s, ref, [&](StaticMeshComponent& c) { return c.SetVisual(visual); });
        JET_CHECK(s.receiver->SetVisual(visual));
        JET_CHECK(count() == 3);
        Mesh(s, s.a, [](StaticMeshComponent& c) { return c.SetVisible(false); });
        JET_CHECK(count() == 2);
        JET_CHECK(s.receiver->SetVisible(false) && count() == 0);
        JET_CHECK(s.receiver->SetVisible(true) && count() == 2);
        JET_CHECK(s.receiver->ClearVisual() && count() == 1);
        Mesh(s, s.a, [](StaticMeshComponent& c) { return c.SetVisible(true); });
        JET_CHECK(count() == 2);
        Mesh(s, s.b, [&](StaticMeshComponent& c) {
            JET_CHECK(c.SetVisible(false) && count() == 1);
            JET_CHECK(c.SetVisible(true) && count() == 2);
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Mesh components and legacy visuals share the exact aggregate tuple cap including hidden selections") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureCatalogRecords project("Sandbox");
    ComponentScenario s;
    PlayLimits limits;
    limits.maxVisualTuples = 2;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        auto a = b.AddComponent<StaticMeshComponent>({"first"});
        JET_CHECK(a);
        s.a = a.component;
        auto c = b.AddComponent<StaticMeshComponent>({"second"});
        s.b = c.component;
        return c.result;
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenMeshes(f, s, bytes, project.descriptor, limits));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        PlayVisualChoices choices;
        JET_CHECK(s.world.AvailableVisuals(choices) && choices.meshCount >= 3 &&
                  choices.materialCount);
        const PlayVisual a{choices.meshes[0], choices.materials[0]},
            b{choices.meshes[1], choices.materials[0]}, c{choices.meshes[2], choices.materials[0]};
        JET_CHECK(s.receiver->SetVisual(a));
        Mesh(s, s.a, [&](StaticMeshComponent& m) { return m.SetVisual(a); });
        Mesh(s, s.b, [&](StaticMeshComponent& m) {
            JET_CHECK(m.SetVisual(b));
            return m.SetVisible(false);
        });
        JET_CHECK(s.receiver->SetVisual(c).Code() == Core::RuntimeResultCode::CapacityExceeded);
        Mesh(s, s.a, [&](StaticMeshComponent& m) {
            JET_CHECK(m.SetVisual(c).Code() == Core::RuntimeResultCode::CapacityExceeded);
            PlayVisual out;
            JET_CHECK(m.GetVisual(out) && out.mesh == a.mesh);
            return Core::RuntimeResult::Success();
        });
        Mesh(s, s.b, [](StaticMeshComponent& m) { return m.ClearVisual(); });
        JET_CHECK(s.receiver->SetVisual(c));
    }
    JET_CHECK(f.Close());
}
JET_TEST("Mesh aggregate admits exactly 64 shared tuples across root and 63 mesh components") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureCatalogRecords project("Sandbox");
    ComponentScenario s;
    s.compose = +[](ComponentBuilder& b, ComponentScenario&) {
        for (unsigned i = 0; i < 63; ++i) {
            const auto key = std::string("part_") + std::to_string(i);
            auto made = b.AddComponent<StaticMeshComponent>({key});
            if (!made)
                return made.result;
        }
        return Core::RuntimeResult::Success();
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenMeshes(f, s, bytes, project.descriptor));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        PlayVisualChoices choices;
        JET_CHECK(s.world.AvailableVisuals(choices) && choices.meshCount == 9 &&
                  choices.materialCount == 9);
        std::array<PlayComponentRef, 63> refs{};
        auto list = s.receiver->FindComponents<StaticMeshComponent>(refs.data(), refs.size());
        JET_CHECK(list && list.written == 63);
        JET_CHECK(s.receiver->SetVisual({choices.meshes[0], choices.materials[0]}));
        for (unsigned i = 0; i < refs.size(); ++i)
            Mesh(s, refs[i], [&](StaticMeshComponent& m) {
                return m.SetVisual({choices.meshes[(i + 1) / 9], choices.materials[(i + 1) % 9]});
            });
        JET_CHECK(s.receiver->SetVisual({choices.meshes[8], choices.materials[8]}).Code() ==
                  Core::RuntimeResultCode::CapacityExceeded);
        Mesh(s, refs.back(), [&](StaticMeshComponent& m) {
            JET_CHECK(m.SetVisual({choices.meshes[8], choices.materials[8]}).Code() ==
                      Core::RuntimeResultCode::CapacityExceeded);
            return m.SetVisual({choices.meshes[0], choices.materials[0]});
        });
        JET_CHECK(s.receiver->SetVisual({choices.meshes[8], choices.materials[8]}));
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Mesh constructor settings apply before author Prepare and wrong thread or removed issuers leave outputs unchanged") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    PlayVisual visual{project.descriptor.files[0].payload.id,
                      project.descriptor.files[2].payload.id};
    ComponentScenario s;
    s.context = &visual;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        auto made = b.AddComponent<StaticMeshComponent>(
            {"configured"}, StaticMeshSettings{*static_cast<PlayVisual*>(s.context), false});
        s.a = made.component;
        return made.result;
    };
    GameFrameworkFixture f;
    JET_CHECK(OpenMeshes(f, s, bytes, project.descriptor));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(!A::Native(w).Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(A::Member(w, s.a).entity));
        Mesh(s, s.a, [&](StaticMeshComponent& m) {
            PlayVisual out;
            JET_CHECK(m.GetVisual(out) && out.mesh == visual.mesh &&
                      out.material == visual.material);
            JET_CHECK(m.SetVisible(true) && A::Native(w).Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(A::Member(w, s.a).entity));
            Core::RuntimeResultCode code = Core::RuntimeResultCode::Success;
            std::thread t([&] {
                PlayVisual copied;
                copied.mesh = visual.material;
                code = m.GetVisual(copied).Code();
                JET_CHECK(copied.mesh == visual.material);
            });
            t.join();
            JET_CHECK(code == Core::RuntimeResultCode::ThreadViolation);
            auto saved = m.GetWorld();
            JET_CHECK(m.RequestRemove());
            PlayVisual unchanged;
            unchanged.mesh = visual.material;
            JET_CHECK(!m.GetVisual(unchanged) && unchanged.mesh == visual.material);
            JET_CHECK(!saved.ClearCamera());
            return Core::RuntimeResult::Success();
        });
    }
    // Private receiver access isolates the final-read ceiling without claiming
    // that this synthetic invocation dispatched a lifecycle callback.
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::Stop, nullptr, true);
        PlayVisualStatus final;
        auto& mesh = static_cast<StaticMeshComponent&>(*A::Member(w, s.a).object);
        JET_CHECK(mesh.GetVisualStatus(final) && final.state == PlayVisualState::NotRequested);
    }
    JET_CHECK(f.Close());
}
JET_TEST("Mesh incomplete constructor selection fails before owner Prepare") {
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    PlayVisual visual{project.descriptor.files[0].payload.id, {}};
    ComponentScenario s;
    s.context = &visual;
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        return b
            .AddComponent<StaticMeshComponent>(
                {"invalid"}, StaticMeshSettings{*static_cast<PlayVisual*>(s.context)})
            .result;
    };
    GameFrameworkFixture f;
    auto result = OpenMeshes(f, s, bytes, project.descriptor);
    JET_CHECK(!result && result.Code() == Core::RuntimeResultCode::InvalidArgument &&
              s.ownerPrepares == 0);
    JET_CHECK(f.Close());
}
JET_TEST(
    "Four managed mesh parts and one camera extract once and Ending parts cannot be restored by owner visibility") {
    struct Assembly {
        std::array<PlayComponentRef, 4> parts{};
        PlayComponentRef camera{};
        PlayVisual visual{};
    } assembly;
    JetEngine::Tests::CookedFixtureSource bytes;
    JetEngine::Tests::FixtureProjectRecords project("Sandbox");
    assembly.visual = {project.descriptor.files[0].payload.id,
                       project.descriptor.files[2].payload.id};
    ComponentScenario s;
    s.context = &assembly;
    s.configure = +[](PlayTypeRegistry& t) {
        auto r = t.RegisterComponent<StaticMeshComponent>();
        return r ? t.RegisterComponent<CameraComponent>() : r;
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        auto& a = *static_cast<Assembly*>(s.context);
        for (unsigned i = 0; i < a.parts.size(); ++i) {
            const auto key = std::string("part_") + std::to_string(i);
            ComponentSpawnDesc d;
            d.key = key;
            d.scene = ScenePlacementDesc{};
            d.scene->local.translation = Math::Vec3(static_cast<float>(i), 0, 5);
            auto made = b.AddComponent<StaticMeshComponent>(d, StaticMeshSettings{a.visual});
            if (!made)
                return made.result;
            a.parts[i] = made.component;
        }
        auto made = b.AddComponent<CameraComponent>({"camera"});
        a.camera = made.component;
        return made.result;
    };
    componentSeed = &s;
    GameFrameworkFixture f;
    JET_CHECK(f.Open(&MakeComponentGame, {}, false, &bytes, &project.descriptor));
    auto& w = A::State(*s.receiver);
    RenderBackend::RenderSurfaceDesc surface;
    surface.width = 640;
    surface.height = 480;
    surface.generation = 1;
    f.Host().Graphics().submitStatus = RenderBackend::SubmitStatus::Submitted;
    JET_CHECK(f.Host().LoadRenderSurface(Application::ReloadReason::InitialLoad, surface));
    JET_CHECK(f.Host().RenderFrame() && f.Host().Runtime().LastExtractedItemCount() == 0);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.world.SetCamera(assembly.camera));
    }
    // NullGraphics rejects actual uploads; the native extraction count is the
    // oracle here, not display/GPU readiness.
    JET_CHECK(!f.Host().RenderFrame() && f.Host().Runtime().LastExtractedItemCount() == 4);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        const auto removed = A::Member(w, assembly.parts[0]).entity;
        JET_CHECK(s.receiver->RequestRemoveComponent(assembly.parts[0]));
        JET_CHECK(!A::Native(w).Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(removed));
        JET_CHECK(s.receiver->SetVisible(false) && s.receiver->SetVisible(true));
        JET_CHECK(!A::Native(w).Storage<JetEngine::World::DrawableStorage>(JetEngine::World::kDrawableStorageSlot)->IsDrawable(removed));
    }
    JET_CHECK(f.Host().Tick(0));
    JET_CHECK(!f.Host().RenderFrame() && f.Host().Runtime().LastExtractedItemCount() == 3);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.receiver->RequestRemoveComponent(assembly.camera));
    }
    JET_CHECK(f.Host().Tick(0) && f.Host().RenderFrame() &&
              f.Host().Runtime().LastExtractedItemCount() == 0);
    JET_CHECK(f.Close());
}
namespace {
struct SectionedFixtureCatalog final {
    std::array<std::string, 7> paths{};
    std::array<Asset::CookedFileDesc, 7> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::ProjectContentDesc descriptor{};
    Asset::MeshSectionsView validView{};
    std::vector<std::uint8_t> meshBytes;

    bool Load() {
        const char* val = std::getenv("JETENGINE_COOKED_FIXTURES");
        const std::string root = val ? val : "DerivedData/CookedFixtures";
        const char* targets[] = {"MeshSections/tex_a.jec",     "MeshSections/tex_b.jec",
                                 "MeshSections/mat_a.jec",     "MeshSections/mat_b.jec",
                                 "MeshSections/mat_c.jec",     "MeshSections/mat_unused.jec",
                                 "MeshSections/mesh_valid.jec"};
        std::ifstream idx(root + "/MeshSections/index.txt");
        if (!idx.good())
            return false;
        std::string p, id, k, d;
        unsigned kind = 0;
        std::uint64_t sz = 0;
        std::size_t shaderCount = 0;
        unsigned matched = 0;
        while (idx >> p >> kind >> id >> k >> d >> sz) {
            for (std::size_t i = 0; i < 7; ++i) {
                if (p != targets[i])
                    continue;
                paths[i] = "Cooked/" + p;
                files[i].path = paths[i].c_str();
                if (!Asset::TryParseAssetId(id, files[i].payload.id) ||
                    !Asset::TryParseContentKey(k, files[i].payload.key) ||
                    !Asset::TryParseContentKey(d, files[i].payload.digest))
                    return false;
                files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
                files[i].payload.byteSize = sz;
                ++matched;
                if (kind == 3) {
                    std::ifstream f(root + "/" + p, std::ios::binary);
                    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
                    Asset::CookedPayloadView view{};
                    if (!Asset::ValidateCookedPayload({bytes.data(), bytes.size()},
                                                      files[i].payload, {}, view))
                        return false;
                    Asset::ContentKey sk{};
                    std::copy_n(bytes.data() + view.chunks[0].offset + 16, 32, sk.bytes.begin());
                    bool seen = false;
                    for (std::size_t s = 0; s < shaderCount; ++s)
                        if (shaders[s].key == sk)
                            seen = true;
                    if (!seen && shaderCount < shaders.size()) {
                        auto& sh = shaders[shaderCount++];
                        sh.key = sk;
                        sh.variant = bytes[view.chunks[0].offset + 8];
                        sh.layoutKey = sh.variant;
                        sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                        sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                    }
                }
            }
        }
        if (matched != 7 ||
            !Asset::SetProjectCatalog(files.data(), 7, shaders.data(), shaderCount, descriptor))
            return false;
        std::ifstream mf(root + "/MeshSections/mesh_valid.jec", std::ios::binary);
        meshBytes.assign(std::istreambuf_iterator<char>(mf), {});
        Asset::CookedPayloadView mv{};
        if (!Asset::ValidateCookedPayload({meshBytes.data(), meshBytes.size()}, files[6].payload,
                                          Asset::CookedValidationLimits{}, mv))
            return false;
        return static_cast<bool>(Asset::DecodeMeshSections(mv, validView));
    }

    PlayMeshSectionsSettings MakeSettings() const {
        PlayMeshSectionsSettings s{};
        s.mesh = validView.assetId;
        s.meshKey = validView.contentKey;
        s.layoutRevision = validView.layoutRevision;
        s.slotCount = validView.slotCount;
        s.usedSlotMask = validView.usedSlotMask;
        for (std::uint32_t i = 0; i < s.slotCount; ++i) {
            s.slotKeys[i] = validView.slots[i].key;
            s.baseMaterials[i] = validView.slots[i].defaultMaterial;
        }
        return s;
    }
};
}
JET_TEST(
    "Sectioned mesh settings validate constructor fields before Prepare and reject NullRenderBackend as Unsupported") {
    SectionedFixtureCatalog cat;
    JET_CHECK(cat.Load());
    JetEngine::Tests::CookedFixtureSource bytes;
    // 1) Invalid constructor settings (missing used default) reject before owner Prepare
    {
        auto bad = cat.MakeSettings();
        bad.baseMaterials[0] = {};
        ComponentScenario s;
        s.context = &bad;
        s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
            return b
                .AddComponent<StaticMeshComponent>(
                    {"bad_sec"}, *static_cast<PlayMeshSectionsSettings*>(s.context))
                .result;
        };
        GameFrameworkFixture f;
        auto r = OpenMeshes(f, s, bytes, cat.descriptor);
        JET_CHECK(!r && r.Code() == Core::RuntimeResultCode::InvalidArgument &&
                  s.ownerPrepares == 0);
        JET_CHECK(f.Close());
    }
    // 2) Valid constructor settings under NullRenderBackend reject as Unsupported
    {
        auto valid = cat.MakeSettings();
        ComponentScenario s;
        s.context = &valid;
        s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
            return b
                .AddComponent<StaticMeshComponent>(
                    {"sec"}, *static_cast<PlayMeshSectionsSettings*>(s.context))
                .result;
        };
        GameFrameworkFixture f;
        auto r = OpenMeshes(f, s, bytes, cat.descriptor);
        JET_CHECK(!r && r.Code() == Core::RuntimeResultCode::Unsupported && s.ownerPrepares == 0);
        JET_CHECK(f.Close());
    }
    // 3) Empty component then SetSectionedMesh under NullRenderBackend rejects as Unsupported
    {
        ComponentScenario s;
        s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
            auto made = b.AddComponent<StaticMeshComponent>({"sec"});
            s.a = made.component;
            return made.result;
        };
        GameFrameworkFixture f;
        JET_CHECK(OpenMeshes(f, s, bytes, cat.descriptor));
        auto& w = A::State(*s.receiver);
        const auto valid = cat.MakeSettings();
        {
            Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
            Mesh(s, s.a, [&](StaticMeshComponent& m) {
                JET_CHECK(m.SetSectionedMesh(valid).Code() == Core::RuntimeResultCode::Unsupported);
                PlayMeshSectionsStatus st{};
                JET_CHECK(m.GetSectionedMeshStatus(st) && st.mode == PlayMeshVisualMode::None);
                return Core::RuntimeResult::Success();
            });
        }
        JET_CHECK(f.Close());
    }
}
JET_TEST(
    "Sectioned StaticMeshComponent reserves selection, overrides slot, toggles visibility, and releases cleanly") {
    SectionedFixtureCatalog cat;
    JET_CHECK(cat.Load());
    JetEngine::Tests::CookedFixtureSource bytes;
    const auto settings = cat.MakeSettings();
    ComponentScenario s;
    s.context = const_cast<PlayMeshSectionsSettings*>(&settings);
    s.configure = +[](PlayTypeRegistry& t) {
        auto r = t.RegisterComponent<StaticMeshComponent>();
        return r ? t.RegisterComponent<CameraComponent>() : r;
    };
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        auto cam = b.AddComponent<CameraComponent>({"cam"});
        if (!cam)
            return cam.result;
        s.b = cam.component;
        auto made = b.AddComponent<StaticMeshComponent>(
            {"sec"}, *static_cast<PlayMeshSectionsSettings*>(s.context));
        s.a = made.component;
        return made.result;
    };
    componentSeed = &s;
    Core::Owned<EngineRuntime::IGameInstanceSource> appSource;
    JET_CHECK(CreatePlayApplication(&MakeComponentGame, PlayLimits{}, appSource));
    JetEngine::Tests::ResidencyTestBackend device;
    device.submitReady = true;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(device, *appSource, 81520,
                                         EngineRuntime::RuntimeFailureInjection{}, &bytes,
                                         &cat.descriptor));
    JET_CHECK(runtime.Initialize(Application::ApplicationLaunchDesc{}));
    auto& w = A::State(*s.receiver);
    auto& native = A::Native(w);
    const auto countItems = [&]() {
        RenderCore::RenderScene scene;
        RenderCore::RenderSceneBuilder b(scene);
        b.Begin();
        native.UpdateTransforms();
        native.ExtractRenderScene(b);
        return scene.items.size();
    };
    PlayMeshSelectionToken initialToken{};
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        JET_CHECK(s.world.SetCamera(s.b));
        JET_CHECK(countItems() == 1);
        Mesh(s, s.a, [&](StaticMeshComponent& m) {
            // Reject legacy methods on sectioned component without mutating out
            PlayVisual pv{cat.files[2].payload.id, cat.files[3].payload.id};
            JET_CHECK(m.GetVisual(pv).Code() == Core::RuntimeResultCode::Unsupported &&
                      pv.mesh == cat.files[2].payload.id);
            JET_CHECK(m.SetVisual({cat.files[6].payload.id, cat.files[2].payload.id}).Code() ==
                      Core::RuntimeResultCode::Unsupported);
            JET_CHECK(m.SetMesh(cat.files[6].payload.id).Code() ==
                      Core::RuntimeResultCode::Unsupported);
            JET_CHECK(m.SetMaterial(cat.files[2].payload.id).Code() ==
                      Core::RuntimeResultCode::Unsupported);
            JET_CHECK(m.ClearVisual().Code() == Core::RuntimeResultCode::Unsupported);
            JET_CHECK(m.SetSectionedMesh(settings).Code() == Core::RuntimeResultCode::Unsupported);

            PlayMeshSectionsStatus st{};
            JET_CHECK(m.GetSectionedMeshStatus(st) &&
                      st.mode == PlayMeshVisualMode::SectionedMesh && st.selection.IsValid());
            JET_CHECK(!st.ready && st.slotCount == 5 && st.usedSlotMask == 0b00111u &&
                      st.instanceOverrideMask == 0u);
            initialToken = st.selection;

            std::uint32_t sc = 0;
            JET_CHECK(m.GetSlotCount(sc) && sc == 5);
            PlayMaterialSlotState slot{};
            JET_CHECK(m.FindSlotState("accent_trim", slot) && slot.used &&
                      slot.origin == PlayMaterialOverrideOrigin::MeshDefault &&
                      slot.baseMaterial == cat.files[3].payload.id &&
                      slot.effectiveMaterial == cat.files[3].payload.id);
            JET_CHECK(m.GetSlotState(4, slot) && !slot.used &&
                      slot.origin == PlayMaterialOverrideOrigin::None &&
                      !slot.baseMaterial.IsValid() && !slot.effectiveMaterial.IsValid());

            // Pre-surface status stays Unavailable
            PlayVisualStatus vs{};
            JET_CHECK(m.GetVisualStatus(vs) && vs.state == PlayVisualState::Unavailable);
            return Core::RuntimeResult::Success();
        });
    }
    RenderBackend::RenderSurfaceDesc surf{};
    surf.width = 640;
    surf.height = 480;
    surf.generation = 1;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surf));
    bool ready = false;
    for (int f = 0; f < 40 && !ready; ++f) {
        JET_CHECK(runtime.Tick(0.016, {}));
        JET_CHECK(runtime.RenderFrame());
        JET_CHECK(runtime.LastExtractedItemCount() == 1);
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Mesh(s, s.a, [&](StaticMeshComponent& m) {
            PlayMeshSectionsStatus st{};
            JET_CHECK(m.GetSectionedMeshStatus(st));
            ready = st.ready;
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(ready);

    // Unused slot override preserves selection ID; used slot override creates new complete selection
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Mesh(s, s.a, [&](StaticMeshComponent& m) {
            JET_CHECK(m.SetMaterialOverride("unused_zero", cat.files[4].payload.id));
            PlayMeshSectionsStatus st{};
            JET_CHECK(m.GetSectionedMeshStatus(st) && st.selection == initialToken);
            JET_CHECK(m.SetMaterialOverride("accent_trim", cat.files[4].payload.id));
            JET_CHECK(m.GetSectionedMeshStatus(st) && st.selection.IsValid() &&
                      st.selection != initialToken && (st.instanceOverrideMask & 1u) != 0u);
            PlayMaterialSlotState slot{};
            JET_CHECK(m.FindSlotState("accent_trim", slot) &&
                      slot.origin == PlayMaterialOverrideOrigin::InstanceOverride &&
                      slot.baseMaterial == cat.files[3].payload.id &&
                      slot.effectiveMaterial == cat.files[4].payload.id);
            JET_CHECK(m.SetVisible(false) && countItems() == 0);
            JET_CHECK(m.SetVisible(true) && countItems() == 1);
            return Core::RuntimeResult::Success();
        });
    }
    ready = false;
    for (int f = 0; f < 40 && !ready; ++f) {
        JET_CHECK(runtime.Tick(0.016, {}));
        JET_CHECK(runtime.RenderFrame());
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        Mesh(s, s.a, [&](StaticMeshComponent& m) {
            PlayMeshSectionsStatus st{};
            JET_CHECK(m.GetSectionedMeshStatus(st));
            ready = st.ready;
            return Core::RuntimeResult::Success();
        });
    }
    JET_CHECK(ready);
    JET_CHECK(runtime.FinalizeShutdown());
}
}
