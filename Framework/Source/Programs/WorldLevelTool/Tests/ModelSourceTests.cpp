#include "SourceDocumentParser.h"
#include "AuthoringOperations.h"
#include "ModelDocument.h"
#include "TestFramework.h"
#include <string>

using namespace JetEngine;
namespace Host = SceneFramework::Host;

namespace {
constexpr const char* kModelId = "79c77b44-ef79-4b40-a42a-5c1d29b90101";
constexpr const char* kLevelId = "79c77b44-ef79-4b40-a42a-5c1d29b90102";

Core::RuntimeResult ResolveTestAsset(std::string_view path, Asset::AssetId& id) {
    id = {};
    id.bytes[0] = 0x71;
    id.bytes[6] = 0x40;
    id.bytes[8] = 0x80;
    std::uint32_t h = 2166136261u;
    for (char c : path) {
        h ^= static_cast<std::uint8_t>(c);
        h *= 16777619u;
    }
    id.bytes[12] = static_cast<std::uint8_t>((h >> 24) & 0xFFu);
    id.bytes[13] = static_cast<std::uint8_t>((h >> 16) & 0xFFu);
    id.bytes[14] = static_cast<std::uint8_t>((h >> 8) & 0xFFu);
    id.bytes[15] = static_cast<std::uint8_t>(h & 0xFFu);
    if (!id.IsValid())
        id.bytes[15] = 1;
    return Core::RuntimeResult::Success();
}
} // namespace

JET_TEST("T057 Host parses .jetmodel v1 with embedded assetId and 100% Content/... paths") {
    Asset::AssetId modelId{};
    const std::string header =
        "format='jetmodel'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90101'\nname='House'\n";
    JET_CHECK(Host::ParseEmbeddedAssetId(header, Asset::AssetKind::ModelDocument, modelId));
    JET_CHECK(modelId.IsValid());
    const auto saved = modelId;
    JET_CHECK(!Host::ParseEmbeddedAssetId(header, Asset::AssetKind::LevelDocument, modelId) &&
              modelId == saved);
    JET_CHECK(!Host::ParseEmbeddedAssetId(
        "format='jetworld'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90101'\nname='W'\n",
        Asset::AssetKind::ModelDocument, modelId));

    const std::string modelSrc = R"(
format = 'jetmodel'
version = 1
assetId = '79c77b44-ef79-4b40-a42a-5c1d29b90101'
name = 'House'

[[nodes]]
key = 'pivot'
kind = 'scene'
parent = '@root'
[nodes.transform]
translation = [0.0, 0.0, 0.0]
rotation = [0.0, 0.0, 0.0, 1.0]
scale = [1.0, 1.0, 1.0]

[[nodes]]
key = 'shell'
kind = 'mesh'
parent = 'pivot'
mesh = 'Content/Meshes/HouseShell.jetmesh'
visible = true
[nodes.transform]
translation = [0.0, 0.5, 0.0]
rotation = [0.0, 0.0, 0.0, 1.0]
scale = [1.0, 1.0, 1.0]
[nodes.materials]
wall = 'Content/Materials/M_Wall.jetmat'
roof = 'Content/Materials/M_Roof.jetmat'

[[nodes]]
key = 'door'
kind = 'mesh'
parent = 'pivot'
mesh = 'Content/Meshes/Door.jetmesh'
material = 'Content/Materials/M_Door.jetmat'
visible = false
[nodes.transform]
translation = [0.0, 0.0, 1.0]
rotation = [0.0, 0.0, 0.0, 1.0]
scale = [1.0, 1.0, 1.0]
)";
    Host::SourceDocument doc{};
    JET_CHECK(Host::ParseSource(modelSrc, Asset::AssetKind::ModelDocument, ResolveTestAsset, doc));
    JET_CHECK(doc.kind == Asset::AssetKind::ModelDocument);
    JET_CHECK(doc.assetId == modelId);
    JET_CHECK(!doc.body.empty());
}

JET_TEST(
    "T057 Host rejects scene visibility/materials, mixed material+materials, raw UUIDs, cyclic parents, unknown fields, and bad TRS") {
    Host::SourceDocument doc{};
    const auto reject = [&](const std::string& src) {
        doc.canonical = "KEEP";
        JET_CHECK(!Host::ParseSource(src, Asset::AssetKind::ModelDocument, ResolveTestAsset, doc));
        JET_CHECK(doc.canonical == "KEEP");
    };
    const std::string hdr =
        std::string("format='jetmodel'\nversion=1\nassetId='") + kModelId + "'\nname='Bad'\n";

    // Scene node with forbidden visible or material field
    reject(hdr + "[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\nvisible=true\n"
                 "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n");
    reject(hdr + "[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\n"
                 "material='Content/Materials/M_Door.jetmat'\n"
                 "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n");

    // Mesh node mixing legacy material + sectioned materials
    reject(hdr + "[[nodes]]\nkey='m'\nkind='mesh'\nparent='@root'\n"
                 "mesh='Content/Meshes/Shell.jetmesh'\nmaterial='Content/Materials/M_Door.jetmat'\n"
                 "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n"
                 "[nodes.materials]\nwall='Content/Materials/M_Wall.jetmat'\n");

    // Raw UUID instead of Content/... path must be rejected
    reject(hdr + "[[nodes]]\nkey='m'\nkind='mesh'\nparent='@root'\n"
                 "mesh='71b70d5a-30b8-49dc-bb48-97cc3c310401'\n"
                 "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n");

    // Child before parent (non-topological / cycle)
    reject(
        hdr +
        "[[nodes]]\nkey='child'\nkind='scene'\nparent='parent'\n[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n"
        "[[nodes]]\nkey='parent'\nkind='scene'\nparent='@root'\n[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n");

    // Non-unit quaternion / zero scale / unknown field
    reject(hdr + "extra=1\n[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\n"
                 "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n");
    reject(hdr + "[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\n"
                 "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,2]\nscale=[1,1,1]\n");
    reject(hdr + "[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\n"
                 "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[0,1,1]\n");
}

JET_TEST(
    "T057 Level v4 auto-infers preparedModels, resolves runtimeMaterials and nodeOverrides Content paths") {
    const std::string lvl4 = R"(
format = 'jetlevel'
version = 4
assetId = '79c77b44-ef79-4b40-a42a-5c1d29b90102'
name = 'Village'
runtimeMaterials = ['Content/Materials/M_Alt.jetmat']

[[objects]]
id = '79c77b44-ef79-4b40-a42a-5c1d29b90001'
type = 'jet.scene.object'
dataVersion = 1
name = 'HouseA'
updateEnabled = false
visible = true

[objects.transform]
translation = [1.0, 0.0, 0.0]
rotation = [0.0, 0.0, 0.0, 1.0]
scale = [1.0, 1.0, 1.0]

[objects.data]

[objects.model]
asset = 'Content/Models/House.jetmodel'

[[objects.model.nodeOverrides]]
node = 'door'
visible = true
[objects.model.nodeOverrides.materials]
material = 'Content/Materials/M_Alt.jetmat'
)";
    Host::SourceDocument out4{};
    JET_CHECK(Host::ParseSource(lvl4, Asset::AssetKind::LevelDocument, ResolveTestAsset, out4));
    JET_CHECK(!out4.body.empty());
    SceneFramework::WorldValue wv{};
    JET_CHECK(SceneFramework::DecodeWorldValue({out4.body.data(), out4.body.size()}, wv));
    SceneFramework::LevelDocument ld{};
    JET_CHECK(SceneFramework::DecodeLevelDocument(wv, ld));
    JET_CHECK(ld.preparedModelCount == 1);
    JET_CHECK(ld.runtimeMaterialCount == 1);

    // Legacy v1 Level bytes remain bit-exact.
    const std::string lvl1 =
        std::string("assetId = '") + kLevelId +
        "'\ndependencies = []\nformat = 'jetlevel'\nname = 'Legacy'\nobjects = []\nversion = 1\n";
    Host::SourceDocument a{}, b{};
    JET_CHECK(Host::ParseSource(lvl1, Asset::AssetKind::LevelDocument, ResolveTestAsset, a));
    JET_CHECK(Host::ParseSource(lvl1, Asset::AssetKind::LevelDocument, ResolveTestAsset, b));
    JET_CHECK(a.canonical == b.canonical && a.body == b.body);
}

JET_TEST("T063 Host NewModel writes valid one-pivot scaffold with embedded assetId and 0 .meta") {
    const auto tempRoot = std::filesystem::weakly_canonical("Intermediate/ModelSourceNewTest");
    std::error_code ec;
    std::filesystem::remove_all(tempRoot, ec);
    std::filesystem::create_directories(tempRoot / "Content", ec);
    JET_CHECK(Host::NewModel(tempRoot, "Content/Models/TestModel.jetmodel", "TestModel"));
    JET_CHECK(!std::filesystem::exists(tempRoot / "Content/Models/TestModel.jetmodel.meta"));
    Host::SourceDocument parsedModel{};
    JET_CHECK(Host::ReadSource(tempRoot, "Content/Models/TestModel.jetmodel", parsedModel));
    JET_CHECK(parsedModel.assetId.IsValid());
    JET_CHECK(parsedModel.canonical.find("key = 'pivot'") != std::string::npos);
    JET_CHECK(parsedModel.canonical.find("parent = '@root'") != std::string::npos);
    JET_CHECK(!Host::NewModel(tempRoot, "Content/Models/TestModel.jetmodel", "Dup"));

    JET_CHECK(Host::NewLevel(tempRoot, "Content/Levels/DefaultLevel.jetlevel", "DefaultLevel"));
    JET_CHECK(!std::filesystem::exists(tempRoot / "Content/Levels/DefaultLevel.jetlevel.meta"));
    Host::SourceDocument defaultLvl{};
    JET_CHECK(Host::ReadSource(tempRoot, "Content/Levels/DefaultLevel.jetlevel", defaultLvl));
    JET_CHECK(defaultLvl.canonical.find("version = 2") != std::string::npos);

    JET_CHECK(Host::NewLevel(tempRoot, "Content/Levels/V4Level.jetlevel", "V4Level", 4));
    Host::SourceDocument v4Lvl{};
    JET_CHECK(Host::ReadSource(tempRoot, "Content/Levels/V4Level.jetlevel", v4Lvl));
    JET_CHECK(v4Lvl.canonical.find("version = 4") != std::string::npos);
    std::filesystem::remove_all(tempRoot, ec);
}
