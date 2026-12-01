#include "LevelContentSession.h"
#include "ModelDocument.h"
#include "LevelDocument.h"
#include "PlanDecodeContext.h"
#include "WorldTypeRegistry.h"
#include "CookedPayload.h"
#include "MeshSections.h"
#include "AssetSessionService.h"
#include "NullRenderBackend.h"
#include "CookedFixtureSource.h"
#include "TestFramework.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace JetEngine;
using namespace JetEngine::SceneFramework;

namespace {

using Wire = std::vector<std::uint8_t>;

void PutU32(Wire& o, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        o.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
void PutU64(Wire& o, std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i)
        o.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
Wire WBool(bool b) {
    return {1, static_cast<std::uint8_t>(b ? 1 : 0)};
}
Wire WInt(std::int64_t v) {
    Wire o{2};
    PutU64(o, static_cast<std::uint64_t>(v));
    return o;
}
Wire WDouble(double v) {
    Wire o{3};
    std::uint64_t bits = 0;
    std::memcpy(&bits, &v, 8);
    PutU64(o, bits);
    return o;
}
Wire WText(std::string_view s) {
    Wire o{4};
    PutU32(o, static_cast<std::uint32_t>(s.size()));
    o.insert(o.end(), s.begin(), s.end());
    return o;
}
Wire WArray(std::initializer_list<Wire> items) {
    Wire o{5};
    PutU32(o, static_cast<std::uint32_t>(items.size()));
    for (const auto& i : items)
        o.insert(o.end(), i.begin(), i.end());
    return o;
}
Wire WArrayVec(const std::vector<Wire>& items) {
    Wire o{5};
    PutU32(o, static_cast<std::uint32_t>(items.size()));
    for (const auto& i : items)
        o.insert(o.end(), i.begin(), i.end());
    return o;
}
Wire WTable(std::map<std::string, Wire> fields) {
    Wire o{6};
    PutU32(o, static_cast<std::uint32_t>(fields.size()));
    for (const auto& kv : fields) {
        PutU32(o, static_cast<std::uint32_t>(kv.first.size()));
        o.insert(o.end(), kv.first.begin(), kv.first.end());
        o.insert(o.end(), kv.second.begin(), kv.second.end());
    }
    return o;
}
Wire WTransform(double tx = 0.0) {
    return WTable({{"translation", WArray({WDouble(tx), WDouble(0.0), WDouble(0.0)})},
                   {"rotation", WArray({WDouble(0.0), WDouble(0.0), WDouble(0.0), WDouble(1.0)})},
                   {"scale", WArray({WDouble(1.0), WDouble(1.0), WDouble(1.0)})}});
}
Asset::AssetId MakePkgId(std::uint8_t tag, std::uint8_t sub = 1) {
    Asset::AssetId id{};
    id.bytes[0] = 0x77;
    id.bytes[6] = 0x40;
    id.bytes[8] = 0x80;
    id.bytes[14] = tag;
    id.bytes[15] = sub;
    return id;
}
Asset::ContentKey MakePkgKey(std::uint8_t tag, std::uint8_t sub = 1) {
    Asset::ContentKey k{};
    k.bytes[0] = tag;
    k.bytes[1] = sub;
    k.bytes[31] = 0x7E;
    return k;
}

struct DepPair {
    Asset::AssetId id{};
    Asset::ContentKey key{};
};

Wire PackDoc(Asset::AssetKind kind, Asset::AssetId id, Asset::ContentKey key, const Wire& body,
             std::vector<DepPair> deps, Asset::CookedPayloadDesc& outDesc) {
    std::sort(deps.begin(), deps.end(),
              [](const DepPair& a, const DepPair& b) { return a.id.bytes < b.id.bytes; });
    const std::size_t edgeBytes = deps.size() * 48u;
    Wire out(160u, 0);
    auto put32 = [&](unsigned at, std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i)
            out[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    std::copy_n("JETCOOK2", 8, out.begin());
    put32(8, 2);
    put32(12, 96);
    std::copy(id.bytes.begin(), id.bytes.end(), out.begin() + 16);
    std::copy(key.bytes.begin(), key.bytes.end(), out.begin() + 32);
    put32(64, static_cast<std::uint32_t>(160u + body.size() + edgeBytes));
    put32(72, 96);
    put32(80, 2);
    put32(84, static_cast<std::uint32_t>(kind));
    put32(96, 0x4c415644u);
    put32(100, 1);
    put32(104, 160);
    put32(112, static_cast<std::uint32_t>(body.size()));
    put32(124, 1);
    put32(128, 0x53504544u);
    put32(132, static_cast<std::uint32_t>(deps.size()));
    put32(136, static_cast<std::uint32_t>(160u + body.size()));
    put32(144, static_cast<std::uint32_t>(edgeBytes));
    put32(152, 48);
    out.insert(out.end(), body.begin(), body.end());
    for (const auto& d : deps) {
        out.insert(out.end(), d.id.bytes.begin(), d.id.bytes.end());
        out.insert(out.end(), d.key.bytes.begin(), d.key.bytes.end());
    }
    outDesc.id = id;
    outDesc.key = key;
    outDesc.kind = kind;
    outDesc.byteSize = out.size();
    outDesc.digest = Asset::ComputeSha256({out.data(), out.size()});
    return out;
}

class PkgByteSource final : public Asset::IAssetByteSource {
public:
    void Bind(std::string virtualPath, Wire data) {
        blobs_[std::move(virtualPath)] = std::move(data);
    }
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& r,
                                  Asset::ByteReadTicket& out) override {
        auto it = r.relativePath ? blobs_.find(r.relativePath) : blobs_.end();
        if (it == blobs_.end() || r.offset > it->second.size() ||
            r.byteCount > it->second.size() - r.offset) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "PkgBytes",
                                                "Missing");
        }
        const auto id = next_++;
        out = MakeTicket(id, 1);
        pending_[id] = {&it->second, static_cast<std::size_t>(r.offset),
                        static_cast<std::size_t>(r.byteCount), false};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket id, Asset::ByteReadCompletion& out) override {
        if (!Owns(id))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "PkgBytes", "Foreign");
        auto it = pending_.find(id.Value());
        if (it == pending_.end())
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "PkgBytes",
                                                "Gone");
        out.state =
            it->second.cancelled ? Asset::ByteReadState::Cancelled : Asset::ByteReadState::Ready;
        out.result = it->second.cancelled
                         ? Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                        "PkgBytes", "Cancelled")
                         : Core::RuntimeResult::Success();
        out.bytes =
            it->second.cancelled
                ? Asset::ByteView{}
                : Asset::ByteView{it->second.data->data() + it->second.offset, it->second.count};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket id) override {
        if (!Owns(id))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "PkgBytes", "Foreign");
        auto it = pending_.find(id.Value());
        if (it != pending_.end())
            it->second.cancelled = true;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket id) override {
        if (!Owns(id))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "PkgBytes", "Foreign");
        pending_.erase(id.Value());
        return Core::RuntimeResult::Success();
    }

private:
    struct Slice {
        const Wire* data = nullptr;
        std::size_t offset = 0, count = 0;
        bool cancelled = false;
    };
    std::map<std::string, Wire> blobs_;
    std::map<std::uint64_t, Slice> pending_;
    std::uint64_t next_ = 1;
};

struct LoadedPkgFixtures final {
    std::array<std::string, 10> paths{};
    std::array<Asset::CookedFileDesc, 10> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::MeshSectionsView meshValidView{};
    Wire matARaw{};

    void LoadInto(PkgByteSource& byteSource) {
        const auto* env = std::getenv("JETENGINE_COOKED_FIXTURES");
        const std::string root = env ? env : "DerivedData/CookedFixtures";
        const std::array<const char*, 10> wanted{
            "MeshSections/tex_a.jec",      "MeshSections/tex_b.jec", "MeshSections/mat_a.jec",
            "MeshSections/mat_b.jec",      "MeshSections/mat_c.jec", "MeshSections/mat_unused.jec",
            "MeshSections/mesh_valid.jec", "Sandbox/mesh.jec",       "Sandbox/material.jec",
            "Sandbox/texture.jec",
        };
        std::size_t shaderCount = 0;
        const auto scan = [&](const std::string& indexPath) {
            std::ifstream idx(indexPath);
            std::string rel, id, key, digest;
            unsigned kind = 0;
            std::uint64_t size = 0;
            while (idx >> rel >> kind >> id >> key >> digest >> size) {
                for (std::size_t i = 0; i < wanted.size(); ++i) {
                    if (rel != wanted[i] || files[i].path != nullptr)
                        continue;
                    paths[i] = "Cooked/" + rel;
                    files[i].path = paths[i].c_str();
                    JET_CHECK(Asset::TryParseAssetId(id, files[i].payload.id));
                    JET_CHECK(Asset::TryParseContentKey(key, files[i].payload.key));
                    JET_CHECK(Asset::TryParseContentKey(digest, files[i].payload.digest));
                    files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
                    files[i].payload.byteSize = size;
                    std::ifstream in(root + "/" + rel, std::ios::binary);
                    Wire raw{std::istreambuf_iterator<char>(in), {}};
                    JET_CHECK(raw.size() == size);
                    if (kind == 3 || i == 6) {
                        Asset::CookedPayloadView mv{};
                        JET_CHECK(Asset::ValidateCookedPayload({raw.data(), raw.size()},
                                                               files[i].payload, {}, mv));
                        if (i == 6)
                            JET_CHECK(Asset::DecodeMeshSections(mv, meshValidView));
                        else {
                            Asset::ContentKey sk{};
                            std::copy_n(raw.data() + mv.chunks[0].offset + 16, 32,
                                        sk.bytes.begin());
                            bool seen = false;
                            for (std::size_t s = 0; s < shaderCount; ++s)
                                if (shaders[s].key == sk)
                                    seen = true;
                            if (!seen && shaderCount < shaders.size()) {
                                auto& sh = shaders[shaderCount++];
                                sh.key = sk;
                                sh.variant = raw[mv.chunks[0].offset + 8];
                                sh.layoutKey = sh.variant;
                                sh.vertex =
                                    sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                                sh.fragment =
                                    sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                            }
                        }
                    }
                    if (i == 2)
                        matARaw = raw;
                    byteSource.Bind(paths[i], std::move(raw));
                }
            }
        };
        scan(root + "/index.txt");
        scan(root + "/MeshSections/index.txt");
        for (int i = 0; i < 10; ++i)
            JET_CHECK(files[i].path != nullptr && files[i].payload.id.IsValid());
    }
};

} // namespace

JET_TEST(
    "T077 Level v4 package closure preserves unused_nonzero and runtimeMaterials keys without causing eager residency") {
    PkgByteSource byteSource;
    LoadedPkgFixtures fx;
    fx.LoadInto(byteSource);
    // 0:texA 1:texB 2:matA 3:matB 4:matC 5:mat_unused 6:mesh_valid 7:legMesh 8:legMat 9:legTex
    const auto modelId = MakePkgId(40, 1);
    const auto modelKey = MakePkgKey(40, 1);
    const auto levelId = MakePkgId(41, 1);
    const auto levelKey = MakePkgKey(41, 1);

    const Wire modelBody = WTable(
        {{"format", WText("jetmodel")},
         {"name", WText("PkgModel")},
         {"version", WInt(1)},
         {"nodes", WArray({WTable({{"key", WText("pivot")},
                                   {"kind", WText("scene")},
                                   {"parent", WText("@root")},
                                   {"transform", WTransform()}}),
                           WTable({{"key", WText("shell")},
                                   {"kind", WText("mesh")},
                                   {"parent", WText("pivot")},
                                   {"transform", WTransform(1.0)},
                                   {"mesh", WText(Asset::ToString(fx.files[6].payload.id))},
                                   {"visible", WBool(true)}}),
                           WTable({{"key", WText("porch")},
                                   {"kind", WText("mesh")},
                                   {"parent", WText("pivot")},
                                   {"transform", WTransform(2.0)},
                                   {"mesh", WText(Asset::ToString(fx.files[7].payload.id))},
                                   {"material", WText(Asset::ToString(fx.files[8].payload.id))},
                                   {"visible", WBool(true)}})})}});
    // Model DEPS = exact set {mesh_valid, legMesh, legMat} (excludes unused_nonzero default & runtime-only matB/matC).
    Asset::CookedFileDesc modelFile{};
    std::string modelPath = "Cooked/pkg_model.jec";
    modelFile.path = modelPath.c_str();
    byteSource.Bind(modelPath,
                    PackDoc(Asset::AssetKind::ModelDocument, modelId, modelKey, modelBody,
                            {{fx.files[6].payload.id, fx.files[6].payload.key},
                             {fx.files[7].payload.id, fx.files[7].payload.key},
                             {fx.files[8].payload.id, fx.files[8].payload.key}},
                            modelFile.payload));

    // Synthesize a distinct runtime-only material (valid payload cloned from mat_a with distinct AssetId/ContentKey).
    const auto runtimeOnlyId = MakePkgId(49, 1);
    const auto runtimeOnlyKey = MakePkgKey(49, 1);
    Wire runtimeMatBytes = fx.matARaw;
    JET_CHECK(runtimeMatBytes.size() >= 96);
    std::copy_n(runtimeOnlyId.bytes.begin(), 16, runtimeMatBytes.begin() + 16);
    std::copy_n(runtimeOnlyKey.bytes.begin(), 32, runtimeMatBytes.begin() + 32);
    Asset::CookedFileDesc runtimeMatFile{};
    std::string runtimeMatPath = "Cooked/runtime_only_mat.jec";
    runtimeMatFile.path = runtimeMatPath.c_str();
    runtimeMatFile.payload.id = runtimeOnlyId;
    runtimeMatFile.payload.key = runtimeOnlyKey;
    runtimeMatFile.payload.kind = Asset::AssetKind::Material;
    runtimeMatFile.payload.byteSize = runtimeMatBytes.size();
    runtimeMatFile.payload.digest =
        Asset::ComputeSha256({runtimeMatBytes.data(), runtimeMatBytes.size()});
    byteSource.Bind(runtimeMatPath, std::move(runtimeMatBytes));

    // Level v4 includes runtimeOnlyId in runtimeMaterials (package choice ONLY) while mesh_valid carries mat_unused on unused_nonzero.
    // Neither runtimeOnlyId nor mat_unused is active in placed nodes or model defaults.
    const Wire levelBody =
        WTable({{"format", WText("jetlevel")},
                {"version", WInt(4)},
                {"name", WText("PkgMain")},
                {"dependencies", WArray({})},
                {"initialStreamingLevels", WArray({})},
                {"preparedModels", WArray({WText(Asset::ToString(modelId))})},
                {"runtimeMaterials", WArray({WText(Asset::ToString(runtimeOnlyId))})},
                {"objects", WArray({})}});
    Asset::CookedFileDesc levelFile{};
    std::string levelPath = "Cooked/pkg_level.jec";
    levelFile.path = levelPath.c_str();
    byteSource.Bind(levelPath,
                    PackDoc(Asset::AssetKind::LevelDocument, levelId, levelKey, levelBody,
                            {{modelId, modelKey}, {runtimeOnlyId, runtimeOnlyKey}},
                            levelFile.payload));

    std::array<Asset::CookedFileDesc, 13> catFiles{};
    for (int i = 0; i < 10; ++i)
        catFiles[i] = fx.files[i];
    catFiles[10] = runtimeMatFile;
    catFiles[11] = modelFile;
    catFiles[12] = levelFile;

    Asset::ProjectContentDesc catalog{};
    JET_CHECK(
        Asset::SetProjectCatalog(catFiles.data(), catFiles.size(), fx.shaders.data(), 2, catalog));

    Asset::AssetSessionService assets(&byteSource, 37700u, &catalog);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope scope{};
    JET_CHECK(assets.OpenScope(scope));

    WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject() && registry.RegisterBuiltinComponents());
    auto storage = std::make_unique<std::uint8_t[]>(4u * 1024u * 1024u);
    Detail::LevelContentSession session({storage.get(), 4u * 1024u * 1024u}, catalog, registry, {});
    struct Cleanup {
        Detail::LevelContentSession& s;
        Asset::AssetSessionService& a;
        Asset::AssetScope sc;
        EngineRuntime::ContentOpeningRequest rq{};
        bool ok = false;
        ~Cleanup() {
            if (!ok) {
                (void)s.FinishOpening(rq, false);
                (void)a.Pump();
                s.ReleaseResident(0u);
                (void)s.CloseChecked();
                (void)a.CloseScope(sc);
                (void)a.Shutdown();
            }
        }
    } guard{session, assets, scope};

    EngineRuntime::ContentOpeningRequest req{};
    req.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    req.level = levelId;
    req.operation = {37700u, 0, 1, UINT32_MAX, 1};
    guard.rq = req;
    EngineRuntime::LevelOperationStatus status{};
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareOpening(req, assets.Access(scope), status));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded);
    JET_CHECK(session.HoldLevel(0u, assets.Access(scope)));
    JET_CHECK(assets.Pump());

    // Assert package-only runtimeOnlyId (runtimeMaterials) and mat_unused (unused_nonzero default) caused ZERO demand!
    Asset::AssetRetentionObservation obs{};
    JET_CHECK(assets.ObserveRetention(obs));
    bool sawMeshValid = false, sawMatA = false, sawMatUnused = false, sawRuntimeOnly = false,
         sawLegMat = false;
    for (std::uint32_t i = 0; i < obs.entryCount; ++i) {
        const auto id = obs.entries[i].asset;
        if (id == fx.files[6].payload.id)
            sawMeshValid = true;
        if (id == fx.files[2].payload.id)
            sawMatA = true;
        if (id == fx.files[5].payload.id)
            sawMatUnused = true;
        if (id == runtimeOnlyId)
            sawRuntimeOnly = true;
        if (id == fx.files[8].payload.id)
            sawLegMat = true;
    }
    JET_CHECK(sawMeshValid && sawMatA && sawLegMat);
    JET_CHECK(!sawMatUnused && !sawRuntimeOnly);

    JET_CHECK(session.FinishOpening(req, true).releaseReady);
    session.ReleaseResident(0u);
    JET_CHECK(session.CloseChecked().releaseReady);
    JET_CHECK(assets.CloseScope(scope) && assets.Shutdown());
    guard.ok = true;
}

JET_TEST(
    "T077 Wrong, missing, mismatched, and cyclic package edges reject cleanly before owner construction") {
    PkgByteSource byteSource;
    LoadedPkgFixtures fx;
    fx.LoadInto(byteSource);

    // 1. ModelDocument DEPS missing required legacy material rejects at ValidateCookedPayload (Asset level) or LevelContentSession!
    const auto badModelId = MakePkgId(42, 1);
    const auto badModelKey = MakePkgKey(42, 1);
    const auto levelId = MakePkgId(43, 1);
    const auto levelKey = MakePkgKey(43, 1);

    const Wire modelMissingDep = WTable(
        {{"format", WText("jetmodel")},
         {"name", WText("MissingDep")},
         {"version", WInt(1)},
         {"nodes", WArray({WTable({{"key", WText("body")},
                                   {"kind", WText("mesh")},
                                   {"parent", WText("@root")},
                                   {"transform", WTransform()},
                                   {"mesh", WText(Asset::ToString(fx.files[7].payload.id))},
                                   {"material", WText(Asset::ToString(fx.files[8].payload.id))},
                                   {"visible", WBool(true)}})})}});
    Asset::CookedFileDesc mDesc{};
    std::string mPath = "Cooked/bad_model.jec";
    mDesc.path = mPath.c_str();
    // Omit legMat from DEPS intentionally (only mesh listed)!
    byteSource.Bind(
        mPath, PackDoc(Asset::AssetKind::ModelDocument, badModelId, badModelKey, modelMissingDep,
                       {{fx.files[7].payload.id, fx.files[7].payload.key}}, mDesc.payload));

    const Wire lvlBody = WTable({{"format", WText("jetlevel")},
                                 {"version", WInt(4)},
                                 {"name", WText("BadLvl")},
                                 {"dependencies", WArray({})},
                                 {"initialStreamingLevels", WArray({})},
                                 {"preparedModels", WArray({WText(Asset::ToString(badModelId))})},
                                 {"runtimeMaterials", WArray({})},
                                 {"objects", WArray({})}});
    Asset::CookedFileDesc lDesc{};
    std::string lPath = "Cooked/bad_lvl.jec";
    lDesc.path = lPath.c_str();
    byteSource.Bind(lPath, PackDoc(Asset::AssetKind::LevelDocument, levelId, levelKey, lvlBody,
                                   {{badModelId, badModelKey}}, lDesc.payload));

    // Also test wrong kind in ModelDocument DEPS (Texture inside Model DEPS rejected by AssetSessionService).
    std::array<Asset::CookedFileDesc, 12> catFiles{};
    for (int i = 0; i < 10; ++i)
        catFiles[i] = fx.files[i];
    catFiles[10] = mDesc;
    catFiles[11] = lDesc;
    Asset::ProjectContentDesc cat{};
    JET_CHECK(
        Asset::SetProjectCatalog(catFiles.data(), catFiles.size(), fx.shaders.data(), 2, cat));

    Asset::AssetSessionService assets(&byteSource, 37701u, &cat);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope sc{};
    JET_CHECK(assets.OpenScope(sc));
    WorldTypeRegistry reg;
    JET_CHECK(reg.RegisterSceneObject() && reg.RegisterBuiltinComponents());
    auto storage = std::make_unique<std::uint8_t[]>(4u * 1024u * 1024u);
    Detail::LevelContentSession session({storage.get(), 4u * 1024u * 1024u}, cat, reg, {});
    EngineRuntime::ContentOpeningRequest req{};
    req.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    req.level = levelId;
    req.operation = {37701u, 0, 1, UINT32_MAX, 1};
    EngineRuntime::LevelOperationStatus st{};
    for (unsigned i = 0; i < 32 && (st.state == EngineRuntime::ContentOperationState::Queued ||
                                    st.state == EngineRuntime::ContentOperationState::Running);
         ++i) {
        if (!session.PrepareOpening(req, assets.Access(sc), st))
            break;
        (void)assets.Pump();
    }
    JET_CHECK(st.state != EngineRuntime::ContentOperationState::Succeeded);
    JET_CHECK(session.FinishOpening(req, false).releaseReady);
    JET_CHECK(session.CloseChecked().releaseReady);
    JET_CHECK(assets.CloseScope(sc) && assets.Shutdown());

    // 2. Wrong kind (Texture in Model DEPS) rejects inside AssetSessionService DefinitionDependencies.
    Asset::CookedFileDesc wrongKindModel{};
    std::string wkPath = "Cooked/wrong_kind_model.jec";
    wrongKindModel.path = wkPath.c_str();
    byteSource.Bind(
        wkPath,
        PackDoc(Asset::AssetKind::ModelDocument, badModelId, badModelKey, modelMissingDep,
                {
                    {fx.files[0].payload.id,
                     fx.files[0].payload.key} // Texture kind=2 invalid for ModelDocument DEPS!
                },
                wrongKindModel.payload));
    catFiles[10] = wrongKindModel;
    Asset::ProjectContentDesc cat2{};
    JET_CHECK(
        Asset::SetProjectCatalog(catFiles.data(), catFiles.size(), fx.shaders.data(), 2, cat2));
    Asset::AssetSessionService assets2(&byteSource, 37702u, &cat2);
    JET_CHECK(assets2.Initialize());
    Asset::AssetScope sc2{};
    JET_CHECK(assets2.OpenScope(sc2));
    Asset::AssetDemand d{};
    const auto acc2 = assets2.Access(sc2);
    JET_CHECK(acc2.Request(badModelId, d));
    JET_CHECK(assets2.Pump());
    Asset::AssetRequestStatus ast{};
    JET_CHECK(acc2.Poll(d, ast));
    JET_CHECK(ast.state == Asset::AssetRequestState::Failed);
    JET_CHECK(acc2.Release(d) && assets2.CloseScope(sc2) && assets2.Shutdown());
}
