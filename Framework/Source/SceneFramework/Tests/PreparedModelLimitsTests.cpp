#include "LevelContentSession.h"
#include "PreparedModelStore.h"
#include "PreparedLevel.h"
#include "ModelDocument.h"
#include "LevelDocument.h"
#include "PlanDecodeContext.h"
#include "WorldTypeRegistry.h"
#include "Host/LevelStreamingApplication.h"
#include "CookedPayload.h"
#include "MeshSections.h"
#include "ProjectContent.h"
#include "AssetSessionService.h"
#include "EngineRuntime.h"
#include "World.h"
#include "RenderScene.h"
#include "GpuContentStore.h"
#include "NullRenderBackend.h"
#include "CookedCatalogFixture.h"
#include "TestFramework.h"
#include <algorithm>
#include <array>
#include <cstdio>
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

void PushU32(Wire& out, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
void PushU64(Wire& out, std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i)
        out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
Wire WBool(bool b) {
    return {1, static_cast<std::uint8_t>(b ? 1 : 0)};
}
Wire WInt(std::int64_t v) {
    Wire o{2};
    PushU64(o, static_cast<std::uint64_t>(v));
    return o;
}
Wire WDouble(double v) {
    Wire o{3};
    std::uint64_t bits = 0;
    std::memcpy(&bits, &v, 8);
    PushU64(o, bits);
    return o;
}
Wire WText(std::string_view s) {
    Wire o{4};
    PushU32(o, static_cast<std::uint32_t>(s.size()));
    o.insert(o.end(), s.begin(), s.end());
    return o;
}
Wire WArray(std::initializer_list<Wire> items) {
    Wire o{5};
    PushU32(o, static_cast<std::uint32_t>(items.size()));
    for (const auto& i : items)
        o.insert(o.end(), i.begin(), i.end());
    return o;
}
Wire WArrayVec(const std::vector<Wire>& items) {
    Wire o{5};
    PushU32(o, static_cast<std::uint32_t>(items.size()));
    for (const auto& i : items)
        o.insert(o.end(), i.begin(), i.end());
    return o;
}
Wire WTable(std::map<std::string, Wire> fields) {
    Wire o{6};
    PushU32(o, static_cast<std::uint32_t>(fields.size()));
    for (const auto& kv : fields) {
        PushU32(o, static_cast<std::uint32_t>(kv.first.size()));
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
Asset::AssetId MakeSyntheticAssetId(std::uint8_t tag, std::uint8_t sub = 1) {
    Asset::AssetId id{};
    id.bytes[0] = 0x72;
    id.bytes[6] = 0x40;
    id.bytes[8] = 0x80;
    id.bytes[14] = tag;
    id.bytes[15] = sub;
    return id;
}
Asset::ContentKey MakeSyntheticKey(std::uint8_t tag, std::uint8_t sub = 1) {
    Asset::ContentKey k{};
    k.bytes[0] = tag;
    k.bytes[1] = sub;
    k.bytes[31] = 0x5A;
    return k;
}

struct DepEntry {
    Asset::AssetId id{};
    Asset::ContentKey key{};
};

Wire WrapCook2(Asset::AssetKind kind, Asset::AssetId id, Asset::ContentKey key, const Wire& body,
               std::vector<DepEntry> deps, Asset::CookedPayloadDesc& outDesc) {
    std::sort(deps.begin(), deps.end(),
              [](const DepEntry& a, const DepEntry& b) { return a.id.bytes < b.id.bytes; });
    const std::size_t edgeBytes = deps.size() * 48;
    Wire out(160, 0);
    auto put32 = [&](unsigned at, std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i)
            out[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    std::copy_n("JETCOOK2", 8, out.begin());
    put32(8, 2);
    put32(12, 96);
    std::copy(id.bytes.begin(), id.bytes.end(), out.begin() + 16);
    std::copy(key.bytes.begin(), key.bytes.end(), out.begin() + 32);
    put32(64, static_cast<std::uint32_t>(160 + body.size() + edgeBytes));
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
    put32(136, static_cast<std::uint32_t>(160 + body.size()));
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

class MemoryByteSource final : public Asset::IAssetByteSource {
public:
    void Bind(std::string virtualPath, std::vector<std::uint8_t> data) {
        blobs_[std::move(virtualPath)] = std::move(data);
    }
    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& r,
                                  Asset::ByteReadTicket& out) override {
        auto it = r.relativePath ? blobs_.find(r.relativePath) : blobs_.end();
        if (it == blobs_.end() || r.offset > it->second.size() ||
            r.byteCount > it->second.size() - r.offset) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "MemoryBytes",
                                                "Missing blob");
        }
        const auto id = next_++;
        out = MakeTicket(id, 1);
        pending_[id] = {&it->second, static_cast<std::size_t>(r.offset),
                        static_cast<std::size_t>(r.byteCount)};
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Poll(Asset::ByteReadTicket id, Asset::ByteReadCompletion& out) override {
        if (!Owns(id))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "MemoryBytes", "Foreign ticket");
        auto it = pending_.find(id.Value());
        if (it == pending_.end()) {
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "MemoryBytes",
                                                "Missing ticket");
        }
        if (it->second.cancelled) {
            out.state = Asset::ByteReadState::Cancelled;
            out.result = Core::RuntimeResult::Failure(Core::RuntimeResultCode::Cancelled,
                                                      "MemoryBytes", "Cancelled");
            out.bytes = {};
        } else {
            out.state = Asset::ByteReadState::Ready;
            out.result = Core::RuntimeResult::Success();
            out.bytes = {it->second.data->data() + it->second.offset, it->second.count};
        }
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Cancel(Asset::ByteReadTicket id) override {
        if (!Owns(id))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "MemoryBytes", "Foreign ticket");
        auto it = pending_.find(id.Value());
        if (it != pending_.end())
            it->second.cancelled = true;
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult Release(Asset::ByteReadTicket id) override {
        if (!Owns(id))
            return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                "MemoryBytes", "Foreign ticket");
        pending_.erase(id.Value());
        return Core::RuntimeResult::Success();
    }

private:
    struct Slice {
        const std::vector<std::uint8_t>* data = nullptr;
        std::size_t offset = 0, count = 0;
        bool cancelled = false;
    };
    std::map<std::string, std::vector<std::uint8_t>> blobs_;
    std::map<std::uint64_t, Slice> pending_;
    std::uint64_t next_ = 1;
};

} // namespace

JET_TEST(
    "T074 PreparedModelStore and LevelContentSession accounting fits 4 MiB PlanPool and reports Windows/Clang sizes") {
    std::printf(
        "[015.SF.Layout] ModelDocument=%zu ModelNodeDesc=%zu ModelSlotOverride=%zu ModelDecodedStorage=%zu "
        "LevelDocument=%zu WorldDocument=%zu PlanPool=%zu PlanDecodeContext=%zu "
        "PreparedModelStore=%zu StoredModelNode=%zu PreparedLevel=%zu LevelContentSession=%zu StoredMeshLayout=%zu "
        "World=%zu SettlementWork=%zu RenderItem=%zu RenderScene=%zu RenderContent=%zu GpuContentStore=%zu AssetSessionService=%zu EngineRuntime=%zu\n",
        sizeof(ModelDocument), sizeof(ModelNodeDesc), sizeof(ModelSlotOverride),
        sizeof(ModelDecodedStorage), sizeof(LevelDocument), sizeof(WorldDocument), sizeof(PlanPool),
        sizeof(PlanDecodeContext), sizeof(Detail::PreparedModelStore),
        sizeof(Detail::StoredModelNode), sizeof(Detail::PreparedLevel),
        sizeof(Detail::LevelContentSession), sizeof(Detail::StoredMeshLayout), sizeof(World::World),
        sizeof(World::World::SettlementWork), sizeof(RenderCore::RenderItem),
        sizeof(RenderCore::RenderScene), sizeof(RenderCore::RenderContent),
        sizeof(RenderCore::GpuContentStore), sizeof(Asset::AssetSessionService),
        sizeof(EngineRuntime::EngineRuntime));

    JET_CHECK(sizeof(ModelDecodedStorage) <= 256u * 1024u);
    JET_CHECK(sizeof(Detail::PreparedModelStore) <= 512u * 1024u);
    JET_CHECK(sizeof(Detail::LevelContentSession) <= 768u * 1024u);
    JET_CHECK(sizeof(Detail::LevelContentSession) + 4u * sizeof(Detail::PreparedLevel) <=
              1024u * 1024u);
    JET_CHECK(Detail::kMaxPreparedModels == 64u && Detail::kMaxPreparedLayouts == 64u);
    JET_CHECK(kMaxModelNodes == 64u && Asset::kMaxMeshSlots == 32u);
}

JET_TEST(
    "T074 PreparedModelStore enforces exact 64-layout, 64-model, and 4 MiB PlanPool caps with exact-limit and one-over rollback") {
    // 1. Exact 64 layouts & 64 models inside a single 4 MiB PlanPool; 65th rejects cleanly; prepSlot releases restore.
    {
        auto poolMem = std::make_unique<std::uint8_t[]>(4u * 1024u * 1024u);
        PlanPool pool({poolMem.get(), 4u * 1024u * 1024u});

        std::array<Asset::CookedFileDesc, 64> catFiles{};
        std::array<std::string, 64> catPaths{};
        std::array<Asset::CookedFileDesc, 1> matFile{};
        catPaths[0] = "Cooked/m0.jec";
        for (std::uint32_t i = 0; i < 64u; ++i) {
            catPaths[i] = "Cooked/mesh_" + std::to_string(i) + ".jec";
            catFiles[i].path = catPaths[i].c_str();
            catFiles[i].payload.id = MakeSyntheticAssetId(10, static_cast<std::uint8_t>(i + 1));
            catFiles[i].payload.key = MakeSyntheticKey(10, static_cast<std::uint8_t>(i + 1));
            catFiles[i].payload.kind = Asset::AssetKind::Mesh;
            catFiles[i].payload.byteSize = 64;
        }
        Asset::ProjectContentDesc cat{};
        // Populate minimal catalog for Store constructor (1 material reused across models).
        std::array<Asset::CookedFileDesc, 64> storeCat = catFiles;
        storeCat[63].payload.kind = Asset::AssetKind::Material;
        JET_CHECK(Asset::SetProjectCatalog(storeCat.data(), 64, nullptr, 0, cat));

        auto store = std::make_unique<Detail::PreparedModelStore>(pool, cat);
        Asset::MeshSectionsView sec{};
        sec.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
        sec.slotCount = 32;
        sec.usedSlotMask = 0xFFFFFFFFu;
        for (std::uint32_t s = 0; s < 32u; ++s) {
            char keyBuf[16]{};
            std::snprintf(keyBuf, sizeof(keyBuf), "slot_%02u", s);
            JET_CHECK(Asset::TryMakeMeshSlotKey(keyBuf, sec.slots[s].key));
            sec.slots[s].defaultMaterial = storeCat[63].payload.id;
        }

        for (std::uint32_t i = 0; i < 64u; ++i) {
            std::uint32_t outIdx = 0;
            const auto meshId = MakeSyntheticAssetId(10, static_cast<std::uint8_t>(i + 1));
            const auto meshKey = MakeSyntheticKey(10, static_cast<std::uint8_t>(i + 1));
            sec.assetId = meshId;
            sec.contentKey = meshKey;
            JET_CHECK(store->ClaimLayout(meshId, meshKey, true, &sec, 0u, outIdx));
        }
        // 65th layout rejects cleanly.
        std::uint32_t extraLayout = 0;
        const auto extraId = MakeSyntheticAssetId(11, 1);
        const auto extraKey = MakeSyntheticKey(11, 1);
        sec.assetId = extraId;
        sec.contentKey = extraKey;
        JET_CHECK(store->ClaimLayout(extraId, extraKey, true, &sec, 0u, extraLayout).Code() ==
                  Core::RuntimeResultCode::CapacityExceeded);
        // Existing layout 0 claimed also by prepSlot=1 does NOT allocate another slot.
        std::uint32_t dupLayout = 0;
        const auto firstId = MakeSyntheticAssetId(10, 1);
        const auto firstKey = MakeSyntheticKey(10, 1);
        sec.assetId = firstId;
        sec.contentKey = firstKey;
        JET_CHECK(store->ClaimLayout(firstId, firstKey, true, &sec, 1u, dupLayout));
        JET_CHECK(dupLayout == 0u);
        // Release prepSlot=0 frees layouts 1..63 while retaining layout 0 for prepSlot=1; then a fresh layout succeeds!
        store->ReleasePrepSlot(0u);
        std::uint32_t reusedLayout = 0;
        sec.assetId = extraId;
        sec.contentKey = extraKey;
        JET_CHECK(store->ClaimLayout(extraId, extraKey, true, &sec, 1u, reusedLayout));

        // Now claim 64 distinct models (each referencing layout 0 and 4 nodes).
        const auto m0 = firstId;
        const auto mk0 = firstKey;
        std::array<ModelNodeDesc, 4> nodes{};
        JET_CHECK(TryMakeModelNodeName("pivot", nodes[0].name));
        nodes[0].parentIndex = -1;
        nodes[0].isMesh = false;
        for (int k = 1; k < 4; ++k) {
            char nb[16]{};
            std::snprintf(nb, sizeof(nb), "mesh_%d", k);
            JET_CHECK(TryMakeModelNodeName(nb, nodes[k].name));
            nodes[k].parentIndex = 0;
            nodes[k].isMesh = true;
            nodes[k].mesh = m0;
            nodes[k].meshKey = mk0;
        }
        for (std::uint32_t m = 0; m < 64u; ++m) {
            ModelDocument doc{};
            doc.id = MakeSyntheticAssetId(30, static_cast<std::uint8_t>(m + 1));
            doc.key = MakeSyntheticKey(30, static_cast<std::uint8_t>(m + 1));
            std::snprintf(doc.name.bytes.data(), doc.name.bytes.size(), "M%02u", m);
            doc.name.length = 3;
            doc.nodes = nodes.data();
            doc.nodeCount = 4;
            std::uint32_t outModel = 0;
            JET_CHECK(store->ClaimModel(doc, 1u, outModel));
        }
        // 65th model rejects as CapacityExceeded.
        ModelDocument over{};
        over.id = MakeSyntheticAssetId(31, 1);
        over.key = MakeSyntheticKey(31, 1);
        std::strcpy(over.name.bytes.data(), "Over");
        over.name.length = 4;
        over.nodes = nodes.data();
        over.nodeCount = 4;
        std::uint32_t outOver = 0;
        JET_CHECK(store->ClaimModel(over, 1u, outOver).Code() ==
                  Core::RuntimeResultCode::CapacityExceeded);
        std::printf("[015.SF.StorePeak] PeakUsed4MiB=%zu FinalUsed64Models=%zu\n", pool.PeakBytes(),
                    pool.UsedBytes());
        JET_CHECK(pool.PeakBytes() <= 4u * 1024u * 1024u);

        store->ReleasePrepSlot(1u);
        store->ClearAll();
        store.reset();
        JET_CHECK(pool.UsedBytes() == 0u);
    }

    // 2. Pool exhaustion rollback: one-over tiny PlanPool rejects cleanly without leaking or corrupting prior model.
    {
        std::array<std::uint8_t, 4096> tinyMem{};
        PlanPool tinyPool({tinyMem.data(), tinyMem.size()});
        Asset::CookedFileDesc mFile{};
        mFile.path = "Cooked/m.jec";
        mFile.payload.id = MakeSyntheticAssetId(40, 1);
        mFile.payload.key = MakeSyntheticKey(40, 1);
        mFile.payload.kind = Asset::AssetKind::Material;
        mFile.payload.byteSize = 64;
        Asset::ProjectContentDesc cat{};
        JET_CHECK(Asset::SetProjectCatalog(&mFile, 1, nullptr, 0, cat));

        auto store = std::make_unique<Detail::PreparedModelStore>(tinyPool, cat);
        std::uint32_t lIdx = 0;
        JET_CHECK(store->ClaimLayout(MakeSyntheticAssetId(41, 1), MakeSyntheticKey(41, 1), false,
                                     nullptr, 0u, lIdx));

        ModelNodeDesc smallNode{};
        JET_CHECK(TryMakeModelNodeName("p", smallNode.name));
        ModelDocument ok{};
        ok.id = MakeSyntheticAssetId(42, 1);
        ok.key = MakeSyntheticKey(42, 1);
        std::strcpy(ok.name.bytes.data(), "Small");
        ok.name.length = 5;
        ok.nodes = &smallNode;
        ok.nodeCount = 1;
        std::uint32_t okIdx = 0;
        JET_CHECK(store->ClaimModel(ok, 0u, okIdx));
        const std::size_t usedBeforeFail = tinyPool.UsedBytes();

        std::array<ModelNodeDesc, 63> bigNodes{};
        for (int i = 0; i < 63; ++i) {
            char b[16]{};
            std::snprintf(b, sizeof(b), "n%d", i);
            JET_CHECK(TryMakeModelNodeName(b, bigNodes[i].name));
            bigNodes[i].parentIndex = i == 0 ? -1 : 0;
        }
        ModelDocument tooBig{};
        tooBig.id = MakeSyntheticAssetId(42, 2);
        tooBig.key = MakeSyntheticKey(42, 2);
        std::strcpy(tooBig.name.bytes.data(), "Big");
        tooBig.name.length = 3;
        tooBig.nodes = bigNodes.data();
        tooBig.nodeCount = 63;
        std::uint32_t bigIdx = 0;
        JET_CHECK(store->ClaimModel(tooBig, 0u, bigIdx).Code() ==
                  Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(tinyPool.UsedBytes() == usedBeforeFail);
        store->ReleasePrepSlot(0u);
        store->ClearAll();
        store.reset();
        JET_CHECK(tinyPool.UsedBytes() == 0u);
    }
}

JET_TEST(
    "T074 LevelContentSession transient PreparedLevel disposal frees plan pool while retaining PreparedModel batching") {
    const char* env = std::getenv("JETENGINE_COOKED_FIXTURES");
    const std::string fxRoot = env ? env : "DerivedData/CookedFixtures";

    std::array<std::string, 5> paths{};
    std::array<Asset::CookedFileDesc, 5> files{};
    std::array<Asset::CookedShaderVariant, 1> shaders{};
    MemoryByteSource byteSource{};

    // Load a real cooked legacy mesh + material + texture from Sandbox fixtures.
    const std::array<const char*, 3> wanted{"Sandbox/mesh.jec", "Sandbox/material.jec",
                                            "Sandbox/texture.jec"};
    std::ifstream idx(fxRoot + "/index.txt");
    if (!idx.good())
        idx.open(fxRoot + "/MeshSections/index.txt");
    JET_CHECK(idx.good());
    std::string p, id, k, d;
    unsigned kind = 0;
    std::uint64_t sz = 0;
    while (idx >> p >> kind >> id >> k >> d >> sz) {
        for (std::size_t i = 0; i < 3; ++i) {
            if (p != wanted[i])
                continue;
            paths[i] = "Cooked/" + p;
            files[i].path = paths[i].c_str();
            JET_CHECK(Asset::TryParseAssetId(id, files[i].payload.id));
            JET_CHECK(Asset::TryParseContentKey(k, files[i].payload.key));
            JET_CHECK(Asset::TryParseContentKey(d, files[i].payload.digest));
            files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
            files[i].payload.byteSize = sz;
            std::ifstream in(fxRoot + "/" + p, std::ios::binary);
            std::vector<std::uint8_t> raw{std::istreambuf_iterator<char>(in), {}};
            JET_CHECK(raw.size() == sz);
            if (kind == 3) {
                Asset::CookedPayloadView mv{};
                JET_CHECK(Asset::ValidateCookedPayload({raw.data(), raw.size()}, files[i].payload,
                                                       {}, mv));
                std::copy_n(raw.data() + mv.chunks[0].offset + 16, 32,
                            shaders[0].key.bytes.begin());
                shaders[0].variant = raw[mv.chunks[0].offset + 8];
                shaders[0].layoutKey = shaders[0].variant;
                shaders[0].vertex =
                    shaders[0].variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                shaders[0].fragment =
                    shaders[0].variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
            }
            byteSource.Bind(paths[i], std::move(raw));
        }
    }
    for (int i = 0; i < 3; ++i)
        JET_CHECK(files[i].payload.id.IsValid());

    const auto modelId = MakeSyntheticAssetId(50, 1);
    const auto modelKey = MakeSyntheticKey(50, 1);
    const auto levelId = MakeSyntheticAssetId(51, 1);
    const auto levelKey = MakeSyntheticKey(51, 1);

    const Wire modelBody =
        WTable({{"format", WText("jetmodel")},
                {"name", WText("MiniHouse")},
                {"version", WInt(1)},
                {"nodes", WArray({WTable({{"key", WText("pivot")},
                                          {"kind", WText("scene")},
                                          {"parent", WText("@root")},
                                          {"transform", WTransform()}}),
                                  WTable({{"key", WText("body")},
                                          {"kind", WText("mesh")},
                                          {"parent", WText("pivot")},
                                          {"transform", WTransform(1.0)},
                                          {"mesh", WText(Asset::ToString(files[0].payload.id))},
                                          {"material", WText(Asset::ToString(files[1].payload.id))},
                                          {"visible", WBool(true)}})})}});
    auto modelBytes = WrapCook2(
        Asset::AssetKind::ModelDocument, modelId, modelKey, modelBody,
        {{files[0].payload.id, files[0].payload.key}, {files[1].payload.id, files[1].payload.key}},
        files[3].payload);
    paths[3] = "Cooked/mini_house.jec";
    files[3].path = paths[3].c_str();
    byteSource.Bind(paths[3], std::move(modelBytes));

    const Wire levelBody = WTable({{"format", WText("jetlevel")},
                                   {"version", WInt(4)},
                                   {"name", WText("TransientTest")},
                                   {"dependencies", WArray({})},
                                   {"initialStreamingLevels", WArray({})},
                                   {"preparedModels", WArray({WText(Asset::ToString(modelId))})},
                                   {"runtimeMaterials", WArray({})},
                                   {"objects", WArray({})}});
    auto levelBytes = WrapCook2(Asset::AssetKind::LevelDocument, levelId, levelKey, levelBody,
                                {{modelId, modelKey}}, files[4].payload);
    paths[4] = "Cooked/transient_level.jec";
    files[4].path = paths[4].c_str();
    byteSource.Bind(paths[4], std::move(levelBytes));

    Asset::ProjectContentDesc catalog{};
    JET_CHECK(Asset::SetProjectCatalog(files.data(), 5, shaders.data(), 1, catalog));

    Asset::AssetSessionService assets(&byteSource, 28100, &catalog);
    JET_CHECK(assets.Initialize());
    Asset::AssetScope startupScope, slotScope;
    JET_CHECK(assets.OpenScope(startupScope) && assets.OpenScope(slotScope));

    WorldTypeRegistry registry;
    JET_CHECK(registry.RegisterSceneObject() && registry.RegisterBuiltinComponents());
    auto storage = std::make_unique<std::uint8_t[]>(4u * 1024u * 1024u);
    Detail::LevelContentSession session({storage.get(), 4u * 1024u * 1024u}, catalog, registry, {});
    struct CleanupGuard {
        Detail::LevelContentSession& s;
        EngineRuntime::ContentOpeningRequest req;
        Asset::AssetSessionService& a;
        Asset::AssetScope st, sl;
        bool done = false;
        ~CleanupGuard() {
            if (!done) {
                (void)s.FinishOpening(req, false);
                (void)a.Pump();
                s.ReleaseResident(0u);
                (void)s.CloseChecked();
                (void)a.CloseScope(sl);
                (void)a.CloseScope(st);
                (void)a.BeginShutdown();
                (void)a.Drain();
                (void)a.Shutdown();
            }
        }
    };

    EngineRuntime::ContentOpeningRequest req{};
    req.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
    req.level = levelId;
    req.operation = {28100, 0, 1, UINT32_MAX, 1};
    CleanupGuard cleanup{session, req, assets, startupScope, slotScope};
    EngineRuntime::LevelOperationStatus status{};
    for (unsigned i = 0; i < 64 && status.actual != EngineRuntime::LevelActualState::Loaded; ++i) {
        JET_CHECK(session.PrepareOpening(req, assets.Access(startupScope), status));
        JET_CHECK(assets.Pump());
    }
    JET_CHECK(status.actual == EngineRuntime::LevelActualState::Loaded);
    const std::size_t beforeDispose = session.ContentMemory().planCurrent;
    JET_CHECK(beforeDispose > 0u);

    // Hold resident Level slot 0, then finish opening (disposes transient PreparedLevel!).
    JET_CHECK(session.HoldLevel(0u, assets.Access(slotScope)));
    JET_CHECK(session.FinishOpening(req, true).releaseReady);
    const std::size_t afterDispose = session.ContentMemory().planCurrent;
    std::printf(
        "[015.SF.TransientDispose] planBeforeFinish=%zu planAfterFinishRetainedStore=%zu peak=%zu\n",
        beforeDispose, afterDispose, session.ContentMemory().planPeak);
    JET_CHECK(afterDispose > 0u && afterDispose <= beforeDispose);

    // Query and batch-compose prepared model AFTER transient PreparedLevel plan was disposed!
    GameFramework::PreparedModelInfo info{};
    JET_CHECK(session.FindPreparedModel(0u, modelId, info));
    JET_CHECK(info.nodeCount == 2u && info.name.View() == "MiniHouse");

    GameFramework::CompositionRequirements batchReq{};
    std::uint64_t batchId = 0;
    JET_CHECK(session.ReservePreparedModelBatch(0u, info.ref.modelIndex, {}, batchReq, batchId));
    JET_CHECK(batchReq.owners == 1u && batchReq.components == 2u);
    GameFramework::ModelNodeKey nk{};
    std::int32_t parentIdx = -1;
    Math::Transform ltx{};
    bool isMesh = false, vis = false;
    GameFramework::PlayMeshSectionsSettings ms{};
    JET_CHECK(session.ComposePreparedModelNode(batchId, 0u, nk, parentIdx, ltx, isMesh, vis, ms) &&
              nk.View() == "pivot" && !isMesh);
    JET_CHECK(session.ComposePreparedModelNode(batchId, 1u, nk, parentIdx, ltx, isMesh, vis, ms) &&
              nk.View() == "body" && isMesh && ms.legacySingleton);
    JET_CHECK(session.FinishPreparedModelBatch(batchId));

    session.ReleaseResident(0u);
    JET_CHECK(session.CloseChecked().releaseReady);
    JET_CHECK(session.ContentMemory().planCurrent == 0u);
    JET_CHECK(assets.CloseScope(slotScope) && assets.CloseScope(startupScope));
    JET_CHECK(assets.BeginShutdown() && assets.Drain() && assets.Shutdown());
    cleanup.done = true;
}
