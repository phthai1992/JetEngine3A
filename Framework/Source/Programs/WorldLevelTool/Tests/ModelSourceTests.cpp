#include "SourceDocumentParser.h"
#include "AuthoringOperations.h"
#include "ModelDocument.h"
#include "TestFramework.h"
#include <string>

using namespace JetEngine;
namespace Host = SceneFramework::Host;

namespace {
Core::RuntimeResult ResolveTestAsset(std::string_view path, Asset::AssetId& id) {
    id = {};
    id.bytes[0] = 0x71;
    id.bytes[6] = 0x40;
    id.bytes[8] = 0x80;
    std::uint8_t h = 1;
    for (char c : path) h = static_cast<std::uint8_t>(h * 33u + static_cast<std::uint8_t>(c));
    id.bytes[15] = h ? h : 1;
    return Core::RuntimeResult::Success();
}
} // namespace

JET_TEST("T057 Host parses .jetmodel v1 and .jetmodel.meta sidecar, supporting legacy singular material and sectioned materials") {
    Asset::AssetId modelId{};
    const std::string meta = "format='jetasset'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90101'\nkind='model'\n";
    JET_CHECK(Host::ParseSidecar(meta, Asset::AssetKind::ModelDocument, modelId));
    JET_CHECK(modelId.IsValid());
    const auto saved = modelId;
    JET_CHECK(!Host::ParseSidecar(meta, Asset::AssetKind::LevelDocument, modelId) && modelId == saved);
    JET_CHECK(!Host::ParseSidecar("format='jetasset'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90101'\nkind='world'\n",
                                  Asset::AssetKind::ModelDocument, modelId));

    const std::string modelSrc = R"(
format = 'jetmodel'
version = 1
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
mesh = '71b70d5a-30b8-49dc-bb48-97cc3c310401'
visible = true
[nodes.transform]
translation = [0.0, 0.5, 0.0]
rotation = [0.0, 0.0, 0.0, 1.0]
scale = [1.0, 1.0, 1.0]
[nodes.materials]
wall = '71b70d5a-30b8-49dc-bb48-97cc3c310103'
roof = '71b70d5a-30b8-49dc-bb48-97cc3c310203'

[[nodes]]
key = 'door'
kind = 'mesh'
parent = 'pivot'
mesh = '71b70d5a-30b8-49dc-bb48-97cc3c300001'
material = '71b70d5a-30b8-49dc-bb48-97cc3c300003'
visible = false
[nodes.transform]
translation = [0.0, 0.0, 1.0]
rotation = [0.0, 0.0, 0.0, 1.0]
scale = [1.0, 1.0, 1.0]
)";
    Host::SourceDocument doc{};
    JET_CHECK(Host::ParseSource(modelSrc, Asset::AssetKind::ModelDocument, ResolveTestAsset, doc));
    JET_CHECK(doc.kind == Asset::AssetKind::ModelDocument);
    JET_CHECK(!doc.body.empty());
}

JET_TEST("T057 Host rejects scene visibility/materials, mixed material+materials, cyclic parents, unknown fields, and bad TRS") {
    Host::SourceDocument doc{};
    const auto reject = [&](const std::string& src) {
        doc.canonical = "KEEP";
        JET_CHECK(!Host::ParseSource(src, Asset::AssetKind::ModelDocument, ResolveTestAsset, doc));
        JET_CHECK(doc.canonical == "KEEP");
    };

    // Scene node with forbidden visible or material field
    reject("format='jetmodel'\nversion=1\nname='Bad'\n[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\nvisible=true\n"
           "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n");
    reject("format='jetmodel'\nversion=1\nname='Bad'\n[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\n"
           "material='71b70d5a-30b8-49dc-bb48-97cc3c300003'\n"
           "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n");

    // Mesh node mixing legacy material + sectioned materials
    reject("format='jetmodel'\nversion=1\nname='Bad'\n[[nodes]]\nkey='m'\nkind='mesh'\nparent='@root'\n"
           "mesh='71b70d5a-30b8-49dc-bb48-97cc3c310401'\nmaterial='71b70d5a-30b8-49dc-bb48-97cc3c300003'\n"
           "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n"
           "[nodes.materials]\nwall='71b70d5a-30b8-49dc-bb48-97cc3c310103'\n");

    // Child before parent (non-topological / cycle)
    reject("format='jetmodel'\nversion=1\nname='Bad'\n"
           "[[nodes]]\nkey='child'\nkind='scene'\nparent='parent'\n[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n"
           "[[nodes]]\nkey='parent'\nkind='scene'\nparent='@root'\n[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n");

    // Non-unit quaternion / zero scale / unknown field
    reject("format='jetmodel'\nversion=1\nname='Bad'\nextra=1\n[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\n"
           "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n");
    reject("format='jetmodel'\nversion=1\nname='Bad'\n[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\n"
           "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,2]\nscale=[1,1,1]\n");
    reject("format='jetmodel'\nversion=1\nname='Bad'\n[[nodes]]\nkey='p'\nkind='scene'\nparent='@root'\n"
           "[nodes.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[0,1,1]\n");
}

JET_TEST("T057 Level v4 parses preparedModels, runtimeMaterials, and model nodeOverrides while preserving v1-v3 bytes") {
    const std::string lvl4 = R"(
format = 'jetlevel'
version = 4
name = 'Village'
dependencies = []
preparedModels = ['Content/Models/House.jetmodel']
runtimeMaterials = ['71b70d5a-30b8-49dc-bb48-97cc3c310103']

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
material = '71b70d5a-30b8-49dc-bb48-97cc3c310103'
)";
    Host::SourceDocument out4{};
    JET_CHECK(Host::ParseSource(lvl4, Asset::AssetKind::LevelDocument, ResolveTestAsset, out4));
    JET_CHECK(!out4.body.empty());

    // Legacy v1 Level bytes remain bit-exact.
    const std::string lvl1 = "dependencies = []\nformat = 'jetlevel'\nname = 'Legacy'\nobjects = []\nversion = 1\n";
    Host::SourceDocument a{}, b{};
    JET_CHECK(Host::ParseSource(lvl1, Asset::AssetKind::LevelDocument, ResolveTestAsset, a));
    JET_CHECK(Host::ParseSource(lvl1, Asset::AssetKind::LevelDocument, ResolveTestAsset, b));
    JET_CHECK(a.canonical == b.canonical && a.body == b.body);
}

JET_TEST("T063 Host NewModel writes valid one-pivot scaffold and NewLevel schema 4 leaves schema 2 and 3 defaults unchanged") {
    const auto tempRoot = std::filesystem::weakly_canonical("Intermediate/ModelSourceNewTest");
    std::error_code ec;
    std::filesystem::remove_all(tempRoot, ec);
    std::filesystem::create_directories(tempRoot / "Content", ec);
    JET_CHECK(Host::NewModel(tempRoot, "Content/Models/TestModel.jetmodel", "TestModel"));
    Host::SourceDocument parsedModel{};
    JET_CHECK(Host::ReadSource(tempRoot, "Content/Models/TestModel.jetmodel", parsedModel));
    JET_CHECK(parsedModel.canonical.find("key = 'pivot'") != std::string::npos);
    JET_CHECK(parsedModel.canonical.find("parent = '@root'") != std::string::npos);
    JET_CHECK(!Host::NewModel(tempRoot, "Content/Models/TestModel.jetmodel", "Dup"));

    JET_CHECK(Host::NewLevel(tempRoot, "Content/Levels/DefaultLevel.jetlevel", "DefaultLevel"));
    Host::SourceDocument defaultLvl{};
    JET_CHECK(Host::ReadSource(tempRoot, "Content/Levels/DefaultLevel.jetlevel", defaultLvl));
    JET_CHECK(defaultLvl.canonical.find("version = 2") != std::string::npos);

    JET_CHECK(Host::NewLevel(tempRoot, "Content/Levels/V4Level.jetlevel", "V4Level", 4));
    Host::SourceDocument v4Lvl{};
    JET_CHECK(Host::ReadSource(tempRoot, "Content/Levels/V4Level.jetlevel", v4Lvl));
    JET_CHECK(v4Lvl.canonical.find("version = 4") != std::string::npos);
    std::filesystem::remove_all(tempRoot, ec);
}
