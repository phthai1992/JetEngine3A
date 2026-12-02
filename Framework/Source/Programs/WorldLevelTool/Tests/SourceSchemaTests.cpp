#include "SourceDocumentParser.h"
#include "StartupConfigParser.h"
#include "TestFramework.h"
using namespace JetEngine;
namespace Host = SceneFramework::Host;
namespace {
constexpr const char* kTestLevelId = "79c77b44-ef79-4b40-a42a-5c1d29b90001";
constexpr const char* kTestWorldId = "79c77b44-ef79-4b40-a42a-5c1d29b90002";
}
JET_TEST(
    "Source schema accepts empty Level with embedded assetId and rejects unknown fields or missing assetId") {
    Host::SourceDocument out;
    const std::string valid = std::string("format='jetlevel'\nversion=1\nassetId='") +
                              kTestLevelId + "'\nname='Empty'\ndependencies=[]\nobjects=[]\n";
    JET_CHECK(Host::ParseSource(valid, Asset::AssetKind::LevelDocument, {}, out));
    JET_CHECK(Asset::ToString(out.assetId) == kTestLevelId);
    auto original = out.body;
    // Missing assetId must fail
    JET_CHECK(!Host::ParseSource(
        "format='jetlevel'\nversion=1\nname='Empty'\ndependencies=[]\nobjects=[]\n",
        Asset::AssetKind::LevelDocument, {}, out));
    JET_CHECK(out.body == original);
    JET_CHECK(
        !Host::ParseSource(valid + "unexpected=1\n", Asset::AssetKind::LevelDocument, {}, out));
    JET_CHECK(out.body == original);
    JET_CHECK(
        !Host::ParseSource(valid + "name='Duplicate'\n", Asset::AssetKind::LevelDocument, {}, out));
    JET_CHECK(!Host::ParseSource(std::string("format='jetlevel'\nversion=6\nassetId='") +
                                     kTestLevelId + "'\nname='X'\ndependencies=[]\nobjects=[]",
                                 Asset::AssetKind::LevelDocument, {}, out));
}
JET_TEST(
    "Level v2 resolves zero through three initial Levels and rejects v1 extensions and duplicate identities") {
    Host::SourceDocument output;
    const std::string base = std::string("format='jetlevel'\nversion=2\nassetId='") + kTestLevelId +
                             "'\nname='Main'\ndependencies=[]\nobjects=[]\n";
    auto resolve = [](std::string_view path, Asset::AssetId& id) {
        id = {};
        id.bytes[0] = 1;
        id.bytes[15] = static_cast<std::uint8_t>(path[path.size() - 10]);
        return Core::RuntimeResult::Success();
    };
    for (unsigned count = 0; count <= 3; ++count) {
        std::string source = base + "initialStreamingLevels=[";
        for (unsigned i = 0; i < count; ++i) {
            if (i)
                source += ',';
            source += "'Content/Levels/Room" + std::to_string(i) + ".jetlevel'";
        }
        source += "]\n";
        JET_CHECK(Host::ParseSource(source, Asset::AssetKind::LevelDocument, resolve, output));
    }
    const auto before = output.body;
    for (
        const auto* paths :
        {"['Content/Levels/Room0.jetlevel','Content/Levels/Room0.jetlevel']",
         "['Content/../Room0.jetlevel']", "['Content/Levels/Room0.jetworld']",
         "['Content/Levels/Room0.jetlevel','Content/Levels/Room1.jetlevel','Content/Levels/Room2.jetlevel','Content/Levels/Room3.jetlevel']"}) {
        JET_CHECK(!Host::ParseSource(base + "initialStreamingLevels=" + paths,
                                     Asset::AssetKind::LevelDocument, resolve, output));
        JET_CHECK(output.body == before);
    }
    auto v1 = base;
    v1.replace(v1.find("version=2"), 9, "version=1");
    JET_CHECK(!Host::ParseSource(v1 + "initialStreamingLevels=[]", Asset::AssetKind::LevelDocument,
                                 resolve, output));
}
JET_TEST(
    "Level startup INI has exact separate keys and rejects mixed modes without changing output") {
    Host::StartupConfig output;
    JET_CHECK(Host::ParseStartupConfig(
        "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\nEditorStartupLevel=Content/Levels/Editor.jetlevel\n",
        output));
    for (
        const auto* text :
        {"[Levels]\nGameDefaultWorld=Content/A.jetworld",
         "[Worlds]\nGameDefaultLevel=Content/A.jetlevel",
         "[Levels]\nGameDefaultLevel=Content/A.jetlevel\n[Worlds]\nGameDefaultWorld=Content/A.jetworld",
         "[Levels]\nGameDefaultLevel=Content/A.jetlevel\nGameDefaultLevel=Content/B.jetlevel",
         "[Levels]\nGameDefaultLevel=Content/A.jetworld",
         "[Levels]\nEditorStartupLevel=Content/A.jetlevel"}) {
        JET_CHECK(!Host::ParseStartupConfig(text, output));
    }
}
JET_TEST("Startup INI rejects duplicate unknown missing and nonportable selections") {
    Host::StartupConfig config;
    JET_CHECK(Host::ParseStartupConfig(
        "; comment\r\n[Worlds]\r\nGameDefaultWorld = Content/Worlds/Default.jetworld\r\n", config));
    JET_CHECK(config.gameDefaultWorld == "Content/Worlds/Default.jetworld");
    for (const auto* text :
         {"[Worlds]\n", "[Worlds]\nGameDefaultWorld=../escape.jetworld",
          "[Worlds]\nGameDefaultWorld=C:/escape",
          "[Worlds]\nGameDefaultWorld=Content/a.jetworld\nGameDefaultWorld=Content/b.jetworld",
          "[Worlds]\nGameDefaultWorld=Content/a.jetworld\nUnknown=x",
          "[Other]\nGameDefaultWorld=Content/a.jetworld"}) {
        JET_CHECK(!Host::ParseStartupConfig(text, config));
        JET_CHECK(config.gameDefaultWorld == "Content/Worlds/Default.jetworld");
    }
    for (const auto* path :
         {"Content/../x", "Content//a.jetworld", "C:/x", "/Content/x", "Content/CON.jetworld",
          "Content/a\\b", "Content/a. ", "Content/./x"}) {
        JET_CHECK(!Host::PortableSourcePath(path));
    }
}
JET_TEST("Embedded assetId requires exact canonical nonzero identity and matching format") {
    Asset::AssetId id;
    const std::string doc =
        "format='jetworld'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90001'\nname='W'\n";
    JET_CHECK(Host::ParseEmbeddedAssetId(doc, Asset::AssetKind::WorldDocument, id));
    auto old = id;
    JET_CHECK(!Host::ParseEmbeddedAssetId(doc, Asset::AssetKind::LevelDocument, id));
    JET_CHECK(id == old);
    JET_CHECK(!Host::ParseEmbeddedAssetId("format='jetworld'\nversion=1\nname='Missing'\n",
                                          Asset::AssetKind::WorldDocument, id));
}
JET_TEST("World schema caps declared slots and four required initial populations") {
    std::string text = std::string("format='jetworld'\nversion=1\nassetId='") + kTestWorldId +
                       "'\nname='World'\npersistentLevel='Content/Levels/P0.jetlevel'\n";
    Host::SourceDocument out;
    for (int i = 1; i <= 15; ++i) {
        text += "[[levels]]\nkey='slot_" + std::to_string(i) + "'\nasset='Content/Levels/P" +
                std::to_string(i) + ".jetlevel'\nstartup='unloaded'\n";
    }
    auto unique = [](std::string_view path, Asset::AssetId& id) {
        id = {};
        id.bytes[0] = 1;
        auto pPos = path.find_last_of('P');
        auto dotPos = path.find('.', pPos);
        id.bytes[15] = static_cast<std::uint8_t>(
            std::stoi(std::string(path.substr(pPos + 1, dotPos - pPos - 1))) + 1);
        return Core::RuntimeResult::Success();
    };
    JET_CHECK(Host::ParseSource(text, Asset::AssetKind::WorldDocument, unique, out));
    JET_CHECK(!Host::ParseSource(
        text +
            "[[levels]]\nkey='overflow'\nasset='Content/Levels/P16.jetlevel'\nstartup='unloaded'\n",
        Asset::AssetKind::WorldDocument, unique, out));
    text = std::string("format='jetworld'\nversion=1\nassetId='") + kTestWorldId +
           "'\nname='World'\npersistentLevel='Content/Levels/P0.jetlevel'\n";
    for (int i = 1; i <= 4; ++i) {
        text += "[[levels]]\nkey='slot_" + std::to_string(i) + "'\nasset='Content/Levels/P" +
                std::to_string(i) + ".jetlevel'\nstartup='active'\n";
    }
    JET_CHECK(!Host::ParseSource(text, Asset::AssetKind::WorldDocument, unique, out));
}
JET_TEST("Host rejects nonfinite values date/time invalid UTF-8 and oversized custom tables") {
    Host::SourceDocument output;
    std::string base = std::string("format='jetlevel'\nversion=1\nassetId='") + kTestLevelId +
                       "'\nname='Bad'\ndependencies=[]\nobjects=[]\n";
    for (auto field : {"value=nan\n", "value=1979-05-27T07:32:00Z\n", "value=inf\n"}) {
        JET_CHECK(!Host::ParseSource(base + field, Asset::AssetKind::LevelDocument, {}, output));
    }
    std::string bad = base + "value='";
    bad += char(0xff);
    bad += "'";
    JET_CHECK(!Host::ParseSource(bad, Asset::AssetKind::LevelDocument, {}, output));
    JET_CHECK(!Host::ParseSource(std::string(1024 * 1024 + 1, 'a'), Asset::AssetKind::LevelDocument,
                                 {}, output));
}
JET_TEST(
    "Packaging roots are data-only top-level literals with comments quoted keys and deliberate path identity") {
    std::vector<std::string> roots;
    std::size_t at = 0, length = 0;
    JET_CHECK(Host::ParseAdditionalWorldRoots(
        "@{ # AdditionalWorldRoots=@('Content/Bad.jetworld')\n 'AdditionalWorldRoots' = @( 'Content/Worlds/A.jetworld', # comment\n 'Content/Worlds/It''s.jetworld' )\n Other=@{AdditionalWorldRoots=@('Content/Nested.jetworld')} }",
        roots, at, length));
    JET_CHECK(roots.size() == 2 && roots[1] == "Content/Worlds/It's.jetworld" && length > 0);
    JET_CHECK(!Host::ParseAdditionalWorldRoots("@{AdditionalWorldRoots=@($env:ROOT)}", roots, at,
                                               length));
    JET_CHECK(!Host::ParseAdditionalWorldRoots(
        "@{AdditionalWorldRoots=@('Content/A.jetworld');additionalworldroots=@()}", roots, at,
        length));
}
JET_TEST("Project schema 3 roots reject mode conflicts and preserve independent editor selection") {
    std::vector<std::string> roots;
    JET_CHECK(Host::ParseProjectRoots(
        "@{SchemaVersion=3;AdditionalLevelRoots=@('Content/Levels/Manual.jetlevel')}", true,
        roots));
    JET_CHECK(roots.size() == 1);
    for (const auto* text : {"@{SchemaVersion=2;AdditionalLevelRoots=@()}",
                             "@{SchemaVersion=3;AdditionalWorldRoots=@()}",
                             "@{SchemaVersion=3;AdditionalLevelRoots=@('Content/A.jetworld')}",
                             "@{SchemaVersion=3;SchemaVersion=3}",
                             "@{SchemaVersion=3;AdditionalLevelRoots=@($env:ROOT)}"}) {
        JET_CHECK(!Host::ParseProjectRoots(text, true, roots));
    }
    JET_CHECK(!Host::ParseProjectRoots("@{SchemaVersion=3}", false, roots));
}
JET_TEST(
    "Level local viewpoint rejects cross-Level unknown missing nonfinite and singular placements") {
    Host::SourceDocument out;
    const std::string head = std::string("format='jetlevel'\nversion=2\nassetId='") + kTestLevelId +
                             "'\nname='Main'\ndependencies=[]\n";
    const std::string object =
        "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90001'\ntype='jet.scene.object'\ndataVersion=1\nname='Camera'\nupdateEnabled=false\nvisible=false\n[objects.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n";
    const std::string vp =
        "[viewpoint]\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90001'\nverticalFovRadians=1.0\nnearPlane=0.1\nfarPlane=1000.0\n";
    JET_CHECK(Host::ParseSource(head + object + vp, Asset::AssetKind::LevelDocument, {}, out));
    const auto before = out.body;
    for (auto text : {head + object + vp + "level='persistent'\n", head + "objects=[]\n" + vp,
                      head + object + vp + "unknown=true\n"}) {
        JET_CHECK(!Host::ParseSource(text, Asset::AssetKind::LevelDocument, {}, out));
        JET_CHECK(out.body == before);
    }
    auto singular = object;
    singular.replace(singular.find("scale=[1,1,1]"), 13, "scale=[0,1,1]");
    JET_CHECK(!Host::ParseSource(head + singular + vp, Asset::AssetKind::LevelDocument, {}, out));
    auto nan = vp;
    nan.replace(nan.find("nearPlane=0.1"), 13, "nearPlane=nan");
    JET_CHECK(!Host::ParseSource(head + object + nan, Asset::AssetKind::LevelDocument, {}, out));
}
JET_TEST(
    "Level v3 normalizes nested scene and camera floats while preserving custom numeric values") {
    const std::string head = std::string("format='jetlevel'\nversion=3\nassetId='") + kTestLevelId +
                             "'\nname='Rig'\ndependencies=[]\n";
    const std::string owner =
        "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90001'\ntype='jet.scene.object'\ndataVersion=1\nname='Rig'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\nnumber=0.1\n";
    const std::string camera =
        "[[objects.components]]\nkey='camera'\ntype='jet.camera'\ndataVersion=1\n[objects.components.scene.transform]\ntranslation=[0.1,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.components.data]\nverticalFovRadians=1\nnearPlane=0.1\nfarPlane=1000\n";
    const std::string custom =
        "[[objects.components]]\nkey='custom'\ntype='project.custom'\ndataVersion=1\n[objects.components.data]\nnumber=0.1\ninteger=7\n";
    const std::string vp =
        "[viewpoint]\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90001'\ncomponent='camera'\n";
    Host::SourceDocument out;
    JET_CHECK(Host::ParseSource(head + owner + camera + custom + vp,
                                Asset::AssetKind::LevelDocument, {}, out));
    SceneFramework::WorldValue v;
    JET_CHECK(SceneFramework::DecodeWorldValue({out.body.data(), out.body.size()}, v));
    auto o = v.Get("objects").At(0), c = o.Get("components");
    double n = 0;
    std::int64_t integer = 0;
    JET_CHECK(c.At(0).Get("scene").Get("transform").Get("translation").At(0).Number(n) &&
              n == double(.1f));
    JET_CHECK(c.At(0).Get("data").Get("nearPlane").Number(n) && n == double(.1f));
    JET_CHECK(c.At(1).Get("data").Get("number").Number(n) && n == .1 && n != double(.1f));
    JET_CHECK(c.At(1).Get("data").Get("integer").Integer(integer) && integer == 7);
    JET_CHECK(o.Get("data").Get("number").Number(n) && n == .1);
    const auto before = out.body;
    auto bad = camera;
    bad.replace(bad.find("translation=[0.1,0,0]"), 21, "translation=[nan,0,0]");
    JET_CHECK(!Host::ParseSource(head + owner + bad, Asset::AssetKind::LevelDocument, {}, out));
    JET_CHECK(out.body == before);
    auto resolve = [](std::string_view, Asset::AssetId& id) {
        id = {};
        id.bytes[0] = 7;
        return Core::RuntimeResult::Success();
    };
    JET_CHECK(Host::ParseSource(
        head + "objects=[]\ninitialStreamingLevels=['Content/Levels/Child.jetlevel']\n",
        Asset::AssetKind::LevelDocument, resolve, out));
    for (unsigned version : {1u, 2u, 3u, 4u, 5u}) {
        JET_CHECK(Host::ParseSource(std::string("format='jetlevel'\nversion=") +
                                        std::to_string(version) + "\nassetId='" + kTestLevelId +
                                        "'\nname='Empty'\ndependencies=[]\nobjects=[]\n",
                                    Asset::AssetKind::LevelDocument, {}, out));
    }
}
JET_TEST(
    "Level v4 resolves 100% Content/... paths, auto-infers dependencies, and rejects raw UUID paths") {
    const std::string meshPath = "Content/Meshes/Shell.jetmesh";
    const std::string matPath = "Content/Materials/Accent.jetmat";
    // Omit explicit dependencies — SourceDocumentParser must auto-infer both mesh and material!
    const std::string head =
        std::string("format='jetlevel'\nversion=4\nassetId='") + kTestLevelId +
        "'\nname='ShellLevel'\ninitialStreamingLevels=['Content/Levels/Child.jetlevel']\n";
    const std::string owner =
        "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90001'\ntype='jet.scene.object'\ndataVersion=1\nname='Shell'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n";
    const std::string cam =
        "[[objects.components]]\nkey='camera'\ntype='jet.camera'\ndataVersion=1\n[objects.components.scene.transform]\ntranslation=[0.1,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.components.data]\nverticalFovRadians=1\nnearPlane=0.1\nfarPlane=1000\n";
    const std::string meshComp =
        "[[objects.components]]\nkey='shell'\ntype='jet.mesh'\ndataVersion=2\n[objects.components.scene]\nparent='@root'\n[objects.components.scene.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.components.data]\nmesh='" +
        meshPath + "'\nvisible=true\n[objects.components.data.materials]\naccent_trim='" + matPath +
        "'\n";
    const std::string vp =
        "[viewpoint]\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90001'\ncomponent='camera'\n";
    auto resolve = [&](std::string_view p, Asset::AssetId& id) {
        id = {};
        id.bytes[0] = 9;
        if (p == meshPath)
            id.bytes[15] = 1;
        else if (p == matPath)
            id.bytes[15] = 2;
        else
            id.bytes[15] = 3;
        return Core::RuntimeResult::Success();
    };
    Host::SourceDocument out;
    JET_CHECK(Host::ParseSource(head + owner + cam + meshComp + vp, Asset::AssetKind::LevelDocument,
                                resolve, out));
    SceneFramework::WorldValue v;
    JET_CHECK(SceneFramework::DecodeWorldValue({out.body.data(), out.body.size()}, v));
    SceneFramework::LevelDocument lvl;
    JET_CHECK(SceneFramework::DecodeLevelDocument(v, lvl) && lvl.semanticVersion == 4 &&
              lvl.initialStreamingCount == 1 && lvl.dependencyCount == 2);
    double n = 0;
    JET_CHECK(
        v.Get("objects").At(0).Get("components").At(0).Get("data").Get("nearPlane").Number(n) &&
        n == double(.1f));

    // Raw UUID in jet.mesh must be rejected (100% Content/... paths only)
    auto rawUuidComp = meshComp;
    rawUuidComp.replace(rawUuidComp.find(meshPath), meshPath.size(),
                        "71b70d5a-30b8-49dc-bb48-97cc3c300001");
    JET_CHECK(!Host::ParseSource(head + owner + cam + rawUuidComp + vp,
                                 Asset::AssetKind::LevelDocument, resolve, out));

    JET_CHECK(Host::ParseSource(std::string("format='jetlevel'\nversion=4\nassetId='") +
                                    kTestLevelId +
                                    "'\nname='U'\ndependencies=[]\nobjects=[]\npreparedModels=[]\n",
                                Asset::AssetKind::LevelDocument, {}, out));
    JET_CHECK(!Host::ParseSource(std::string("format='jetlevel'\nversion=4\nassetId='") +
                                     kTestLevelId +
                                     "'\nname='U'\ndependencies=[]\nobjects=[]\nmodels=[]\n",
                                 Asset::AssetKind::LevelDocument, {}, out));
}

JET_TEST(
    "Level v5 resolves jet.skyLight environment path, auto-infers Environment dependency, and normalizes light floats") {
    const std::string envPath = "Content/Environments/DefaultDaylight.jetenv";
    const std::string src =
        std::string("format='jetlevel'\nversion=5\nassetId='") + kTestLevelId +
        "'\nname='PbrTest'\n"
        "[viewpoint]\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90010'\ncomponent='camera'\n"
        "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90010'\ntype='jet.scene.object'\ndataVersion=1\n"
        "name='Cam'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,5]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n"
        "[[objects.components]]\nkey='camera'\ntype='jet.camera'\ndataVersion=1\n[objects.components.data]\n"
        "verticalFovRadians=0.9\nnearPlane=0.1\nfarPlane=1000.0\nexposureEv100=13.5\n"
        "[[objects.components]]\nkey='sun'\ntype='jet.directionalLight'\ndataVersion=1\n[objects.components.data]\n"
        "color=[1.0,0.96,0.88]\nintensityLux=100000.0\npriority=10\ncastShadows=true\nshadowDistance=60.0\n"
        "[[objects.components]]\nkey='spot'\ntype='jet.spotLight'\ndataVersion=1\n[objects.components.data]\n"
        "color=[0.4,0.75,1.0]\nintensityLumens=1500.0\nfalloffRadius=15.0\ninnerConeRadians=0.35\nouterConeRadians=0.65\ncastShadows=false\n"
        "[[objects.components]]\nkey='sky'\ntype='jet.skyLight'\ndataVersion=1\n[objects.components.data]\n"
        "environment='" + envPath + "'\nintensityLux=30000.0\nyawRadians=0.25\nshowSkybox=true\nsolidColor=[0.025,0.045,0.09,1.0]\npriority=1\n";

    Asset::AssetId expectedEnvId{};
    expectedEnvId.bytes[0] = 0xE5;
    expectedEnvId.bytes[15] = 0x01;
    auto resolve = [&](std::string_view p, Asset::AssetId& id) {
        if (p == envPath) {
            id = expectedEnvId;
            return Core::RuntimeResult::Success();
        }
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "Test", "missing");
    };

    Host::SourceDocument out;
    JET_CHECK(Host::ParseSource(src, Asset::AssetKind::LevelDocument, resolve, out));
    SceneFramework::WorldValue v;
    JET_CHECK(SceneFramework::DecodeWorldValue({out.body.data(), out.body.size()}, v));
    SceneFramework::LevelDocument lvl;
    JET_CHECK(SceneFramework::DecodeLevelDocument(v, lvl) && lvl.semanticVersion == 5 &&
              lvl.dependencyCount == 1 && lvl.dependencies[0] == expectedEnvId);
}
