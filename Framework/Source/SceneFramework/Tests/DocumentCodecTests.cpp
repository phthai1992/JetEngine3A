#include "WorldValue.h"
#include "WorldTypeRegistry.h"
#include "WorldDocument.h"
#include "Host/ContentCheck.h"
#include "Host/LevelStreamingApplication.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include "DirectionalLightComponent.h"
#include "PointLightComponent.h"
#include "SpotLightComponent.h"
#include "SkyLightComponent.h"
#include "EngineRuntime.h"
#include "AssetSessionService.h"
#include "NullRenderBackend.h"
#include "ResidencyTestBackend.h"
#include "MeshSections.h"
#include "TestFramework.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>
#include <map>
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
using namespace JetEngine::SceneFramework;
namespace {
using Wire = std::vector<std::uint8_t>;
void Wire32(Wire& out, std::uint32_t n) {
    for (unsigned i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(n >> (i * 8)));
}
Wire WireText(std::string_view text) {
    Wire out{4};
    Wire32(out, static_cast<std::uint32_t>(text.size()));
    out.insert(out.end(), text.begin(), text.end());
    return out;
}
Wire WireInt(std::uint64_t n) {
    Wire out{2};
    for (unsigned i = 0; i < 8; ++i)
        out.push_back(static_cast<std::uint8_t>(n >> (i * 8)));
    return out;
}
Wire WireArray(std::initializer_list<Wire> values) {
    Wire out{5};
    Wire32(out, static_cast<std::uint32_t>(values.size()));
    for (auto& v : values)
        out.insert(out.end(), v.begin(), v.end());
    return out;
}
Wire WireTable(std::map<std::string, Wire> fields) {
    Wire out{6};
    Wire32(out, static_cast<std::uint32_t>(fields.size()));
    for (auto& field : fields) {
        Wire32(out, static_cast<std::uint32_t>(field.first.size()));
        out.insert(out.end(), field.first.begin(), field.first.end());
        out.insert(out.end(), field.second.begin(), field.second.end());
    }
    return out;
}
Wire EmptyLevel(std::uint32_t version, Wire initial = WireArray({})) {
    return WireTable({{"format", WireText("jetlevel")},
                      {"version", WireInt(version)},
                      {"name", WireText("Main")},
                      {"dependencies", WireArray({})},
                      {"objects", WireArray({})},
                      {"initialStreamingLevels", initial}});
}
Wire LevelEnvelope(const Wire& body, Asset::CookedPayloadDesc& descriptor,
                   Asset::AssetId dependency, Asset::ContentKey key) {
    Wire out(160, 0);
    auto put = [&](unsigned at, std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i)
            out[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    std::copy_n("JETCOOK2", 8, out.begin());
    put(8, 2);
    put(12, 96);
    descriptor.id.bytes[0] = 9;
    descriptor.key.bytes[0] = 2;
    descriptor.kind = Asset::AssetKind::LevelDocument;
    std::copy(descriptor.id.bytes.begin(), descriptor.id.bytes.end(), out.begin() + 16);
    std::copy(descriptor.key.bytes.begin(), descriptor.key.bytes.end(), out.begin() + 32);
    put(64, static_cast<std::uint32_t>(160 + body.size() + 48));
    put(72, 96);
    put(80, 2);
    put(84, 5);
    put(96, 0x4c415644);
    put(100, 1);
    put(104, 160);
    put(112, static_cast<std::uint32_t>(body.size()));
    put(124, 1);
    put(128, 0x53504544);
    put(132, 1);
    put(136, static_cast<std::uint32_t>(160 + body.size()));
    put(144, 48);
    put(152, 48);
    out.insert(out.end(), body.begin(), body.end());
    out.insert(out.end(), dependency.bytes.begin(), dependency.bytes.end());
    out.insert(out.end(), key.bytes.begin(), key.bytes.end());
    descriptor.byteSize = out.size();
    descriptor.digest = Asset::ComputeSha256({out.data(), out.size()});
    return out;
}
}
JET_TEST(
    "Level v2 accepts bounded opening references while v1 rejects extensions and failures preserve output") {
    const auto a = WireText("79c77b44-ef79-4b40-a42a-5c1d29b90001"),
               b = WireText("79c77b44-ef79-4b40-a42a-5c1d29b90002"),
               c = WireText("79c77b44-ef79-4b40-a42a-5c1d29b90003");
    LevelDocument output;
    for (auto initial : {WireArray({}), WireArray({a}), WireArray({a, b}), WireArray({a, b, c})}) {
        auto bytes = EmptyLevel(2, initial);
        WorldValue value;
        JET_CHECK(DecodeWorldValue({bytes.data(), bytes.size()}, value));
        JET_CHECK(DecodeLevelDocument(value, output));
    }
    output.name[0] = 'Z';
    for (auto bytes :
         {EmptyLevel(1), EmptyLevel(6), EmptyLevel(2, WireArray({a, a})),
          EmptyLevel(2, WireArray({a, b, c, a})), EmptyLevel(2, WireArray({WireInt(1)}))}) {
        WorldValue value;
        JET_CHECK(DecodeWorldValue({bytes.data(), bytes.size()}, value));
        JET_CHECK(!DecodeLevelDocument(value, output));
        JET_CHECK(output.name[0] == 'Z');
    }
    for (std::uint32_t ver : {4u, 5u}) {
        auto bytes = EmptyLevel(ver);
        WorldValue value;
        JET_CHECK(DecodeWorldValue({bytes.data(), bytes.size()}, value));
        JET_CHECK(DecodeLevelDocument(value, output) && output.semanticVersion == ver);
    }
}
JET_TEST(
    "Cooked Level v2 DEPS is the exact typed union while opening references never cover codec dependencies") {
    const char* text = "79c77b44-ef79-4b40-a42a-5c1d29b90001";
    Asset::AssetId child;
    JET_CHECK(CanonicalId(text, child));
    Asset::ContentKey key;
    key.bytes[0] = 4;
    auto body = EmptyLevel(2, WireArray({WireText(text)}));
    Asset::CookedPayloadDesc descriptor;
    auto bytes = LevelEnvelope(body, descriptor, child, key);
    Asset::CookedPayloadView payload;
    JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, descriptor, {}, payload));
    Asset::CookedFileDesc file{"Cooked/child.jec", descriptor};
    file.payload.id = child;
    file.payload.key = key;
    Asset::ProjectContentDesc catalog;
    JET_CHECK(Asset::SetProjectCatalog(&file, 1, nullptr, 0, catalog));
    LevelDocument output;
    JET_CHECK(DecodeCookedLevel(payload, catalog, output));
    JET_CHECK(output.semanticVersion == 2 && output.dependencyCount == 0 &&
              output.initialStreamingCount == 1);
    output.name[0] = 'Z';
    file.payload.kind = Asset::AssetKind::Mesh;
    JET_CHECK(!DecodeCookedLevel(payload, catalog, output));
    JET_CHECK(output.name[0] == 'Z');
    file.payload.kind = Asset::AssetKind::LevelDocument;
    file.payload.key.bytes[0] ^= 1;
    JET_CHECK(!DecodeCookedLevel(payload, catalog, output));
    file.payload.key = key;
    file.payload.id.bytes[0] ^= 1;
    JET_CHECK(!DecodeCookedLevel(payload, catalog, output));
    auto v1 = WireTable({{"format", WireText("jetlevel")},
                         {"version", WireInt(1)},
                         {"name", WireText("Legacy")},
                         {"dependencies", WireArray({WireText(text)})},
                         {"objects", WireArray({})}});
    bytes = LevelEnvelope(v1, descriptor, child, key);
    JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, descriptor, {}, payload));
    file.payload.id = child;
    JET_CHECK(!DecodeCookedLevel(payload, catalog, output));
}
JET_TEST("DVAL canonical scalar vectors consume exact bytes and preserve output on failure") {
    const std::uint8_t scalar[] = {2, 1, 0, 0, 0, 0, 0, 0, 0};
    WorldValue value;
    JET_CHECK(DecodeWorldValue({scalar, sizeof(scalar)}, value));
    std::int64_t number = 0;
    JET_CHECK(value.Integer(number) && number == 1);
    const std::uint8_t invalid[] = {1, 2};
    JET_CHECK(!DecodeWorldValue({invalid, sizeof(invalid)}, value));
    JET_CHECK(value.Integer(number) && number == 1);
    const std::uint8_t extra[] = {1, 0, 0};
    JET_CHECK(!DecodeWorldValue({extra, sizeof(extra)}, value));
    const std::uint8_t duplicate[] = {6, 2, 0, 0, 0, 1, 0, 0, 0, 'a', 1, 0, 1, 0, 0, 0, 'a', 1, 0};
    JET_CHECK(!DecodeWorldValue({duplicate, sizeof(duplicate)}, value));
    const std::uint8_t utf8[] = {4, 2, 0, 0, 0, 0xc0, 0x80};
    JET_CHECK(!DecodeWorldValue({utf8, sizeof(utf8)}, value));
    const std::uint8_t nul[] = {4, 1, 0, 0, 0, 0};
    JET_CHECK(DecodeWorldValue({nul, sizeof(nul)}, value));
    std::string_view text;
    JET_CHECK(value.String(text) && text.size() == 1 && text[0] == 0);
    const std::uint8_t emptyKey[] = {6, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0};
    JET_CHECK(DecodeWorldValue({emptyKey, sizeof(emptyKey)}, value));
    bool boolean = true;
    JET_CHECK(value.Get("").Boolean(boolean) && !boolean);
}
JET_TEST("Decoded native and scratch bytes charge the same pool with exact noexcept unwind") {
    alignas(std::max_align_t) std::array<std::uint8_t, 1024> bytes{};
    PlanPool pool({bytes.data(), bytes.size()});
    int destroyed = 0;
    struct Config {
        int* count;
        ~Config() noexcept {
            ++*count;
        }
    };
    {
        PlanDecodeContext context(pool);
        Config* config = nullptr;
        JET_CHECK(context.Create(config, &destroyed));
        JET_CHECK(pool.UsedBytes() >= sizeof(Config));
        void* output = reinterpret_cast<void*>(1);
        JET_CHECK(!context.Allocate(2048, alignof(Config), output));
        JET_CHECK(output == reinterpret_cast<void*>(1));
    }
    JET_CHECK(destroyed == 1 && pool.UsedBytes() == 0);
    try {
        PlanDecodeContext context(pool);
        Config* config = nullptr;
        JET_CHECK(context.Create(config, &destroyed));
        throw std::runtime_error("decode");
    } catch (...) {
    }
    JET_CHECK(destroyed == 2 && pool.UsedBytes() == 0);
}
JET_TEST(
    "Registry rejects conflicting persistence descriptors and unknown versions without constructors") {
    WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject());
    JET_CHECK(registry.RegisterSceneObject());
    JET_CHECK(registry.Find("jet.scene.object", 1));
    JET_CHECK(!registry.Find("jet.scene.object", 2));
    JET_CHECK(!registry.Find("unknown", 1));
}
JET_TEST(
    "Public cooked document decoders reject forged views without dereferencing or changing outputs") {
    Asset::CookedPayloadView forged;
    forged.descriptor.kind = Asset::AssetKind::LevelDocument;
    forged.chunkCount = 2;
    forged.chunks[0].offset = UINT64_MAX;
    LevelDocument level;
    level.name[0] = 'L';
    Asset::ProjectContentDesc catalog;
    JET_CHECK(!DecodeCookedLevel(forged, catalog, level));
    JET_CHECK(level.name[0] == 'L');
    forged.descriptor.kind = Asset::AssetKind::WorldDocument;
    WorldDocument world;
    world.name[0] = 'W';
    JET_CHECK(!DecodeCookedWorld(forged, catalog, world));
    JET_CHECK(world.name[0] == 'W');
}
namespace {
struct OnlyConfig {
    OnlyConfig(int v, int* d) noexcept : value(v), destroyed(d) {
    }
    int value = 0;
    int* destroyed = nullptr;
    ~OnlyConfig() noexcept {
        if (destroyed)
            ++*destroyed;
    }
};
int gameplayConstructors = 0, configDestructors = 0;
bool expand = false, throwDecode = false, undeclared = false;
class ConstructorOnly final : public GameFramework::PlayObject {
JET_OBJECT_BODY(ConstructorOnly, GameFramework::PlayObject)
public : explicit ConstructorOnly(const OnlyConfig&) {
        ++gameplayConstructors;
    }
};
JET_OBJECT_IMPL_NO_FACTORY(ConstructorOnly, GameFramework::PlayObject)
Core::RuntimeResult DecodeOnly(WorldValue, PlanDecodeContext& context, const void*& out) {
    OnlyConfig* config = nullptr;
    auto result = context.Create(config, 7, &configDestructors);
    if (!result)
        return result;
    if (throwDecode)
        throw std::runtime_error("pure decoder");
    if (expand) {
        void* large = nullptr;
        result = context.Allocate(4 * 1024 * 1024, 64, large);
        if (!result)
            return result;
    }
    out = config;
    return result;
}
Core::RuntimeResult ConfigDeps(WorldValue, const void*, CodecDependencies& out) {
    out = {};
    if (undeclared) {
        out.count = 1;
        out.ids[0].bytes[0] = 7;
    }
    return Core::RuntimeResult::Success();
}
GameFramework::PlayCreateResult MakeOnly(GameFramework::PlayLevel level,
                                         const GameFramework::PlaySpawnDesc& spawn,
                                         const void* value) {
    return level.Create<ConstructorOnly>(spawn, *static_cast<const OnlyConfig*>(value));
}
}
JET_TEST(
    "Real constructor-only codecs preflight without construction and unwind native expansion exceptions and uncovered dependencies") {
    WorldTypeRegistry registry;
    JET_CHECK(registry.Register({"test.constructor_only", 1, &ConstructorOnly::StaticClass(),
                                 DecodeOnly, ConfigDeps, MakeOnly}));
    WorldTypeCodec conflict{
        "test.constructor_only", 1, &SceneObject::StaticClass(), DecodeOnly, ConfigDeps, MakeOnly};
    JET_CHECK(!registry.Register(conflict));
    const std::uint8_t empty[] = {6, 0, 0, 0, 0};
    WorldValue data;
    JET_CHECK(DecodeWorldValue({empty, sizeof(empty)}, data));
    LevelObject object;
    object.type = "test.constructor_only";
    object.dataVersion = 1;
    object.data = data;
    LevelDocument level;
    level.initialStreamingCount = 1;
    level.initialStreamingLevels[0].bytes[0] = 7;
    level.semanticVersion = 2;
    alignas(std::max_align_t) std::array<std::uint8_t, 2048> bytes{};
    PlanPool pool({bytes.data(), bytes.size()});
    gameplayConstructors = 0;
    for (unsigned mode = 0; mode < 4; ++mode) {
        expand = mode == 1;
        throwDecode = mode == 2;
        undeclared = mode == 3;
        auto destroyed = configDestructors;
        {
            PlanDecodeContext context(pool);
            const WorldTypeCodec* codec = nullptr;
            const void* config = nullptr;
            auto result = registry.Decode(object, level, context, codec, config);
            JET_CHECK(bool(result) == (mode == 0));
            if (result)
                JET_CHECK(static_cast<const OnlyConfig*>(config)->value == 7);
            JET_CHECK(gameplayConstructors == 0);
        }
        // The decoded value is registered and destroyed exactly once.
        JET_CHECK(configDestructors == destroyed + 1);
        JET_CHECK(pool.UsedBytes() == 0);
    }
    expand = throwDecode = undeclared = false;
}
namespace {
Wire WireBool(bool b) {
    return Wire{1, static_cast<std::uint8_t>(b ? 1 : 0)};
}
Wire WireFloat(double f) {
    Wire out{3};
    std::uint64_t u = 0;
    std::memcpy(&u, &f, 8);
    for (unsigned i = 0; i < 8; ++i)
        out.push_back(static_cast<std::uint8_t>(u >> (i * 8)));
    return out;
}
Wire WireVec3(double x, double y, double z) {
    return WireArray({WireFloat(x), WireFloat(y), WireFloat(z)});
}
Wire WireTransform() {
    return WireTable(
        {{"rotation", WireArray({WireFloat(0), WireFloat(0), WireFloat(0), WireFloat(1)})},
         {"scale", WireVec3(1, 1, 1)},
         {"translation", WireVec3(0, 0, 0)}});
}
Wire CookedEnvelope(Asset::AssetKind kind, std::uint32_t, const Wire& body,
                    const std::vector<std::pair<Asset::AssetId, Asset::ContentKey>>& deps,
                    Asset::CookedPayloadDesc& desc) {
    auto sorted = deps;
    std::sort(sorted.begin(), sorted.end(),
              [](const auto& a, const auto& b) { return a.first.bytes < b.first.bytes; });
    const std::uint32_t headerBytes = 96, tableBytes = 64, bodyOff = headerBytes + tableBytes;
    const std::uint32_t depsOff = bodyOff + static_cast<std::uint32_t>(body.size());
    const std::uint32_t depsBytes = static_cast<std::uint32_t>(sorted.size() * 48);
    Wire out(bodyOff, 0);
    auto put = [&](unsigned at, std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i)
            out[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    std::copy_n("JETCOOK2", 8, out.begin());
    put(8, 2);
    put(12, headerBytes);
    desc.kind = kind;
    std::copy(desc.id.bytes.begin(), desc.id.bytes.end(), out.begin() + 16);
    std::copy(desc.key.bytes.begin(), desc.key.bytes.end(), out.begin() + 32);
    put(64, depsOff + depsBytes);
    put(72, headerBytes);
    put(80, 2);
    put(84, static_cast<std::uint32_t>(kind));
    put(96, 0x4c415644);
    put(100, 1);
    put(104, bodyOff);
    put(112, static_cast<std::uint32_t>(body.size()));
    put(124, 1);
    put(128, 0x53504544);
    put(132, static_cast<std::uint32_t>(sorted.size()));
    put(136, depsOff);
    put(144, depsBytes);
    put(152, 48);
    out.insert(out.end(), body.begin(), body.end());
    for (const auto& d : sorted) {
        out.insert(out.end(), d.first.bytes.begin(), d.first.bytes.end());
        out.insert(out.end(), d.second.bytes.begin(), d.second.bytes.end());
    }
    desc.byteSize = out.size();
    desc.digest = Asset::ComputeSha256({out.data(), out.size()});
    return out;
}
struct SectionedTestAssets {
    std::array<std::string, 7> paths{};
    std::array<std::vector<std::uint8_t>, 7> bytes{};
    std::array<Asset::CookedFileDesc, 7> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    std::size_t shaderCount = 0;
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
                std::ifstream in(root + "/" + p, std::ios::binary);
                bytes[i].assign(std::istreambuf_iterator<char>(in), {});
                if (bytes[i].size() != sz)
                    return false;
                ++matched;
                if (kind == 3) {
                    Asset::CookedPayloadView view;
                    if (!Asset::ValidateCookedPayload({bytes[i].data(), bytes[i].size()},
                                                      files[i].payload, {}, view))
                        return false;
                    Asset::ContentKey sk{};
                    std::copy_n(bytes[i].data() + view.chunks[0].offset + 16, 32, sk.bytes.begin());
                    bool seen = false;
                    for (std::size_t s = 0; s < shaderCount; ++s)
                        if (shaders[s].key == sk)
                            seen = true;
                    if (!seen && shaderCount < shaders.size()) {
                        auto& sh = shaders[shaderCount++];
                        sh.key = sk;
                        sh.variant = bytes[i][view.chunks[0].offset + 8];
                        sh.layoutKey = sh.variant;
                        sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                        sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                    }
                }
            }
        }
        return matched == 7;
    }
};
class SectionedByteSource final : public Asset::IAssetByteSource {
public:
    std::map<std::string, const std::vector<std::uint8_t>*> files;
    std::string holdPath;
    bool holding = false;
    struct Pending {
        std::string path;
        std::size_t off = 0;
        std::size_t count = 0;
        bool cancelled = false;
    };
    std::map<std::uint64_t, Pending> reads;
    std::uint64_t nextHandle = 1;
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& d,
                                  Asset::ByteReadTicket& out) override {
        if (!files.count(d.relativePath))
            return DocumentError("Missing test file");
        const auto h = nextHandle++;
        reads[h] = {d.relativePath, static_cast<std::size_t>(d.offset),
                    static_cast<std::size_t>(d.byteCount), false};
        out = MakeTicket(h, 1);
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket t, Asset::ByteReadCompletion& out) override {
        auto at = reads.find(t.Value());
        if (at == reads.end())
            return DocumentError("Unknown test read");
        if (at->second.cancelled) {
            out.state = Asset::ByteReadState::Cancelled;
            out.result = Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled, "Test.IO",
                                                      "Cancelled.");
            return Core::RuntimeResult::Success();
        }
        if (holding && at->second.path == holdPath) {
            out.state = Asset::ByteReadState::Pending;
            return Core::RuntimeResult::Success();
        }
        const auto* buf = files.at(at->second.path);
        if (at->second.off > buf->size() || at->second.count > buf->size() - at->second.off)
            return DocumentError("Bounds");
        out.state = Asset::ByteReadState::Ready;
        out.bytes = {buf->data() + at->second.off, at->second.count};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket t) override {
        if (auto at = reads.find(t.Value()); at != reads.end())
            at->second.cancelled = true;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket t) override {
        reads.erase(t.Value());
        return Core::RuntimeResult::Success();
    }
};
int v4Owners = 0;
class V4TrackedOwner final : public GameFramework::PlayObject {
    JET_OBJECT_BODY(V4TrackedOwner, GameFramework::PlayObject)
public:
    V4TrackedOwner() {
        ++v4Owners;
    }
};
JET_OBJECT_IMPL(V4TrackedOwner, GameFramework::PlayObject)
class V4TestGame final : public GameFramework::PlayGame {};
Core::Owned<GameFramework::PlayGame> MakeV4Game() {
    return std::make_unique<V4TestGame>();
}
}
JET_TEST(
    "Level v4 accepts preparedModels/runtimeMaterials and model bindings, rejects unknown models/top-level nodeOverrides, and decodes jet.mesh v2") {
    for (const char* rootField : {"preparedModels", "runtimeMaterials"}) {
        auto body = WireTable({{"dependencies", WireArray({})},
                               {"format", WireText("jetlevel")},
                               {"name", WireText("M")},
                               {"objects", WireArray({})},
                               {rootField, WireArray({})},
                               {"version", WireInt(4)}});
        WorldValue v;
        JET_CHECK(DecodeWorldValue({body.data(), body.size()}, v));
        LevelDocument doc;
        JET_CHECK(DecodeLevelDocument(v, doc));
    }
    {
        auto body = WireTable({{"dependencies", WireArray({})},
                               {"format", WireText("jetlevel")},
                               {"models", WireArray({})},
                               {"name", WireText("M")},
                               {"objects", WireArray({})},
                               {"version", WireInt(4)}});
        WorldValue v;
        JET_CHECK(DecodeWorldValue({body.data(), body.size()}, v));
        LevelDocument doc;
        JET_CHECK(!DecodeLevelDocument(v, doc));
    }
    const auto ownerUuid = WireText("79c77b44-ef79-4b40-a42a-5c1d29b90091");
    for (const char* objField : {"model", "nodeOverrides"}) {
        auto obj = WireTable({{"components", WireArray({})},
                              {"data", WireTable({})},
                              {"dataVersion", WireInt(1)},
                              {"id", ownerUuid},
                              {"name", WireText("O")},
                              {objField, WireTable({})},
                              {"transform", WireTransform()},
                              {"type", WireText("jet.scene.object")},
                              {"updateEnabled", WireBool(false)},
                              {"visible", WireBool(true)}});
        auto body = WireTable({{"dependencies", WireArray({})},
                               {"format", WireText("jetlevel")},
                               {"name", WireText("M")},
                               {"objects", WireArray({obj})},
                               {"version", WireInt(4)}});
        WorldValue v;
        JET_CHECK(DecodeWorldValue({body.data(), body.size()}, v));
        LevelDocument doc;
        JET_CHECK(!DecodeLevelDocument(v, doc));
    }
    WorldTypeRegistry reg;
    JET_CHECK(reg.RegisterSceneObject() && reg.RegisterBuiltinComponents());
    const char* meshId = "79c77b44-ef79-4b40-a42a-5c1d29b90010";
    const char* matId = "79c77b44-ef79-4b40-a42a-5c1d29b90011";
    LevelDocument doc;
    doc.semanticVersion = 4;
    JET_CHECK(CanonicalId(meshId, doc.dependencies[0]) && CanonicalId(matId, doc.dependencies[1]));
    doc.dependencyCount = 2;
    alignas(std::max_align_t) std::array<std::uint8_t, 65536> buf{};
    PlanPool pool({buf.data(), buf.size()});
    {
        auto data = WireTable({{"materials", WireTable({{"trim", WireText(matId)}})},
                               {"mesh", WireText(meshId)},
                               {"visible", WireBool(true)}});
        WorldValue dv;
        JET_CHECK(DecodeWorldValue({data.data(), data.size()}, dv));
        LevelComponent c;
        c.key = "body";
        c.type = "jet.mesh";
        c.dataVersion = 2;
        c.hasScene = true;
        c.parent = "@root";
        c.data = dv;
        PlanDecodeContext ctx(pool);
        const ComponentTypeCodec* codec = nullptr;
        const void* cfg = nullptr;
        JET_CHECK(reg.Decode(c, doc, ctx, codec, cfg) && codec && cfg);
    }
    JET_CHECK(pool.UsedBytes() == 0);
    // Reject missing matId dependency declaration
    doc.dependencyCount = 1;
    {
        auto data = WireTable(
            {{"materials", WireTable({{"trim", WireText(matId)}})}, {"mesh", WireText(meshId)}});
        WorldValue dv;
        JET_CHECK(DecodeWorldValue({data.data(), data.size()}, dv));
        LevelComponent c;
        c.key = "body";
        c.type = "jet.mesh";
        c.dataVersion = 2;
        c.data = dv;
        PlanDecodeContext ctx(pool);
        const ComponentTypeCodec* codec = nullptr;
        const void* cfg = nullptr;
        JET_CHECK(!reg.Decode(c, doc, ctx, codec, cfg));
    }
}
JET_TEST(
    "Level v4 jet.mesh v2 preflights JETCOOK3 async, rejects bad meshes before constructors, and renders without unused slot residency") {
    SectionedTestAssets sec;
    JET_CHECK(sec.Load());
    const std::string meshStr = Asset::ToString(sec.files[6].payload.id);
    const std::string matAStr = Asset::ToString(sec.files[2].payload.id);
    const std::string matBStr = Asset::ToString(sec.files[3].payload.id);
    const std::string matCStr = Asset::ToString(sec.files[4].payload.id);
    const std::string ownerStr = "79c77b44-ef79-4b40-a42a-5c1d29b90101";

    auto makeV4Body = [&](const std::string& mStr, const Wire& overrides,
                          const std::vector<std::string>& depStrs) {
        std::vector<Wire> depWires;
        for (auto& s : depStrs)
            depWires.push_back(WireText(s));
        auto meshComp = WireTable({{"data", WireTable({{"materials", overrides},
                                                       {"mesh", WireText(mStr)},
                                                       {"visible", WireBool(true)}})},
                                   {"dataVersion", WireInt(2)},
                                   {"key", WireText("mesh")},
                                   {"scene", WireTable({{"parent", WireText("@root")}})},
                                   {"type", WireText("jet.mesh")},
                                   {"updateEnabled", WireBool(false)}});
        auto camComp = WireTable({{"data", WireTable({{"farPlane", WireFloat(1000.0)},
                                                      {"nearPlane", WireFloat(0.1f)},
                                                      {"verticalFovRadians", WireFloat(1.0)}})},
                                  {"dataVersion", WireInt(1)},
                                  {"key", WireText("cam")},
                                  {"scene", WireTable({{"parent", WireText("@root")}})},
                                  {"type", WireText("jet.camera")},
                                  {"updateEnabled", WireBool(false)}});
        Wire comps{5};
        Wire32(comps, 2);
        comps.insert(comps.end(), meshComp.begin(), meshComp.end());
        comps.insert(comps.end(), camComp.begin(), camComp.end());
        auto obj = WireTable({{"components", comps},
                              {"data", WireTable({})},
                              {"dataVersion", WireInt(1)},
                              {"id", WireText(ownerStr)},
                              {"name", WireText("Shell")},
                              {"transform", WireTransform()},
                              {"type", WireText("test.v4_owner")},
                              {"updateEnabled", WireBool(false)},
                              {"visible", WireBool(true)}});
        Wire objs{5};
        Wire32(objs, 1);
        objs.insert(objs.end(), obj.begin(), obj.end());
        Wire depsArr{5};
        Wire32(depsArr, static_cast<std::uint32_t>(depWires.size()));
        for (auto& w : depWires)
            depsArr.insert(depsArr.end(), w.begin(), w.end());
        return WireTable({{"dependencies", depsArr},
                          {"format", WireText("jetlevel")},
                          {"name", WireText("V4Main")},
                          {"objects", objs},
                          {"version", WireInt(4)},
                          {"viewpoint", WireTable({{"component", WireText("cam")},
                                                   {"object", WireText(ownerStr)}})}});
    };

    Asset::CookedFileDesc levelFile{"Cooked/Levels/v4_valid.jec", {}};
    levelFile.payload.id.bytes[0] = 0xA1;
    levelFile.payload.key.bytes[0] = 0xB1;
    std::vector<std::pair<Asset::AssetId, Asset::ContentKey>> levelDeps{
        {sec.files[6].payload.id, sec.files[6].payload.key},
        {sec.files[4].payload.id, sec.files[4].payload.key}};
    auto validBody =
        makeV4Body(meshStr, WireTable({{"accent_trim", WireText(matCStr)}}), {meshStr, matCStr});
    auto levelBytes =
        CookedEnvelope(Asset::AssetKind::LevelDocument, 4, validBody, levelDeps, levelFile.payload);

    std::array<Asset::CookedFileDesc, 8> catFiles{};
    for (std::size_t i = 0; i < 7; ++i)
        catFiles[i] = sec.files[i];
    catFiles[7] = levelFile;
    Asset::ProjectContentDesc catalog;
    JET_CHECK(
        Asset::SetProjectCatalog(catFiles.data(), 8, sec.shaders.data(), sec.shaderCount, catalog));

    SectionedByteSource io;
    for (std::size_t i = 0; i < 7; ++i)
        io.files[sec.paths[i]] = &sec.bytes[i];
    io.files[levelFile.path] = &levelBytes;

    // 1) Host::PreflightCookedLevel without provider fails Unsupported; with provider succeeds with 0 constructors
    {
        auto pBytes = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
        PlanPool pool({pBytes.get(), 4 * 1024 * 1024});
        WorldTypeRegistry reg;
        JET_CHECK(reg.RegisterSceneObject() && reg.RegisterBuiltinComponents());
        JET_CHECK(
            reg.Register({"test.v4_owner", 1, &V4TrackedOwner::StaticClass(),
                          +[](WorldValue, PlanDecodeContext&, const void*& out) {
                              out = nullptr;
                              return Core::RuntimeResult::Success();
                          },
                          +[](WorldValue, const void*, CodecDependencies& out) {
                              out = {};
                              return Core::RuntimeResult::Success();
                          },
                          +[](GameFramework::PlayLevel lvl, const GameFramework::PlaySpawnDesc& sp,
                              const void*) { return lvl.Create<V4TrackedOwner>(sp); }}));
        Asset::CookedPayloadView lv{};
        JET_CHECK(Asset::ValidateCookedPayload({levelBytes.data(), levelBytes.size()},
                                               levelFile.payload, {}, lv));
        GameFramework::CompositionRequirements req{};
        GameFramework::PlayLimits limits{};
        v4Owners = 0;
        JET_CHECK(Host::PreflightCookedLevel(lv, catalog, reg, pool, limits, req).Code() ==
                      Core::RuntimeResultCode::Unsupported &&
                  v4Owners == 0);
        auto prov = +[](void* u, const Asset::AssetId& id, void* ctx,
                        Host::MeshSectionsVisitor vis) -> Core::RuntimeResult {
            auto* s = static_cast<SectionedTestAssets*>(u);
            if (id != s->files[6].payload.id)
                return DocumentError("Wrong id");
            Asset::CookedPayloadView mv{};
            auto r = Asset::ValidateCookedPayload({s->bytes[6].data(), s->bytes[6].size()},
                                                  s->files[6].payload, {}, mv);
            if (!r)
                return r;
            Asset::MeshSectionsView sv{};
            r = Asset::DecodeMeshSections(mv, sv);
            if (!r)
                return r;
            return vis(ctx, sv);
        };
        JET_CHECK(Host::PreflightCookedLevel(lv, catalog, reg, pool, limits, req, prov, &sec) &&
                  v4Owners == 0 && req.components == 2 && pool.UsedBytes() == 0);
    }

    // 2) Full EngineRuntime startup waits while mesh read pending, then prepares & renders cleanly on ResidencyTestBackend without unused slot IO
    {
        struct HoldGuard {
            SectionedByteSource& s;
            ~HoldGuard() {
                s.holding = false;
            }
        } holdGuard{io};
        io.files.erase(sec.paths[5]); // mat_unused must not be read or required resident
        io.holding = true;
        io.holdPath = sec.paths[6];
        EngineRuntime::SourceBootOptions boot{};
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
        boot.level = levelFile.payload.id;
        boot.catalog = &catalog;
        WorldTypeCodec ownerCodec{"test.v4_owner",
                                  1,
                                  &V4TrackedOwner::StaticClass(),
                                  +[](WorldValue, PlanDecodeContext&, const void*& out) {
                                      out = nullptr;
                                      return Core::RuntimeResult::Success();
                                  },
                                  +[](WorldValue, const void*, CodecDependencies& out) {
                                      out = {};
                                      return Core::RuntimeResult::Success();
                                  },
                                  +[](GameFramework::PlayLevel lvl,
                                      const GameFramework::PlaySpawnDesc& sp,
                                      const void*) { return lvl.Create<V4TrackedOwner>(sp); }};
        Core::Owned<EngineRuntime::IGameInstanceSource> appSource;
        JET_CHECK(CreateLevelStreamingApplication(MakeV4Game, GameFramework::PlayLimits{}, catalog,
                                                  boot, &ownerCodec, 1, appSource));
        Tests::ResidencyTestBackend device;
        device.submitReady = true;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
            device, *appSource, 82801, EngineRuntime::RuntimeFailureInjection{}, &io, &catalog));
        v4Owners = 0;
        JET_CHECK(runtime.Initialize({}));
        for (unsigned i = 0; i < 6; ++i)
            JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing &&
                  v4Owners == 0);
        io.holding = false;
        for (unsigned i = 0;
             i < 32 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing;
             ++i)
            JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Ready &&
                  v4Owners == 1 && runtime.ContentResources().memory.planCurrent == 0);
        RenderBackend::RenderSurfaceDesc surf{};
        surf.width = 320;
        surf.height = 240;
        surf.generation = 1;
        JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad, surf));
        for (unsigned i = 0; i < 16; ++i) {
            JET_CHECK(runtime.Tick(0.016, {}));
            JET_CHECK(runtime.RenderFrame());
        }
        JET_CHECK(runtime.LastExtractedItemCount() == 1);
        JET_CHECK(runtime.FinalizeShutdown());
        io.files[sec.paths[5]] = &sec.bytes[5];
    }

    // 3) Reject unknown slot key / missing used-slot default in JETCOOK3 BEFORE any owner constructor
    {
        auto badKeyBody = makeV4Body(meshStr, WireTable({{"no_such_slot", WireText(matCStr)}}),
                                     {meshStr, matCStr});
        Asset::CookedFileDesc badFile{"Cooked/Levels/v4_bad_key.jec", {}};
        badFile.payload.id.bytes[0] = 0xA2;
        badFile.payload.key.bytes[0] = 0xB2;
        auto badBytes = CookedEnvelope(Asset::AssetKind::LevelDocument, 4, badKeyBody, levelDeps,
                                       badFile.payload);
        catFiles[7] = badFile;
        JET_CHECK(Asset::SetProjectCatalog(catFiles.data(), 8, sec.shaders.data(), sec.shaderCount,
                                           catalog));
        io.files[badFile.path] = &badBytes;
        EngineRuntime::SourceBootOptions boot{};
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
        boot.level = badFile.payload.id;
        boot.catalog = &catalog;
        WorldTypeCodec ownerCodec{"test.v4_owner",
                                  1,
                                  &V4TrackedOwner::StaticClass(),
                                  +[](WorldValue, PlanDecodeContext&, const void*& out) {
                                      out = nullptr;
                                      return Core::RuntimeResult::Success();
                                  },
                                  +[](WorldValue, const void*, CodecDependencies& out) {
                                      out = {};
                                      return Core::RuntimeResult::Success();
                                  },
                                  +[](GameFramework::PlayLevel lvl,
                                      const GameFramework::PlaySpawnDesc& sp,
                                      const void*) { return lvl.Create<V4TrackedOwner>(sp); }};
        Core::Owned<EngineRuntime::IGameInstanceSource> appSource;
        JET_CHECK(CreateLevelStreamingApplication(MakeV4Game, GameFramework::PlayLimits{}, catalog,
                                                  boot, &ownerCodec, 1, appSource));
        Tests::NullRenderBackend device;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
            device, *appSource, 82802, EngineRuntime::RuntimeFailureInjection{}, &io, &catalog));
        v4Owners = 0;
        JET_CHECK(runtime.Initialize({}));
        for (unsigned i = 0;
             i < 16 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing;
             ++i)
            (void)runtime.Tick(0, {});
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed &&
                  v4Owners == 0 && runtime.ContentResources().memory.planCurrent == 0);
        JET_CHECK(runtime.FinalizeShutdown());
    }
    // 4) Reject used-slot default with wrong catalog kind (Texture instead of Material) BEFORE any owner constructor
    {
        catFiles[2] = sec.files[2];
        catFiles[2].payload.kind = Asset::AssetKind::Texture;
        catFiles[7] = levelFile;
        JET_CHECK(Asset::SetProjectCatalog(catFiles.data(), 8, sec.shaders.data(), sec.shaderCount,
                                           catalog));
        io.files[levelFile.path] = &levelBytes;
        EngineRuntime::SourceBootOptions boot{};
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
        boot.level = levelFile.payload.id;
        boot.catalog = &catalog;
        WorldTypeCodec ownerCodec{"test.v4_owner",
                                  1,
                                  &V4TrackedOwner::StaticClass(),
                                  +[](WorldValue, PlanDecodeContext&, const void*& out) {
                                      out = nullptr;
                                      return Core::RuntimeResult::Success();
                                  },
                                  +[](WorldValue, const void*, CodecDependencies& out) {
                                      out = {};
                                      return Core::RuntimeResult::Success();
                                  },
                                  +[](GameFramework::PlayLevel lvl,
                                      const GameFramework::PlaySpawnDesc& sp,
                                      const void*) { return lvl.Create<V4TrackedOwner>(sp); }};
        Core::Owned<EngineRuntime::IGameInstanceSource> appSource;
        JET_CHECK(CreateLevelStreamingApplication(MakeV4Game, GameFramework::PlayLimits{}, catalog,
                                                  boot, &ownerCodec, 1, appSource));
        Tests::NullRenderBackend device;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
            device, *appSource, 82803, EngineRuntime::RuntimeFailureInjection{}, &io, &catalog));
        v4Owners = 0;
        JET_CHECK(runtime.Initialize({}));
        for (unsigned i = 0;
             i < 16 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing;
             ++i)
            (void)runtime.Tick(0, {});
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Failed &&
                  v4Owners == 0 && runtime.ContentResources().memory.planCurrent == 0);
        JET_CHECK(runtime.FinalizeShutdown());
        catFiles[2] = sec.files[2];
    }
    // 5) Streaming PrepareLevel stays Loading while mesh_valid read is pending, and Unloaded cancels cleanly with planCurrent==0 and 0 constructors
    {
        Asset::CookedFileDesc mainFile{"Cooked/Levels/empty_main.jec", {}};
        mainFile.payload.id.bytes[0] = 0xA3;
        mainFile.payload.key.bytes[0] = 0xB3;
        auto mainBody = WireTable({{"dependencies", WireArray({})},
                                   {"format", WireText("jetlevel")},
                                   {"name", WireText("Main")},
                                   {"objects", WireArray({})},
                                   {"version", WireInt(3)}});
        auto mainBytes =
            CookedEnvelope(Asset::AssetKind::LevelDocument, 3, mainBody, {}, mainFile.payload);
        std::array<Asset::CookedFileDesc, 9> streamFiles{};
        for (std::size_t i = 0; i < 7; ++i)
            streamFiles[i] = sec.files[i];
        streamFiles[7] = mainFile;
        streamFiles[8] = levelFile;
        Asset::ProjectContentDesc streamCat;
        JET_CHECK(Asset::SetProjectCatalog(streamFiles.data(), 9, sec.shaders.data(),
                                           sec.shaderCount, streamCat));
        io.files[mainFile.path] = &mainBytes;
        io.files[levelFile.path] = &levelBytes;
        struct HoldGuard {
            SectionedByteSource& s;
            ~HoldGuard() {
                s.holding = false;
            }
        } holdGuard{io};
        io.holding = true;
        io.holdPath = sec.paths[6];
        EngineRuntime::SourceBootOptions boot{};
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
        boot.level = mainFile.payload.id;
        boot.catalog = &streamCat;
        WorldTypeCodec ownerCodec{"test.v4_owner",
                                  1,
                                  &V4TrackedOwner::StaticClass(),
                                  +[](WorldValue, PlanDecodeContext&, const void*& out) {
                                      out = nullptr;
                                      return Core::RuntimeResult::Success();
                                  },
                                  +[](WorldValue, const void*, CodecDependencies& out) {
                                      out = {};
                                      return Core::RuntimeResult::Success();
                                  },
                                  +[](GameFramework::PlayLevel lvl,
                                      const GameFramework::PlaySpawnDesc& sp,
                                      const void*) { return lvl.Create<V4TrackedOwner>(sp); }};
        Core::Owned<EngineRuntime::IGameInstanceSource> appSource;
        JET_CHECK(CreateLevelStreamingApplication(MakeV4Game, GameFramework::PlayLimits{},
                                                  streamCat, boot, &ownerCodec, 1, appSource));
        Tests::NullRenderBackend device;
        EngineRuntime::EngineRuntime runtime(MakeTestRuntimeConfig(
            device, *appSource, 82804, EngineRuntime::RuntimeFailureInjection{}, &io, &streamCat));
        JET_CHECK(runtime.Initialize({}));
        for (unsigned i = 0;
             i < 32 && runtime.GetStartupStatus().state == EngineRuntime::StartupState::Preparing;
             ++i)
            (void)runtime.Tick(0, {});
        JET_CHECK(runtime.GetStartupStatus().state == EngineRuntime::StartupState::Ready);
        v4Owners = 0;
        EngineRuntime::LevelRequestReceipt req;
        JET_CHECK(runtime.RequestStreamLevel(levelFile.payload.id,
                                             EngineRuntime::LevelTarget::Loaded, req));
        EngineRuntime::LevelOperationStatus op{};
        for (unsigned i = 0; i < 6; ++i) {
            JET_CHECK(runtime.Tick(0, {}) && runtime.LevelStatus(req.operation, op));
        }
        JET_CHECK(op.actual == EngineRuntime::LevelActualState::Loading && v4Owners == 0 &&
                  runtime.ContentResources().memory.planCurrent > 0);
        EngineRuntime::LevelRequestReceipt cancelReq;
        JET_CHECK(runtime.RequestStreamLevel(levelFile.payload.id,
                                             EngineRuntime::LevelTarget::Unloaded, cancelReq));
        for (unsigned i = 0; i < 8; ++i)
            JET_CHECK(runtime.Tick(0, {}));
        JET_CHECK(v4Owners == 0 && runtime.ContentResources().memory.planCurrent == 0);
        io.holding = false;
        JET_CHECK(runtime.FinalizeShutdown());
    }
}

JET_TEST(
    "Level Schema 5 registers lighting codecs, optional camera exposureEv100, and SkyLight environment dependencies") {
    auto wireF32 = [](float f) {
        double d = static_cast<double>(f);
        std::uint64_t bits = 0;
        std::memcpy(&bits, &d, 8);
        Wire out{3};
        for (unsigned i = 0; i < 8; ++i)
            out.push_back(static_cast<std::uint8_t>(bits >> (i * 8)));
        return out;
    };
    auto wireBool = [](bool b) { return Wire{1, static_cast<std::uint8_t>(b ? 1 : 0)}; };

    WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterBuiltinComponents());
    JET_CHECK(registry.FindComponent("jet.directionalLight", 1) != nullptr);
    JET_CHECK(registry.FindComponent("jet.pointLight", 1) != nullptr);
    JET_CHECK(registry.FindComponent("jet.spotLight", 1) != nullptr);
    JET_CHECK(registry.FindComponent("jet.skyLight", 1) != nullptr);

    std::vector<std::uint8_t> arena(256 * 1024);
    PlanPool pool({arena.data(), arena.size()});
    PlanDecodeContext ctx(pool);

    const char* envUuid = "79c77b44-ef79-4b40-a42a-5c1d29b90555";
    Asset::AssetId envId{};
    JET_CHECK(CanonicalId(envUuid, envId));

    LevelDocument level{};
    level.semanticVersion = 5;
    level.dependencies[0] = envId;
    level.dependencyCount = 1;

    auto decodeComp = [&](std::string_view type, const Wire& dataBytes,
                          const ComponentTypeCodec*& outCodec, const void*& outCfg) {
        WorldValue dataVal;
        if (!DecodeWorldValue({dataBytes.data(), dataBytes.size()}, dataVal))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid, "Test",
                                                "decode");
        LevelComponent comp{};
        comp.key = "c";
        comp.type = type;
        comp.dataVersion = 1;
        comp.hasScene = true;
        comp.data = dataVal;
        return registry.Decode(comp, level, ctx, outCodec, outCfg);
    };

    const ComponentTypeCodec* codec = nullptr;
    const void* cfg = nullptr;

    // jet.camera: default exposureEv100 = 13.5f when omitted, custom finite value when provided
    auto camDefault = WireTable({{"farPlane", wireF32(1000.0f)},
                                 {"nearPlane", wireF32(0.1f)},
                                 {"verticalFovRadians", wireF32(1.0f)}});
    JET_CHECK(decodeComp("jet.camera", camDefault, codec, cfg));
    JET_CHECK(static_cast<const GameFramework::CameraSettings*>(cfg)->exposureEv100 == 13.5f);

    auto camCustom = WireTable({{"exposureEv100", wireF32(12.0f)},
                                {"farPlane", wireF32(1000.0f)},
                                {"nearPlane", wireF32(0.1f)},
                                {"verticalFovRadians", wireF32(1.0f)}});
    JET_CHECK(decodeComp("jet.camera", camCustom, codec, cfg));
    JET_CHECK(static_cast<const GameFramework::CameraSettings*>(cfg)->exposureEv100 == 12.0f);

    // jet.directionalLight
    auto dirBytes = WireTable({{"castShadows", wireBool(true)},
                               {"color", WireArray({wireF32(1.0f), wireF32(1.0f), wireF32(0.5f)})},
                               {"intensityLux", wireF32(100000.0f)},
                               {"priority", WireInt(5)},
                               {"shadowDistance", wireF32(35.0f)}});
    JET_CHECK(decodeComp("jet.directionalLight", dirBytes, codec, cfg));
    const auto* dirCfg = static_cast<const GameFramework::DirectionalLightSettings*>(cfg);
    JET_CHECK(dirCfg->priority == 5);
    JET_CHECK(dirCfg->shadowDistance == 35.0f);

    // jet.pointLight: castShadows=false accepted, castShadows=true rejected (reserved M8)
    auto ptOk = WireTable({{"castShadows", wireBool(false)},
                           {"falloffRadius", wireF32(10.0f)},
                           {"intensityLumens", wireF32(1200.0f)}});
    JET_CHECK(decodeComp("jet.pointLight", ptOk, codec, cfg));
    auto ptBad = WireTable({{"castShadows", wireBool(true)}});
    JET_CHECK(!decodeComp("jet.pointLight", ptBad, codec, cfg));

    // jet.spotLight: valid cones accepted, inverted cones and castShadows=true rejected
    auto spotOk = WireTable({{"castShadows", wireBool(false)},
                             {"falloffRadius", wireF32(15.0f)},
                             {"innerConeRadians", wireF32(0.25f)},
                             {"intensityLumens", wireF32(1500.0f)},
                             {"outerConeRadians", wireF32(0.5f)}});
    JET_CHECK(decodeComp("jet.spotLight", spotOk, codec, cfg));
    auto spotBadCone = WireTable({{"innerConeRadians", wireF32(0.75f)},
                                  {"outerConeRadians", wireF32(0.25f)}});
    JET_CHECK(!decodeComp("jet.spotLight", spotBadCone, codec, cfg));
    auto spotBadShadow = WireTable({{"castShadows", wireBool(true)}});
    JET_CHECK(!decodeComp("jet.spotLight", spotBadShadow, codec, cfg));

    // jet.skyLight: emits environment dependency and verifies it is declared by level
    auto skyOk = WireTable({{"environment", WireText(envUuid)},
                            {"intensityLux", wireF32(30000.0f)},
                            {"priority", WireInt(2)},
                            {"showSkybox", wireBool(true)},
                            {"solidColor", WireArray({wireF32(0.0f), wireF32(0.25f),
                                                      wireF32(0.5f), wireF32(1.0f)})},
                            {"yawRadians", wireF32(0.0f)}});
    JET_CHECK(decodeComp("jet.skyLight", skyOk, codec, cfg));
    CodecDependencies deps{};
    WorldValue dummyVal{};
    JET_CHECK(codec->dependencies(dummyVal, cfg, deps) && deps.count == 1 && deps.ids[0] == envId);

    // Undeclared environment dependency must fail codec validation
    level.dependencyCount = 0;
    JET_CHECK(!decodeComp("jet.skyLight", skyOk, codec, cfg));
}
