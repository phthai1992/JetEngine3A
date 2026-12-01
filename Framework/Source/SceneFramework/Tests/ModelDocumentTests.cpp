#include "WorldValue.h"
#include "ModelDocument.h"
#include "LevelDocument.h"
#include "PlanDecodeContext.h"
#include "CookedPayload.h"
#include "MeshSections.h"
#include "ProjectContent.h"
#include "TestFramework.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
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
Wire WTransform(double tx = 0.0, double ty = 0.0, double tz = 0.0, double rx = 0.0, double ry = 0.0,
                double rz = 0.0, double rw = 1.0, double sx = 1.0, double sy = 1.0,
                double sz = 1.0) {
    return WTable({{"translation", WArray({WDouble(tx), WDouble(ty), WDouble(tz)})},
                   {"rotation", WArray({WDouble(rx), WDouble(ry), WDouble(rz), WDouble(rw)})},
                   {"scale", WArray({WDouble(sx), WDouble(sy), WDouble(sz)})}});
}
Asset::AssetId MakeId(std::uint8_t tag, std::uint8_t sub = 1) {
    Asset::AssetId id{};
    id.bytes[0] = 0x71;
    id.bytes[6] = 0x40;
    id.bytes[8] = 0x80;
    id.bytes[14] = tag;
    id.bytes[15] = sub;
    return id;
}
Asset::ContentKey MakeKey(std::uint8_t tag) {
    Asset::ContentKey k{};
    k.bytes[0] = tag;
    k.bytes[31] = 0xA5;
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

Wire SceneNode(const char* key, const char* parent = "@root", Wire tx = WTransform()) {
    return WTable({{"key", WText(key)},
                   {"kind", WText("scene")},
                   {"parent", WText(parent)},
                   {"transform", tx}});
}
Wire LegacyMeshNode(const char* key, const char* parent, Asset::AssetId mesh, Asset::AssetId mat,
                    bool visible = true, Wire tx = WTransform()) {
    return WTable({{"key", WText(key)},
                   {"kind", WText("mesh")},
                   {"parent", WText(parent)},
                   {"transform", tx},
                   {"mesh", WText(Asset::ToString(mesh))},
                   {"material", WText(Asset::ToString(mat))},
                   {"visible", WBool(visible)}});
}
Wire SectionedMeshNode(const char* key, const char* parent, Asset::AssetId mesh,
                       std::map<std::string, Asset::AssetId> materials, bool visible = true,
                       Wire tx = WTransform()) {
    std::map<std::string, Wire> mats;
    for (const auto& kv : materials)
        mats.emplace(kv.first, WText(Asset::ToString(kv.second)));
    return WTable({{"key", WText(key)},
                   {"kind", WText("mesh")},
                   {"parent", WText(parent)},
                   {"transform", tx},
                   {"mesh", WText(Asset::ToString(mesh))},
                   {"materials", WTable(mats)},
                   {"visible", WBool(visible)}});
}
} // namespace

JET_TEST(
    "T055 ModelDocument kind6 semantic1 validates generic JETCOOK2 envelope and decodes 1 to 63 ordered nodes") {
    const auto meshLegacy = MakeId(1, 1), meshSect = MakeId(1, 2);
    const auto matWall = MakeId(3, 1), matRoof = MakeId(3, 2), matDoor = MakeId(3, 3);
    const auto modelId = MakeId(6, 1);
    const auto modelKey = MakeKey(6);

    const Wire body = WTable(
        {{"format", WText("jetmodel")},
         {"version", WInt(1)},
         {"name", WText("HouseModel")},
         {"nodes",
          WArray(
              {SceneNode("pivot", "@root"),
               SectionedMeshNode("shell", "pivot", meshSect, {{"roof", matRoof}, {"wall", matWall}},
                                 true, WTransform(0, 1, 0)),
               LegacyMeshNode("door", "pivot", meshLegacy, matDoor, true, WTransform(0, 0, 1)),
               LegacyMeshNode("porch", "@root", meshLegacy, matDoor, false,
                              WTransform(2, 0, 0))})}});
    const std::vector<DepEntry> exactDeps{
        {meshLegacy, MakeKey(11)}, {meshSect, MakeKey(12)}, {matWall, MakeKey(21)},
        {matRoof, MakeKey(22)},    {matDoor, MakeKey(23)},
    };
    Asset::CookedPayloadDesc desc{};
    const auto bytes =
        WrapCook2(Asset::AssetKind::ModelDocument, modelId, modelKey, body, exactDeps, desc);
    Asset::CookedPayloadView view{};
    JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, desc, {}, view));

    alignas(std::max_align_t) std::array<std::uint8_t, 128 * 1024> storage{};
    PlanPool pool({storage.data(), storage.size()});
    ModelDocument decoded{};
    {
        PlanDecodeContext ctx(pool);
        JET_CHECK(DecodeCookedModel(view, ctx, decoded));
        JET_CHECK(decoded.version == 1 && decoded.id == modelId && decoded.key == modelKey);
        JET_CHECK(decoded.name.View() == "HouseModel");
        JET_CHECK(decoded.nodeCount == 4);
        JET_CHECK(decoded.nodes[0].name.View() == "pivot" &&
                  decoded.nodes[0].parentIndex == kModelInvalidParentIndex);
        JET_CHECK(decoded.nodes[1].name.View() == "shell" && decoded.nodes[1].parentIndex == 0 &&
                  decoded.nodes[1].mesh == meshSect);
        JET_CHECK(decoded.nodes[1].overrideCount == 2);
        JET_CHECK(decoded.nodes[2].name.View() == "door" && decoded.nodes[2].parentIndex == 0 &&
                  decoded.nodes[2].mesh == meshLegacy);
        JET_CHECK(decoded.nodes[2].overrideCount == 1);
        JET_CHECK(decoded.overrides[decoded.nodes[2].firstOverride].slotKey.View() == "material");
        JET_CHECK(decoded.overrides[decoded.nodes[2].firstOverride].material == matDoor);
        JET_CHECK(decoded.nodes[3].name.View() == "porch" &&
                  decoded.nodes[3].parentIndex == kModelInvalidParentIndex &&
                  !decoded.nodes[3].visible);
        JET_CHECK(decoded.dependencyCount == 5);
        JET_CHECK(pool.UsedBytes() > 0);
    }
    JET_CHECK(pool.UsedBytes() == 0);

    // 63 explicit nodes pass; 64 explicit nodes reject while preserving output.
    std::vector<Wire> maxNodes;
    maxNodes.reserve(64);
    for (unsigned i = 0; i < 63; ++i) {
        std::string key = "node_" + std::to_string(i);
        maxNodes.push_back(SceneNode(key.c_str(), "@root"));
    }
    const Wire body63 = WTable({{"format", WText("jetmodel")},
                                {"version", WInt(1)},
                                {"name", WText(std::string(128, 'M'))},
                                {"nodes", WArrayVec(maxNodes)}});
    Asset::CookedPayloadDesc desc63{};
    auto bytes63 =
        WrapCook2(Asset::AssetKind::ModelDocument, modelId, modelKey, body63, {}, desc63);
    Asset::CookedPayloadView view63{};
    JET_CHECK(Asset::ValidateCookedPayload({bytes63.data(), bytes63.size()}, desc63, {}, view63));
    {
        PlanDecodeContext ctx(pool);
        ModelDocument ok63{};
        JET_CHECK(DecodeCookedModel(view63, ctx, ok63));
        JET_CHECK(ok63.nodeCount == 63 && ok63.name.View().size() == 128);

        maxNodes.push_back(SceneNode("node_63", "@root"));
        const Wire body64 = WTable({{"format", WText("jetmodel")},
                                    {"version", WInt(1)},
                                    {"name", WText("TooMany")},
                                    {"nodes", WArrayVec(maxNodes)}});
        Asset::CookedPayloadDesc desc64{};
        auto bytes64 =
            WrapCook2(Asset::AssetKind::ModelDocument, modelId, modelKey, body64, {}, desc64);
        Asset::CookedPayloadView view64{};
        JET_CHECK(
            Asset::ValidateCookedPayload({bytes64.data(), bytes64.size()}, desc64, {}, view64));
        ok63.name.bytes[0] = 'K';
        JET_CHECK(!DecodeCookedModel(view64, ctx, ok63));
        JET_CHECK(ok63.name.bytes[0] == 'K');
    }
}

JET_TEST(
    "T055 ModelDocument rejects corrupt graph, mixed visuals, missing legacy material, nested factories, and forged views") {
    const auto meshId = MakeId(1, 1), matId = MakeId(3, 1), modelId = MakeId(6, 2);
    const auto modelKey = MakeKey(7);
    const std::vector<DepEntry> deps{{meshId, MakeKey(11)}, {matId, MakeKey(21)}};

    alignas(std::max_align_t) std::array<std::uint8_t, 64 * 1024> storage{};
    PlanPool pool({storage.data(), storage.size()});

    auto checkRejects = [&](const Wire& badBody, const std::vector<DepEntry>& bodyDeps) {
        Asset::CookedPayloadDesc d{};
        auto bytes =
            WrapCook2(Asset::AssetKind::ModelDocument, modelId, modelKey, badBody, bodyDeps, d);
        Asset::CookedPayloadView v{};
        if (!Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, d, {}, v))
            return;
        PlanDecodeContext ctx(pool);
        ModelDocument out{};
        out.version = 99;
        JET_CHECK(!DecodeCookedModel(v, ctx, out));
        JET_CHECK(out.version == 99);
    };

    // Forged payload view
    {
        Asset::CookedPayloadView forged{};
        forged.descriptor.kind = Asset::AssetKind::ModelDocument;
        forged.chunkCount = 2;
        forged.chunks[0].offset = UINT64_MAX;
        PlanDecodeContext ctx(pool);
        ModelDocument out{};
        out.version = 77;
        JET_CHECK(!DecodeCookedModel(forged, ctx, out));
        JET_CHECK(out.version == 77);
    }

    // Wrong semantic version / empty name / zero nodes
    checkRejects(WTable({{"format", WText("jetmodel")},
                         {"version", WInt(2)},
                         {"name", WText("X")},
                         {"nodes", WArray({SceneNode("a")})}}),
                 {});
    checkRejects(WTable({{"format", WText("jetmodel")},
                         {"version", WInt(1)},
                         {"name", WText("")},
                         {"nodes", WArray({SceneNode("a")})}}),
                 {});
    checkRejects(WTable({{"format", WText("jetmodel")},
                         {"version", WInt(1)},
                         {"name", WText("X")},
                         {"nodes", WArray({})}}),
                 {});

    // Unknown parent, backward parent, duplicate key
    checkRejects(WTable({{"format", WText("jetmodel")},
                         {"version", WInt(1)},
                         {"name", WText("X")},
                         {"nodes", WArray({SceneNode("a", "missing")})}}),
                 {});
    checkRejects(
        WTable({{"format", WText("jetmodel")},
                {"version", WInt(1)},
                {"name", WText("X")},
                {"nodes", WArray({SceneNode("child", "parent"), SceneNode("parent", "@root")})}}),
        {});
    checkRejects(WTable({{"format", WText("jetmodel")},
                         {"version", WInt(1)},
                         {"name", WText("X")},
                         {"nodes", WArray({SceneNode("dup"), SceneNode("dup")})}}),
                 {});

    // Scene node with forbidden material or visibility
    checkRejects(WTable({{"format", WText("jetmodel")},
                         {"version", WInt(1)},
                         {"name", WText("X")},
                         {"nodes", WArray({WTable({{"key", WText("s")},
                                                   {"kind", WText("scene")},
                                                   {"parent", WText("@root")},
                                                   {"transform", WTransform()},
                                                   {"visible", WBool(true)}})})}}),
                 {});
    checkRejects(
        WTable({{"format", WText("jetmodel")},
                {"version", WInt(1)},
                {"name", WText("X")},
                {"nodes", WArray({WTable({{"key", WText("s")},
                                          {"kind", WText("scene")},
                                          {"parent", WText("@root")},
                                          {"transform", WTransform()},
                                          {"material", WText(Asset::ToString(matId))}})})}}),
        deps);

    // Mixed legacy material + sectioned materials
    checkRejects(
        WTable(
            {{"format", WText("jetmodel")},
             {"version", WInt(1)},
             {"name", WText("X")},
             {"nodes", WArray({WTable(
                           {{"key", WText("m")},
                            {"kind", WText("mesh")},
                            {"parent", WText("@root")},
                            {"transform", WTransform()},
                            {"mesh", WText(Asset::ToString(meshId))},
                            {"material", WText(Asset::ToString(matId))},
                            {"materials", WTable({{"wall", WText(Asset::ToString(matId))}})}})})}}),
        deps);

    // Nested recipe / factory field
    checkRejects(WTable({{"format", WText("jetmodel")},
                         {"version", WInt(1)},
                         {"name", WText("X")},
                         {"nodes", WArray({WTable({{"key", WText("s")},
                                                   {"kind", WText("scene")},
                                                   {"parent", WText("@root")},
                                                   {"transform", WTransform()},
                                                   {"factory", WText("Forbidden")}})})}}),
                 {});

    // DEPS missing required mesh dependency or extra unused dependency
    checkRejects(WTable({{"format", WText("jetmodel")},
                         {"version", WInt(1)},
                         {"name", WText("X")},
                         {"nodes", WArray({LegacyMeshNode("m", "@root", meshId, matId)})}}),
                 {{meshId, MakeKey(11)}});
    checkRejects(WTable({{"format", WText("jetmodel")},
                         {"version", WInt(1)},
                         {"name", WText("X")},
                         {"nodes", WArray({SceneNode("s")})}}),
                 deps);
}

JET_TEST(
    "T055 Level v4 validates model bindings, nodeOverrides, mixed visual rejection, and node/component key uniqueness") {
    const auto modelId = MakeId(6, 5), altMat = MakeId(3, 9), objId = MakeId(9, 1);
    const Wire baseObj = WTable(
        {{"id", WText(Asset::ToString(objId))},
         {"type", WText("jet.scene.object")},
         {"dataVersion", WInt(1)},
         {"name", WText("House0")},
         {"updateEnabled", WBool(false)},
         {"visible", WBool(true)},
         {"transform", WTransform()},
         {"data", WTable({})},
         {"model",
          WTable({{"asset", WText(Asset::ToString(modelId))},
                  {"nodeOverrides",
                   WArray({WTable({{"node", WText("porch")},
                                   {"materials",
                                    WTable({{"material", WText(Asset::ToString(altMat))}})}})})}})},
         {"components", WArray({WTable({{"key", WText("cam")},
                                        {"type", WText("jet.camera")},
                                        {"dataVersion", WInt(1)},
                                        {"updateEnabled", WBool(false)},
                                        {"data", WTable({{"verticalFovRadians", WDouble(1.0)},
                                                         {"nearPlane", WDouble(0.1)},
                                                         {"farPlane", WDouble(100.0)}})}})})}});
    const Wire lvl4 = WTable({{"format", WText("jetlevel")},
                              {"version", WInt(4)},
                              {"name", WText("ModelLevel")},
                              {"dependencies", WArray({})},
                              {"preparedModels", WArray({WText(Asset::ToString(modelId))})},
                              {"runtimeMaterials", WArray({WText(Asset::ToString(altMat))})},
                              {"objects", WArray({baseObj})}});
    WorldValue lv{};
    JET_CHECK(DecodeWorldValue({lvl4.data(), lvl4.size()}, lv));
    LevelDocument doc{};
    JET_CHECK(DecodeLevelDocument(lv, doc));
    JET_CHECK(doc.semanticVersion == 4);

    // Mixed object.model + object.visual must reject without mutating output.
    Wire mixedObj = WTable({{"id", WText(Asset::ToString(objId))},
                            {"type", WText("jet.scene.object")},
                            {"dataVersion", WInt(1)},
                            {"name", WText("Mixed")},
                            {"updateEnabled", WBool(false)},
                            {"visible", WBool(true)},
                            {"transform", WTransform()},
                            {"data", WTable({})},
                            {"model", WTable({{"asset", WText(Asset::ToString(modelId))}})},
                            {"visual", WTable({{"mesh", WText(Asset::ToString(MakeId(1, 1)))},
                                               {"material", WText(Asset::ToString(altMat))}})}});
    Wire badLvl = WTable({{"format", WText("jetlevel")},
                          {"version", WInt(4)},
                          {"name", WText("MixedLvl")},
                          {"dependencies", WArray({})},
                          {"preparedModels", WArray({WText(Asset::ToString(modelId))})},
                          {"objects", WArray({mixedObj})}});
    WorldValue badVal{};
    JET_CHECK(DecodeWorldValue({badLvl.data(), badLvl.size()}, badVal));
    LevelDocument preserved{};
    preserved.name[0] = 'P';
    JET_CHECK(!DecodeLevelDocument(badVal, preserved));
    JET_CHECK(preserved.name[0] == 'P');
}

JET_TEST(
    "T082 ModelDocument and LevelNodeOverride report node, slot, dep, and model provenance with distinct result codes") {
    const auto meshId = MakeId(1, 2), matId = MakeId(3, 2), modelId = MakeId(6, 9);
    const auto modelKey = MakeKey(19);
    alignas(std::max_align_t) std::array<std::uint8_t, 64 * 1024> storage{};
    PlanPool pool({storage.data(), storage.size()});

    auto decodeRaw = [&](const Wire& body, const std::vector<DepEntry>& deps,
                         Core::RuntimeResult& outRes) {
        Asset::CookedPayloadDesc d{};
        auto bytes = WrapCook2(Asset::AssetKind::ModelDocument, modelId, modelKey, body, deps, d);
        Asset::CookedPayloadView v{};
        JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, d, {}, v));
        PlanDecodeContext ctx(pool);
        ModelDocument out{};
        outRes = DecodeCookedModel(v, ctx, out);
        JET_CHECK(!outRes);
    };

    // Unsupported semantic version -> RuntimeResultCode::Unsupported
    {
        Core::RuntimeResult res = Core::RuntimeResult::Success();
        const Wire body = WTable({{"format", WText("jetmodel")},
                                  {"version", WInt(9)},
                                  {"name", WText("Ver")},
                                  {"nodes", WArray({SceneNode("a")})}});
        decodeRaw(body, {}, res);
        JET_CHECK(res.Code() == Core::RuntimeResultCode::Unsupported);
        JET_CHECK(res.Message().find(Asset::ToString(modelId)) != std::string::npos);
    }

    // >63 nodes -> CapacityExceeded
    {
        std::vector<Wire> nodes;
        for (int i = 0; i < 64; ++i) {
            const auto nodeName = "n_" + std::to_string(i);
            nodes.push_back(SceneNode(nodeName.c_str()));
        }
        Core::RuntimeResult res = Core::RuntimeResult::Success();
        const Wire body = WTable({{"format", WText("jetmodel")},
                                  {"version", WInt(1)},
                                  {"name", WText("Cap")},
                                  {"nodes", WArrayVec(nodes)}});
        decodeRaw(body, {}, res);
        JET_CHECK(res.Code() == Core::RuntimeResultCode::CapacityExceeded);
    }

    // >32 slots on a named node -> CapacityExceeded + node index & key provenance
    {
        std::map<std::string, Wire> mats;
        for (int s = 0; s < 33; ++s)
            mats.emplace("slot_" + std::to_string(s), WText(Asset::ToString(matId)));
        const Wire badMeshNode = WTable({{"key", WText("overloaded_body")},
                                         {"kind", WText("mesh")},
                                         {"parent", WText("@root")},
                                         {"transform", WTransform()},
                                         {"mesh", WText(Asset::ToString(meshId))},
                                         {"materials", WTable(mats)}});
        Core::RuntimeResult res = Core::RuntimeResult::Success();
        const Wire body = WTable({{"format", WText("jetmodel")},
                                  {"version", WInt(1)},
                                  {"name", WText("SlotCap")},
                                  {"nodes", WArray({SceneNode("pivot"), badMeshNode})}});
        decodeRaw(body, {{meshId, MakeKey(11)}, {matId, MakeKey(21)}}, res);
        JET_CHECK(res.Code() == Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(res.Message().find("#1") != std::string::npos);
        JET_CHECK(res.Message().find("overloaded_body") != std::string::npos);
    }

    // Node slot material UUID error -> DataInvalid + node key & slot key provenance
    {
        const Wire badSlotNode =
            WTable({{"key", WText("roof_mesh")},
                    {"kind", WText("mesh")},
                    {"parent", WText("@root")},
                    {"transform", WTransform()},
                    {"mesh", WText(Asset::ToString(meshId))},
                    {"materials", WTable({{"trim_slot", WText("not-a-uuid")}})}});
        Core::RuntimeResult res = Core::RuntimeResult::Success();
        const Wire body = WTable({{"format", WText("jetmodel")},
                                  {"version", WInt(1)},
                                  {"name", WText("BadSlot")},
                                  {"nodes", WArray({SceneNode("pivot"), badSlotNode})}});
        decodeRaw(body, {{meshId, MakeKey(11)}}, res);
        JET_CHECK(res.Code() == Core::RuntimeResultCode::DataInvalid);
        JET_CHECK(res.Message().find("#1") != std::string::npos);
        JET_CHECK(res.Message().find("roof_mesh") != std::string::npos);
        JET_CHECK(res.Message().find("trim_slot") != std::string::npos);
    }

    // DEPS mismatch -> dependency index + asset UUID provenance
    {
        Core::RuntimeResult res = Core::RuntimeResult::Success();
        const Wire body =
            WTable({{"format", WText("jetmodel")},
                    {"version", WInt(1)},
                    {"name", WText("DepProv")},
                    {"nodes", WArray({LegacyMeshNode("m", "@root", meshId, matId)})}});
        // Swap DEPS order / supply bogus second asset ID matching matId missing/mismatch
        const auto wrongId = MakeId(1, 250);
        decodeRaw(body, {{meshId, MakeKey(11)}, {wrongId, MakeKey(21)}}, res);
        JET_CHECK(res.Code() == Core::RuntimeResultCode::DataInvalid);
        JET_CHECK(res.Message().find("DEPS #") != std::string::npos);
        JET_CHECK(res.Message().find(Asset::ToString(wrongId)) != std::string::npos);
    }

    // LevelNodeOverride provenance check (slot >32 -> CapacityExceeded + node name)
    {
        std::map<std::string, Wire> mats;
        for (int s = 0; s < 33; ++s)
            mats.emplace("s_" + std::to_string(s), WText(Asset::ToString(matId)));
        const Wire ovWire = WTable({{"node", WText("porch_wall")}, {"materials", WTable(mats)}});
        WorldValue ovVal{};
        JET_CHECK(DecodeWorldValue({ovWire.data(), ovWire.size()}, ovVal));
        LevelNodeOverride ov{};
        auto r = DecodeLevelNodeOverride(ovVal, ov);
        JET_CHECK(!r);
        JET_CHECK(r.Code() == Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(r.Message().find("porch_wall") != std::string::npos);
    }
}
