#include "DocumentValidation.h"
#include "PreparedLevel.h"
#include "Host/LevelStreamingApplication.h"
#include "CameraComponent.h"
#include "StaticMeshComponent.h"
#include "EngineRuntime.h"
#include "World.h"
#include "NullRenderBackend.h"
#include "ResidencyTestBackend.h"
#include "TestFramework.h"
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>
#include <cstring>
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
using namespace SceneFramework;
namespace {
using Bytes = std::vector<std::uint8_t>;
void U32(Bytes& b, std::uint32_t n) {
    for (unsigned i = 0; i < 4; ++i)
        b.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
}
Bytes S(std::string_view s) {
    Bytes b{4};
    U32(b, static_cast<std::uint32_t>(s.size()));
    b.insert(b.end(), s.begin(), s.end());
    return b;
}
Bytes I(std::uint64_t n) {
    Bytes b{2};
    for (unsigned i = 0; i < 8; ++i)
        b.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
    return b;
}
Bytes F(double n) {
    Bytes b{3};
    std::uint64_t bits;
    std::memcpy(&bits, &n, 8);
    for (unsigned i = 0; i < 8; ++i)
        b.push_back(static_cast<std::uint8_t>(bits >> (8 * i)));
    return b;
}
Bytes A(std::initializer_list<Bytes> v) {
    Bytes b{5};
    U32(b, static_cast<std::uint32_t>(v.size()));
    for (auto& x : v)
        b.insert(b.end(), x.begin(), x.end());
    return b;
}
Bytes T(std::map<std::string, Bytes> v) {
    Bytes b{6};
    U32(b, static_cast<std::uint32_t>(v.size()));
    for (auto& x : v) {
        U32(b, static_cast<std::uint32_t>(x.first.size()));
        b.insert(b.end(), x.first.begin(), x.first.end());
        b.insert(b.end(), x.second.begin(), x.second.end());
    }
    return b;
}
const char* ownerId = "79c77b44-ef79-4b40-a42a-5c1d29b90001";
Bytes TRS(double x = 0) {
    return T({{"translation", A({F(x), F(0), F(0)})},
              {"rotation", A({F(0), F(0), F(0), F(1)})},
              {"scale", A({F(1), F(1), F(1)})}});
}
Bytes Lens(double nearPlane = double(.1f)) {
    return T({{"verticalFovRadians", F(1)}, {"nearPlane", F(nearPlane)}, {"farPlane", F(1000)}});
}
Bytes Member(std::string key, std::string type = "jet.scene", Bytes data = T({}),
             Bytes scene = {}) {
    std::map<std::string, Bytes> f{
        {"key", S(key)}, {"type", S(type)}, {"dataVersion", I(1)}, {"data", data}};
    if (!scene.empty())
        f["scene"] = scene;
    return T(f);
}
Bytes Owner(Bytes components, Bytes data = T({})) {
    return T({{"id", S(ownerId)},
              {"type", S("test.owner")},
              {"dataVersion", I(1)},
              {"name", S("Rig")},
              {"updateEnabled", {1, 0}},
              {"visible", {1, 1}},
              {"transform", TRS(2)},
              {"data", data},
              {"components", components}});
}
Bytes Level(Bytes components, Bytes viewpoint = {}, Bytes deps = A({})) {
    std::map<std::string, Bytes> f{{"format", S("jetlevel")},
                                   {"version", I(3)},
                                   {"name", S("Components")},
                                   {"dependencies", deps},
                                   {"objects", A({Owner(components)})}};
    if (!viewpoint.empty())
        f["viewpoint"] = viewpoint;
    return T(f);
}
struct Fixture {
    Bytes bytes;
    Asset::CookedPayloadDesc desc{};
    Asset::ProjectContentDesc catalog{};
    explicit Fixture(Bytes body) {
        bytes.resize(160);
        auto put = [&](unsigned at, std::uint32_t n) {
            for (unsigned i = 0; i < 4; ++i)
                bytes[at + i] = static_cast<std::uint8_t>(n >> (8 * i));
        };
        std::memcpy(bytes.data(), "JETCOOK2", 8);
        put(8, 2);
        put(12, 96);
        desc.id.bytes[0] = 9;
        desc.key.bytes[0] = 2;
        desc.kind = Asset::AssetKind::LevelDocument;
        bytes[16] = 9;
        bytes[32] = 2;
        put(64, static_cast<std::uint32_t>(160 + body.size()));
        put(72, 96);
        put(80, 2);
        put(84, 5);
        put(96, 0x4c415644);
        put(100, 1);
        put(104, 160);
        put(112, static_cast<std::uint32_t>(body.size()));
        put(124, 1);
        put(128, 0x53504544);
        put(136, static_cast<std::uint32_t>(160 + body.size()));
        put(152, 48);
        bytes.insert(bytes.end(), body.begin(), body.end());
        desc.byteSize = bytes.size();
        desc.digest = Asset::ComputeSha256({bytes.data(), bytes.size()});
        Asset::SetProjectCatalog(nullptr, 0, nullptr, 0, catalog);
    }
    Asset::CookedPayloadView Payload() {
        Asset::CookedPayloadView p;
        JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, desc, {}, p));
        return p;
    }
};
int ownerConstructors = 0, componentConstructors = 0, ownerComposes = 0, mode = 0;
bool codeComposition = false;
float observedX = 0;
int ownerStarts = 0;
GameFramework::PlayComponentRef prior{}, foreign{};
GameFramework::PlayObjectRef composedOwner{};
class TestOwner final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(TestOwner, GameFramework::PlayObject)
public:
    TestOwner() {
        ++ownerConstructors;
    }

protected:
    Core::RuntimeResult OnCompose(GameFramework::ComponentBuilder& b) override {
        ++ownerComposes;
        composedOwner = b.Root().Owner();
        if (codeComposition) {
            auto child = b.AddComponent<GameFramework::SceneComponent>({"child"});
            if (!child)
                return child.result;
            auto parent = b.AddComponent<GameFramework::SceneComponent>({"parent"});
            if (!parent)
                return parent.result;
            auto camera = b.AddComponent<GameFramework::CameraComponent>({"camera"});
            if (!camera)
                return camera.result;
            GameFramework::ScenePlacementDesc d;
            d.parent = parent.component;
            d.local.translation = Math::Vec3(3, 0, 0);
            return b.SetScenePlacement(child.component, d);
        }
        GameFramework::PlayComponentRef r;
        return b.ReferenceByKey("child", r);
    }
    Core::RuntimeResult OnStart() override {
        ++ownerStarts;
        auto child = FindComponentByKey<GameFramework::SceneComponent>("child");
        if (child && child.borrow)
            return child.borrow.Use([](GameFramework::SceneComponent& c) {
                auto matrix = Math::Mat4::Identity();
                auto r = c.GetWorldMatrix(matrix);
                observedX = static_cast<float>(matrix.Elem(3, 0));
                return r;
            });
        return Core::RuntimeResult::Success();
    }
};
JET_OBJECT_IMPL(TestOwner, GameFramework::PlayObject)
class Behavior final : public GameFramework::PlayComponent {
JET_OBJECT_BODY(Behavior, GameFramework::PlayComponent) public : Behavior() {
        ++componentConstructors;
    }
};
JET_OBJECT_IMPL(Behavior, GameFramework::PlayComponent)
int pureDecodes = 0;
Core::RuntimeResult Empty(WorldValue v, PlanDecodeContext&, const void*& out) {
    ++pureDecodes;
    out = nullptr;
    return v.Size() ? DocumentError("empty") : Core::RuntimeResult::Success();
}
Core::RuntimeResult NoDeps(WorldValue, const void*, CodecDependencies& d) {
    d = {};
    return Core::RuntimeResult::Success();
}
GameFramework::PlayCreateResult MakeOwner(GameFramework::PlayLevel l,
                                          const GameFramework::PlaySpawnDesc& d, const void*) {
    return l.Create<TestOwner>(d);
}
GameFramework::PlayComponentCreateResult MakeBehavior(GameFramework::ComponentBuilder& b,
                                                      const GameFramework::ComponentSpawnDesc& d,
                                                      const void*) {
    if (d.key == "earlier") {
        auto r = b.AddComponent<Behavior>(d);
        prior = r.component;
        return r;
    }
    if (mode == 1)
        return {Core::RuntimeResult::Success(), {}};
    if (mode == 2)
        return {Core::RuntimeResult::Success(), b.Root()};
    if (mode == 3) {
        auto r = b.AddComponent<Behavior>(d);
        r.component = foreign;
        return r;
    }
    if (mode == 4)
        return b.AddComponent<GameFramework::SceneComponent>(d);
    if (mode == 5) {
        auto saved = prior;
        auto r = b.AddComponent<Behavior>(d);
        r.component = saved;
        return r;
    }
    if (mode == 8)
        return b.AddComponent<Behavior>({"wrong_key"});
    auto r = b.AddComponent<Behavior>(d);
    prior = r.component;
    if (mode == 6)
        b.AddComponent<Behavior>({"extra"});
    if (mode == 7)
        r.result = DocumentError("failure after admission");
    return r;
}
void Register(WorldTypeRegistry& r) {
    JET_CHECK(r.Register({"test.owner", 1, &TestOwner::StaticClass(), Empty, NoDeps, MakeOwner}));
    JET_CHECK(r.RegisterBuiltinComponents());
    JET_CHECK(r.RegisterComponent(
        {"test.behavior", 1, &Behavior::StaticClass(), Empty, NoDeps, MakeBehavior}));
}
}
JET_TEST("Level v3 strict keys graph and saved camera targets reject before constructors") {
    auto camera = Member("camera", "jet.camera", Lens());
    auto good = Level(
        A({Member("child", "jet.scene", T({}), T({{"parent", S("parent")}, {"transform", TRS(3)}})),
           Member("parent"), camera}),
        T({{"object", S(ownerId)}, {"component", S("camera")}}));
    WorldValue v;
    LevelDocument d;
    JET_CHECK(DecodeWorldValue({good.data(), good.size()}, v) && DecodeLevelDocument(v, d));
    for (auto members : {A({Member("@root")}), A({Member("Bad")}), A({Member("a"), Member("a")}),
                         A({Member("a", "jet.scene", T({}), T({{"parent", S("missing")}}))}),
                         A({Member("a", "jet.scene", T({}), T({{"parent", S("b")}})),
                            Member("b", "jet.scene", T({}), T({{"parent", S("a")}}))})}) {
        auto bytes = Level(members);
        JET_CHECK(DecodeWorldValue({bytes.data(), bytes.size()}, v));
        JET_CHECK(!DecodeLevelDocument(v, d));
    }
    WorldTypeRegistry registry;
    Register(registry);
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    PlanPool pool({storage.get(), 4 * 1024 * 1024});
    ownerConstructors = componentConstructors = 0;
    for (auto members :
         {A({Member("camera", "jet.scene")}), A({Member("other", "jet.camera", Lens())}),
          A({Member("camera", "jet.camera", Lens(0))}),
          A({Member("camera", "test.behavior", T({}), T({}))})}) {
        Fixture f(Level(members, T({{"object", S(ownerId)}, {"component", S("camera")}})));
        Detail::PreparedLevel plan(pool);
        JET_CHECK(!plan.Decode(f.Payload(), f.catalog, registry));
        JET_CHECK(ownerConstructors == 0 && componentConstructors == 0);
    }
    JET_CHECK(pool.UsedBytes() == 0);
}
JET_TEST(
    "Component codecs keep runtime metadata distinct and reject versions dependencies and pool expansion purely") {
    WorldTypeRegistry r;
    Register(r);
    JET_CHECK(
        !r.RegisterComponent({"Bad", 1, &Behavior::StaticClass(), Empty, NoDeps, MakeBehavior}));
    JET_CHECK(!r.RegisterComponent(
        {"test.zero", 0, &Behavior::StaticClass(), Empty, NoDeps, MakeBehavior}));
    auto storage = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    PlanPool pool({storage.get(), 4 * 1024 * 1024});
    for (auto member : {Member("child", "unknown"),
                        Member("child", "jet.mesh",
                               T({{"mesh", S(ownerId)},
                                  {"material", S("79c77b44-ef79-4b40-a42a-5c1d29b90002")}})),
                        Member("child", "test.behavior", T({}), T({}))}) {
        Fixture f(Level(A({member})));
        Detail::PreparedLevel p(pool);
        JET_CHECK(!p.Decode(f.Payload(), f.catalog, r));
    }
    Fixture f(Level(A({Member("child")})));
    {
        std::uint8_t small[128];
        PlanPool tiny({small, sizeof(small)});
        Detail::PreparedLevel p(tiny);
        JET_CHECK(!p.Decode(f.Payload(), f.catalog, r));
    }
    JET_CHECK(pool.UsedBytes() == 0);
}

namespace {
class LegacyProvider final : public GameFramework::IPlayLevelContentSession {
public:
    bool clear = false, fail = false;
    GameFramework::PlayObjectRef expected{};
    Core::RuntimeResult Populate(std::uint32_t, GameFramework::PlayLevel,
                                 GameFramework::PlayViewpoint& view) override {
        JET_CHECK(view.object == expected);
        if (clear)
            view = {};
        return fail ? DocumentError("legacy failure") : Core::RuntimeResult::Success();
    }
    EngineRuntime::GameCleanupResult CloseChecked() override {
        return {};
    }
};
void CheckLegacyDelegate(GameFramework::PlayObjectRef owner) {
    LegacyProvider provider;
    provider.expected = owner;
    GameFramework::StartupViewSelection selection;
    selection.kind = GameFramework::StartupViewKind::LegacyOwner;
    selection.viewpoint.object = owner;
    JET_CHECK(provider.PopulateWithViewSelection(0, {}, selection) &&
              selection.kind == GameFramework::StartupViewKind::LegacyOwner &&
              selection.viewpoint.object == owner);
    provider.clear = true;
    provider.fail = true;
    JET_CHECK(!provider.PopulateWithViewSelection(0, {}, selection) &&
              selection.viewpoint.object == owner);
    provider.fail = false;
    JET_CHECK(provider.PopulateWithViewSelection(0, {}, selection) &&
              selection.kind == GameFramework::StartupViewKind::None &&
              !selection.viewpoint.object.IsValid());
}
class ObservedSource final : public EngineRuntime::IGameInstanceSource {
public:
    explicit ObservedSource(EngineRuntime::IGameInstanceSource& s) : inner(s) {
    }
    EngineRuntime::IGameInstanceSource& inner;
    EngineRuntime::IGameInstance* session = nullptr;
    Core::RuntimeResult Create(EngineRuntime::GameInstancePtr& out) override {
        auto r = inner.Create(out);
        if (r)
            session = out.get();
        return r;
    }
    EngineRuntime::SourceResourceRequirements ResourceRequirements() const noexcept override {
        return inner.ResourceRequirements();
    }
    EngineRuntime::SourceBootOptions BootOptions() const noexcept override {
        return inner.BootOptions();
    }
};
class MemoryBytes final : public Asset::IAssetByteSource {
public:
    std::map<std::string, const Bytes*> files;
    Asset::ByteView slice{};
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& d,
                                  Asset::ByteReadTicket& out) override {
        auto at = files.find(d.relativePath);
        if (at == files.end() || d.offset > at->second->size() ||
            d.byteCount > at->second->size() - d.offset)
            return DocumentError("Test byte bounds");
        slice = {at->second->data() + d.offset, d.byteCount};
        out = MakeTicket(1, 1);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket, Asset::ByteReadCompletion& out) override {
        out.state = Asset::ByteReadState::Ready;
        out.bytes = slice;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket) override {
        return Core::RuntimeResult::Success();
    }
};
class Game final : public GameFramework::PlayGame {};
Core::Owned<GameFramework::PlayGame> MakeGame() {
    return std::make_unique<Game>();
}
void Boot(EngineRuntime::EngineRuntime& runtime) {
    JET_CHECK(runtime.Initialize({}));
    for (unsigned i = 0;
         i < 32 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing; ++i)
        (void)runtime.Tick(0, {});
}
Core::Owned<EngineRuntime::IGameInstanceSource> Source(const Asset::ProjectContentDesc& catalog,
                                                       Asset::AssetId root,
                                                       GameFramework::PlayLimits limits = {}) {
    EngineRuntime::SourceBootOptions boot;
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    boot.level = root;
    boot.catalog = &catalog;
    WorldTypeCodec owner{"test.owner", 1, &TestOwner::StaticClass(), Empty, NoDeps, MakeOwner};
    ComponentTypeCodec member{"test.behavior", 1,      &Behavior::StaticClass(),
                              Empty,           NoDeps, MakeBehavior};
    Core::Owned<EngineRuntime::IGameInstanceSource> out;
    JET_CHECK(CreateLevelStreamingApplication(MakeGame, limits, catalog, boot, &owner, 1, &member,
                                              1, out));
    return out;
}
}
JET_TEST("Authored forward graph matches code composition and source camera binds after Start") {
    for (bool code : {false, true}) {
        codeComposition = code;
        mode = 0;
        observedX = 0;
        ownerStarts = ownerComposes = 0;
        auto members = code ? A({})
                            : A({Member("child", "jet.scene", T({}),
                                        T({{"parent", S("parent")}, {"transform", TRS(3)}})),
                                 Member("parent"), Member("camera", "jet.camera", Lens())});
        Fixture f(Level(members,
                        code ? Bytes{} : T({{"object", S(ownerId)}, {"component", S("camera")}})));
        Asset::CookedFileDesc file{"Cooked/main.jec", f.desc};
        JET_CHECK(Asset::SetProjectCatalog(&file, 1, nullptr, 0, f.catalog));
        MemoryBytes io;
        io.files[file.path] = &f.bytes;
        Tests::NullRenderBackend graphics;
        auto source = Source(f.catalog, f.desc.id);
        ObservedSource observed(*source);
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, observed, 25100 + code,
                                             EngineRuntime::RuntimeFailureInjection{}, &io,
                                             &f.catalog));
        Boot(runtime);
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Ready &&
                  ownerStarts == 1 && ownerComposes == 1 && observedX == 5);
        JET_CHECK(runtime.Objects().AliveCount() == 5 &&
                  runtime.CurrentWorld()->AliveEntityCount() == 4);
        JET_CHECK(observed.session &&
                  observed.session->CurrentViewpoint().entity.IsValid() == !code);
        if (!code) {
            auto view = observed.session->CurrentViewpoint();
            JET_CHECK(view.nearPlane == .1f && view.farPlane == 1000.f);
        }
        JET_CHECK(runtime.ContentResources().memory.planCurrent == 0);
        CheckLegacyDelegate(composedOwner);
        JET_CHECK(runtime.FinalizeShutdown());
    }
    codeComposition = false;
}
JET_TEST(
    "Lying component constructors reject invalid root foreign wrong type preexisting extra and failure admissions atomically") {
    codeComposition = false;
    for (int m = 0; m <= 8; ++m) {
        mode = m;
        ownerComposes = ownerStarts = 0;
        Fixture f(Level(A({Member("earlier", "test.behavior"), Member("child", "test.behavior")})));
        Asset::CookedFileDesc file{"Cooked/main.jec", f.desc};
        JET_CHECK(Asset::SetProjectCatalog(&file, 1, nullptr, 0, f.catalog));
        MemoryBytes io;
        io.files[file.path] = &f.bytes;
        Tests::NullRenderBackend graphics;
        auto source = Source(f.catalog, f.desc.id);
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 25200 + m,
                                             EngineRuntime::RuntimeFailureInjection{}, &io,
                                             &f.catalog));
        Boot(runtime);
        JET_CHECK(
            runtime.GetStartupStatus().state ==
            (m == 0 ? EngineRuntime::StartupState::Ready : EngineRuntime::StartupState::Failed));
        if (m == 0) {
            foreign = prior;
            JET_CHECK(ownerComposes == 1 && ownerStarts == 1);
        } else
            JET_CHECK(ownerComposes == 0 && ownerStarts == 0 &&
                      runtime.Objects().AliveCount() == 0);
        JET_CHECK(runtime.FinalizeShutdown());
    }
    mode = 0;
}
JET_TEST(
    "Declared components and mandatory roots reject aggregate native or count overflow before owner construction") {
    for (unsigned control = 0; control < 3; ++control) {
        Fixture f(Level(A({Member("child")})));
        Asset::CookedFileDesc file{"Cooked/main.jec", f.desc};
        JET_CHECK(Asset::SetProjectCatalog(&file, 1, nullptr, 0, f.catalog));
        MemoryBytes io;
        io.files[file.path] = &f.bytes;
        Tests::NullRenderBackend graphics;
        GameFramework::PlayLimits limits;
        if (control == 0)
            limits.maxComponents = 1;
        if (control == 1)
            limits.maxComponentsPerOwner = 1;
        if (control == 2)
            limits.nativeObjectBytes = sizeof(TestOwner) + sizeof(GameFramework::SceneComponent);
        auto source = Source(f.catalog, f.desc.id, limits);
        ownerConstructors = 0;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 25300 + control,
                                             EngineRuntime::RuntimeFailureInjection{}, &io,
                                             &f.catalog));
        Boot(runtime);
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed &&
                  ownerConstructors == 0);
        JET_CHECK(runtime.FinalizeShutdown());
    }
}

JET_TEST(
    "Component preload Loaded holds charged plans with zero constructors and activation consumes retained decode") {
    mode = 0;
    codeComposition = false;
    Fixture main(T({{"format", S("jetlevel")},
                    {"version", I(3)},
                    {"name", S("Empty")},
                    {"dependencies", A({})},
                    {"objects", A({})}}));
    Fixture target(Level(A({Member("child", "test.behavior")})));
    target.desc.id.bytes[0] = 10;
    target.bytes[16] = 10;
    target.desc.digest = Asset::ComputeSha256({target.bytes.data(), target.bytes.size()});
    std::array<Asset::CookedFileDesc, 2> files{
        {{"Cooked/main.jec", main.desc}, {"Cooked/target.jec", target.desc}}};
    Asset::ProjectContentDesc catalog;
    JET_CHECK(Asset::SetProjectCatalog(files.data(), 2, nullptr, 0, catalog));
    MemoryBytes io;
    io.files[files[0].path] = &main.bytes;
    io.files[files[1].path] = &target.bytes;
    Tests::NullRenderBackend graphics;
    auto source = Source(catalog, main.desc.id);
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 25400,
                                         EngineRuntime::RuntimeFailureInjection{}, &io, &catalog));
    Boot(runtime);
    JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Ready);
    ownerConstructors = componentConstructors = 0;
    EngineRuntime::LevelRequestReceipt loaded;
    JET_CHECK(
        runtime.RequestStreamLevel(target.desc.id, EngineRuntime::LevelTarget::Loaded, loaded));
    EngineRuntime::LevelOperationStatus status;
    for (unsigned i = 0; i < 32; ++i) {
        JET_CHECK(runtime.Tick(0, {}) && runtime.LevelStatus(loaded.operation, status));
        if (status.state == EngineRuntime::ContentOperationState::Succeeded)
            break;
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded && ownerConstructors == 0 &&
              componentConstructors == 0 && runtime.Objects().AliveCount() == 0 &&
              runtime.ContentResources().memory.planCurrent > 0);
    const auto decodes = pureDecodes;
    EngineRuntime::LevelRequestReceipt active;
    JET_CHECK(
        runtime.RequestStreamLevel(target.desc.id, EngineRuntime::LevelTarget::Active, active));
    for (unsigned i = 0; i < 32 && runtime.Objects().AliveCount() == 0; ++i)
        JET_CHECK(runtime.Tick(0, {}));
    JET_CHECK(pureDecodes == decodes && ownerConstructors == 1 && componentConstructors == 1 &&
              runtime.Objects().AliveCount() == 3 &&
              runtime.ContentResources().memory.planCurrent == 0);
    JET_CHECK(runtime.FinalizeShutdown());
}
JET_TEST(
    "V3 owner plus component custom data and block depth stay bounded before codec construction") {
    auto large = T({{"a", S(std::string(4096, 'x'))},
                    {"b", S(std::string(4096, 'x'))},
                    {"c", S(std::string(4096, 'x'))},
                    {"d", S(std::string(4096, 'x'))}});
    auto deep = T({});
    for (unsigned i = 0; i < 9; ++i)
        deep = T({{"nested", deep}});
    for (auto data : {large, deep}) {
        auto bytes = Level(A({Member("child", "test.behavior", data)}));
        WorldValue value;
        LevelDocument d;
        JET_CHECK(DecodeWorldValue({bytes.data(), bytes.size()}, value));
        JET_CHECK(!DecodeLevelDocument(value, d));
    }
}

namespace {
int destroyedComponentConfigs = 0;
struct CountedConfig {
    ~CountedConfig() noexcept {
        ++destroyedComponentConfigs;
    }
};
Core::RuntimeResult ExpandedConfig(WorldValue, PlanDecodeContext& storage, const void*& out) {
    CountedConfig* config = nullptr;
    auto r = storage.Create(config);
    if (!r)
        return r;
    void* bytes = nullptr;
    r = storage.Allocate(2 * 1024 * 1024, 64, bytes);
    if (r)
        out = config;
    return r;
}
}
JET_TEST(
    "Component config destructors and multiple preparation owners share one charged pool without leaks") {
    WorldTypeRegistry registry;
    Register(registry);
    JET_CHECK(registry.RegisterComponent(
        {"test.expanded", 1, &Behavior::StaticClass(), ExpandedConfig, NoDeps, MakeBehavior}));
    Fixture f(Level(A({Member("child", "test.expanded")})));
    auto bytes = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    PlanPool pool({bytes.get(), 4 * 1024 * 1024});
    const auto before = destroyedComponentConfigs;
    const auto constructors = ownerConstructors + componentConstructors;
    {
        Detail::PreparedLevel retained(pool);
        JET_CHECK(retained.Decode(f.Payload(), f.catalog, registry));
        const auto used = pool.UsedBytes();
        JET_CHECK(used > 2 * 1024 * 1024);
        {
            Detail::PreparedLevel second(pool);
            JET_CHECK(!second.Decode(f.Payload(), f.catalog, registry));
        }
        JET_CHECK(pool.UsedBytes() == used && destroyedComponentConfigs == before + 1);
    }
    JET_CHECK(pool.UsedBytes() == 0 && destroyedComponentConfigs == before + 2 &&
              ownerConstructors + componentConstructors == constructors);
}
JET_TEST(
    "V3 aggregate owner and component custom data cannot exceed the shared 512 KiB Level cap") {
    auto data = T({{"a", S(std::string(4096, 'x'))},
                   {"b", S(std::string(4096, 'x'))},
                   {"c", S(std::string(4096, 'x'))}});
    Bytes members{5};
    U32(members, 43);
    for (unsigned i = 0; i < 43; ++i) {
        auto member = Member("part_" + std::to_string(i), "test.behavior", data);
        members.insert(members.end(), member.begin(), member.end());
    }
    auto bytes = Level(members);
    WorldValue value;
    LevelDocument d;
    JET_CHECK(bytes.size() < 1024 * 1024 && DecodeWorldValue({bytes.data(), bytes.size()}, value));
    JET_CHECK(!DecodeLevelDocument(value, d));
}

JET_TEST("Component preload cancellation releases validated plans without constructing gameplay") {
    mode = 0;
    codeComposition = false;
    Fixture main(T({{"format", S("jetlevel")},
                    {"version", I(3)},
                    {"name", S("Empty")},
                    {"dependencies", A({})},
                    {"objects", A({})}}));
    Fixture target(Level(A({Member("child", "test.behavior")})));
    target.desc.id.bytes[0] = 11;
    target.bytes[16] = 11;
    target.desc.digest = Asset::ComputeSha256({target.bytes.data(), target.bytes.size()});
    std::array<Asset::CookedFileDesc, 2> files{
        {{"Cooked/main.jec", main.desc}, {"Cooked/target.jec", target.desc}}};
    Asset::ProjectContentDesc catalog;
    JET_CHECK(Asset::SetProjectCatalog(files.data(), 2, nullptr, 0, catalog));
    MemoryBytes io;
    io.files[files[0].path] = &main.bytes;
    io.files[files[1].path] = &target.bytes;
    Tests::NullRenderBackend graphics;
    auto source = Source(catalog, main.desc.id);
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *source, 25401,
                                         EngineRuntime::RuntimeFailureInjection{}, &io, &catalog));
    Boot(runtime);
    JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Ready);
    ownerConstructors = componentConstructors = 0;
    EngineRuntime::LevelRequestReceipt loaded;
    JET_CHECK(
        runtime.RequestStreamLevel(target.desc.id, EngineRuntime::LevelTarget::Loaded, loaded));
    EngineRuntime::LevelOperationStatus status;
    for (unsigned i = 0; i < 32; ++i) {
        JET_CHECK(runtime.Tick(0, {}) && runtime.LevelStatus(loaded.operation, status));
        if (status.actual == EngineRuntime::LevelActualState::Loaded)
            break;
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded &&
              runtime.ContentResources().memory.planCurrent > 0);
    EngineRuntime::LevelRequestReceipt unloaded;
    JET_CHECK(
        runtime.RequestStreamLevel(target.desc.id, EngineRuntime::LevelTarget::Unloaded, unloaded));
    for (unsigned i = 0; i < 32; ++i) {
        JET_CHECK(runtime.Tick(0, {}) && runtime.LevelStatus(unloaded.operation, status));
        if (status.state == EngineRuntime::ContentOperationState::Succeeded)
            break;
    }
    JET_CHECK(status.state == EngineRuntime::ContentOperationState::Succeeded &&
              runtime.ContentResources().memory.planCurrent == 0 &&
              runtime.Objects().AliveCount() == 0 && ownerConstructors == 0 &&
              componentConstructors == 0);
    JET_CHECK(runtime.FinalizeShutdown());
}

namespace {

bool jetMeshV2Verified = false;
Asset::AssetId jetMeshV2MatOverride{};
Asset::MeshSectionsView jetMeshV2ExpectedView{};

class JetMeshV2Owner final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(JetMeshV2Owner, GameFramework::PlayObject)
protected:
    Core::RuntimeResult OnStart() override {
        auto fail = [](const char* msg) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                "Test.JetMeshV2", msg);
        };
        auto found = FindComponentByKey<GameFramework::StaticMeshComponent>("hull");
        if (!found || !found.borrow)
            return fail("FindComponentByKey hull failed");
        return found.borrow.Use([&](GameFramework::StaticMeshComponent& mesh) {
            std::array<GameFramework::PlayMaterialSlotState, Asset::kMaxMeshSlots> states{};
            const auto list = mesh.GetSlotStates(states.data(), states.size());
            if (!list || list.required != jetMeshV2ExpectedView.slotCount ||
                list.written != jetMeshV2ExpectedView.slotCount)
                return fail("GetSlotStates mismatch");
            std::uint32_t overriddenSlot = Asset::kMaxMeshSlots;
            for (std::uint32_t i = 0; i < jetMeshV2ExpectedView.slotCount; ++i) {
                if (states[i].key != jetMeshV2ExpectedView.slots[i].key)
                    return fail("slot key mismatch");
                if (i > 0 && !(states[i - 1].key < states[i].key))
                    return fail("slot keys unsorted");
                if (states[i].baseMaterial != jetMeshV2ExpectedView.slots[i].defaultMaterial)
                    return fail("baseMaterial mismatch");
                if (states[i].used && overriddenSlot == Asset::kMaxMeshSlots &&
                    states[i].origin ==
                        GameFramework::PlayMaterialOverrideOrigin::InstanceOverride) {
                    overriddenSlot = i;
                    if (states[i].effectiveMaterial != jetMeshV2MatOverride)
                        return fail("override effective mismatch");
                } else {
                    const auto expectedOrigin =
                        (states[i].used || states[i].baseMaterial.IsValid())
                            ? GameFramework::PlayMaterialOverrideOrigin::MeshDefault
                            : GameFramework::PlayMaterialOverrideOrigin::None;
                    if (states[i].origin != expectedOrigin)
                        return fail("non-override origin mismatch");
                    if (states[i].effectiveMaterial !=
                        jetMeshV2ExpectedView.slots[i].defaultMaterial)
                        return fail("non-override effective mismatch");
                }
            }
            if (overriddenSlot >= jetMeshV2ExpectedView.slotCount)
                return fail("missing overriddenSlot");
            if (mesh.ClearVisual())
                return fail("ClearVisual should reject");
            if (mesh.SetMesh(jetMeshV2ExpectedView.assetId))
                return fail("SetMesh should reject");
            if (mesh.SetMaterial(jetMeshV2MatOverride))
                return fail("SetMaterial should reject");
            if (mesh.SetVisual({jetMeshV2ExpectedView.assetId, jetMeshV2MatOverride}))
                return fail("SetVisual should reject");

            const auto slotKey = jetMeshV2ExpectedView.slots[overriddenSlot].key.View();
            if (auto r = mesh.ResetMaterialOverride(slotKey); !r)
                return r;
            GameFramework::PlayMaterialSlotState afterReset{};
            if (auto r = mesh.FindSlotState(slotKey, afterReset); !r)
                return r;
            if (afterReset.origin != GameFramework::PlayMaterialOverrideOrigin::MeshDefault ||
                afterReset.effectiveMaterial !=
                    jetMeshV2ExpectedView.slots[overriddenSlot].defaultMaterial)
                return fail("afterReset mismatch");
            if (auto r = mesh.ClearMaterialOverrides(); !r)
                return r;
            jetMeshV2Verified = true;
            return Core::RuntimeResult::Success();
        });
    }
};
JET_OBJECT_IMPL(JetMeshV2Owner, GameFramework::PlayObject)

using SectionedV2Graphics = JetEngine::Tests::ResidencyTestBackend;

} // namespace

JET_TEST(
    "V4 direct jet.mesh v2 initial overrides preserve stable slot order, InstanceOverride origin, and baseline hook") {
    const auto* env = std::getenv("JETENGINE_COOKED_FIXTURES");
    const std::string root = env ? env : "DerivedData/CookedFixtures";
    const std::array<const char*, 7> names{
        "MeshSections/tex_a.jec",      "MeshSections/tex_b.jec", "MeshSections/mat_a.jec",
        "MeshSections/mat_b.jec",      "MeshSections/mat_c.jec", "MeshSections/mat_unused.jec",
        "MeshSections/mesh_valid.jec",
    };
    std::array<std::string, 8> paths{};
    std::array<Bytes, 8> rawFiles{};
    std::array<Asset::CookedFileDesc, 8> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    std::size_t shaderCount = 0;

    std::ifstream idx(root + "/MeshSections/index.txt");
    JET_CHECK(idx.good());
    std::string rel, idStr, keyStr, digStr;
    unsigned kind = 0;
    std::uint64_t sz = 0;
    while (idx >> rel >> kind >> idStr >> keyStr >> digStr >> sz) {
        for (std::size_t i = 0; i < 7; ++i) {
            if (rel != names[i])
                continue;
            paths[i] = "Cooked/" + rel;
            files[i].path = paths[i].c_str();
            JET_CHECK(Asset::TryParseAssetId(idStr, files[i].payload.id));
            JET_CHECK(Asset::TryParseContentKey(keyStr, files[i].payload.key));
            JET_CHECK(Asset::TryParseContentKey(digStr, files[i].payload.digest));
            files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
            files[i].payload.byteSize = sz;
            std::ifstream in(root + "/" + rel, std::ios::binary);
            rawFiles[i] = Bytes{std::istreambuf_iterator<char>(in), {}};
            Asset::CookedPayloadView pv{};
            JET_CHECK(Asset::ValidateCookedPayload({rawFiles[i].data(), rawFiles[i].size()},
                                                   files[i].payload, {}, pv));
            if (i == 6) {
                JET_CHECK(Asset::DecodeMeshSections(pv, jetMeshV2ExpectedView));
            } else if (kind == 3) {
                Asset::ContentKey sk{};
                std::copy_n(rawFiles[i].data() + pv.chunks[0].offset + 16, 32, sk.bytes.begin());
                bool seen = false;
                for (std::size_t s = 0; s < shaderCount; ++s) {
                    if (shaders[s].key == sk)
                        seen = true;
                }
                if (!seen && shaderCount < shaders.size()) {
                    auto& sh = shaders[shaderCount++];
                    sh.key = sk;
                    sh.variant = rawFiles[i][pv.chunks[0].offset + 8];
                    sh.layoutKey = sh.variant;
                    sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                    sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                }
            }
        }
    }
    for (std::size_t i = 0; i < 7; ++i) {
        JET_CHECK(files[i].payload.id.IsValid());
    }

    // Also verify ApplyMeshSectionsToConfig baseline hook sets ModelNode mask when model baseline present.
    {
        Detail::SectionedMeshConfig cfg{};
        cfg.settings.mesh = files[6].payload.id;
        cfg.nodeBaseline.count = 1;
        cfg.nodeBaseline.entries[0].key = jetMeshV2ExpectedView.slots[0].key;
        cfg.nodeBaseline.entries[0].material = files[4].payload.id;
        Asset::ProjectContentDesc dummyCat{};
        JET_CHECK(Asset::SetProjectCatalog(files.data(), 7, shaders.data(), shaderCount, dummyCat));
        JET_CHECK(Detail::ApplyMeshSectionsToConfig(cfg, jetMeshV2ExpectedView, dummyCat));
        JET_CHECK(cfg.settings.modelNodeMask == 1u &&
                  cfg.settings.baseMaterials[0] == files[4].payload.id &&
                  cfg.settings.baseMaterials[1] == jetMeshV2ExpectedView.slots[1].defaultMaterial);
    }

    std::uint32_t firstUsed = 0;
    while (firstUsed < jetMeshV2ExpectedView.slotCount &&
           (jetMeshV2ExpectedView.usedSlotMask & (1u << firstUsed)) == 0u) {
        ++firstUsed;
    }
    JET_CHECK(firstUsed < jetMeshV2ExpectedView.slotCount);
    jetMeshV2MatOverride = files[4].payload.id;

    Bytes matsTable = T({{std::string(jetMeshV2ExpectedView.slots[firstUsed].key.View()),
                          S(Asset::ToString(jetMeshV2MatOverride))}});
    Bytes meshCompData =
        T({{"materials", matsTable}, {"mesh", S(Asset::ToString(files[6].payload.id))}});
    Bytes comps{5};
    U32(comps, 1);
    {
        auto c = T({{"data", meshCompData},
                    {"dataVersion", I(2)},
                    {"key", S("hull")},
                    {"scene", T({{"parent", S("@root")}})},
                    {"type", S("jet.mesh")},
                    {"updateEnabled", {1, 0}}});
        comps.insert(comps.end(), c.begin(), c.end());
    }
    Bytes ownerObj = T({{"components", comps},
                        {"data", T({})},
                        {"dataVersion", I(1)},
                        {"id", S("01020304-0506-4708-890a-0b0c0d0e0f10")},
                        {"name", S("V2Shell")},
                        {"transform", TRS(0)},
                        {"type", S("test.v2owner")},
                        {"updateEnabled", {1, 0}},
                        {"visible", {1, 1}}});
    Bytes objs{5};
    U32(objs, 1);
    objs.insert(objs.end(), ownerObj.begin(), ownerObj.end());

    // Build sorted level dependencies: [mesh_valid, mat_c].
    std::vector<Asset::AssetId> depIds{files[6].payload.id, files[4].payload.id};
    std::sort(depIds.begin(), depIds.end(),
              [](const Asset::AssetId& a, const Asset::AssetId& b) { return a.bytes < b.bytes; });
    Bytes deps{5};
    U32(deps, static_cast<std::uint32_t>(depIds.size()));
    for (const auto& d : depIds) {
        auto ds = S(Asset::ToString(d));
        deps.insert(deps.end(), ds.begin(), ds.end());
    }
    Bytes levelBody = T({{"dependencies", deps},
                         {"format", S("jetlevel")},
                         {"name", S("V2Overrides")},
                         {"objects", objs},
                         {"version", I(4)}});

    // Pack cooked JETCOOK2 LevelDocument with sorted dependency table.
    Bytes depRows;
    for (const auto& did : depIds) {
        for (std::size_t i = 0; i < 7; ++i) {
            if (files[i].payload.id == did) {
                depRows.insert(depRows.end(), did.bytes.begin(), did.bytes.end());
                depRows.insert(depRows.end(), files[i].payload.key.bytes.begin(),
                               files[i].payload.key.bytes.end());
            }
        }
    }
    const std::uint32_t bodyLen = static_cast<std::uint32_t>(levelBody.size());
    const std::uint32_t depCount = static_cast<std::uint32_t>(depIds.size());
    const std::uint32_t totalLen = 160u + bodyLen + depCount * 48u;
    Bytes levelBytes(160u, 0);
    auto put32 = [&](unsigned at, std::uint32_t n) {
        for (unsigned k = 0; k < 4; ++k)
            levelBytes[at + k] = static_cast<std::uint8_t>(n >> (8 * k));
    };
    std::memcpy(levelBytes.data(), "JETCOOK2", 8);
    put32(8, 2);
    put32(12, 96);
    Asset::CookedPayloadDesc levelDesc{};
    levelDesc.id.bytes[0] = 0x55;
    levelDesc.key.bytes[0] = 0x56;
    levelDesc.kind = Asset::AssetKind::LevelDocument;
    levelBytes[16] = 0x55;
    levelBytes[32] = 0x56;
    put32(64, totalLen);
    put32(72, 96);
    put32(80, 2);
    put32(84, 5);
    put32(96, 0x4c415644);
    put32(100, 1);
    put32(104, 160);
    put32(112, bodyLen);
    put32(124, 1);
    put32(128, 0x53504544);
    put32(132, depCount);
    put32(136, 160u + bodyLen);
    put32(144, depCount * 48u);
    put32(152, 48);
    levelBytes.insert(levelBytes.end(), levelBody.begin(), levelBody.end());
    levelBytes.insert(levelBytes.end(), depRows.begin(), depRows.end());
    levelDesc.byteSize = levelBytes.size();
    levelDesc.digest = Asset::ComputeSha256({levelBytes.data(), levelBytes.size()});

    paths[7] = "Cooked/v2_overrides.jec";
    files[7] = {paths[7].c_str(), levelDesc};
    Asset::ProjectContentDesc catalog{};
    JET_CHECK(Asset::SetProjectCatalog(files.data(), 8, shaders.data(), shaderCount, catalog));

    MemoryBytes io;
    for (std::size_t i = 0; i < 7; ++i) {
        io.files[paths[i]] = &rawFiles[i];
    }
    io.files[paths[7]] = &levelBytes;

    EngineRuntime::SourceBootOptions boot{};
    boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
    boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    boot.level = levelDesc.id;
    boot.catalog = &catalog;
    const SceneFramework::WorldTypeCodec ownerCodec{
        "test.v2owner",
        1,
        &JetMeshV2Owner::StaticClass(),
        Empty,
        NoDeps,
        +[](GameFramework::PlayLevel lvl, const GameFramework::PlaySpawnDesc& spawn, const void*) {
            return lvl.Create<JetMeshV2Owner>(spawn);
        }};
    Core::Owned<EngineRuntime::IGameInstanceSource> src;
    JET_CHECK(CreateLevelStreamingApplication(MakeGame, GameFramework::PlayLimits{}, catalog, boot,
                                              &ownerCodec, 1, src));

    jetMeshV2Verified = false;
    SectionedV2Graphics graphics;
    EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(graphics, *src, 25499,
                                         EngineRuntime::RuntimeFailureInjection{}, &io, &catalog));
    Boot(runtime);
    JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Ready);
    JET_CHECK(jetMeshV2Verified);
    JET_CHECK(runtime.FinalizeShutdown());
}
