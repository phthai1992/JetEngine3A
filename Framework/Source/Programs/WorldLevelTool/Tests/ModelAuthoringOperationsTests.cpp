#include "AuthoringOperations.h"
#include "SourceDocumentParser.h"
#include "WorldLevelCooker.h"
#include "CookedPayload.h"
#include "HostFilePath.h"
#include "JetMaterialFormat.h"
#include "JetMeshCodec.h"
#include "TestFramework.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace JetEngine;
namespace Host = SceneFramework::Host;
namespace HAF = JetEngine::HostAssetFormat;
namespace fs = std::filesystem;

namespace {

std::string MakeTempName(const char* prefix) {
    return std::string(prefix) +
           std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
}

struct TempDirGuard {
    fs::path root;
    ~TempDirGuard() {
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(root, ec);
             it != fs::recursive_directory_iterator(); ++it) {
            fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ec);
        }
        fs::remove_all(root, ec);
    }
};

void WriteTestMat(const fs::path& root, const std::string& relPath, const std::string& uuidStr) {
    HAF::JetMaterialDesc mat{};
    JET_CHECK(SceneFramework::CanonicalId(uuidStr, mat.assetId));
    mat.masterMaterial = HAF::JetMasterMaterial::Unlit;
    std::string tomlText;
    JET_CHECK(HAF::SerializeJetMaterialToml(mat, tomlText));
    JET_CHECK(Host::WriteChanged(root / relPath, tomlText));
}

void WriteTestMesh(const fs::path& root, const std::string& relPath, const std::string& uuidStr,
                   const std::string& slotKey, const std::string& matPath) {
    HAF::JetMeshData mesh{};
    JET_CHECK(SceneFramework::CanonicalId(uuidStr, mesh.assetId));
    mesh.boundsMin = {0.0f, 0.0f, 0.0f};
    mesh.boundsMax = {1.0f, 1.0f, 0.0f};
    mesh.indexStride = 2;
    mesh.slots = {{slotKey, matPath}};
    mesh.sections = {{0, 3, 0, 0}};
    mesh.vertices = {
        {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
        {{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
        {{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
    };
    mesh.indices = {0, 1, 2};
    std::vector<std::uint8_t> bytes;
    JET_CHECK(HAF::EncodeJetMesh(mesh, bytes));
    JET_CHECK(Host::WriteChanged(
        root / relPath,
        std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size())));
}

} // namespace

JET_TEST(
    "T076 Model documents preserve Move embedded AssetId and Content refs, Duplicate gets fresh ID, Canonicalize preserves mtime") {
    TempDirGuard guard{fs::temp_directory_path() / MakeTempName("jet-t076-basic-")};
    const fs::path& root = guard.root;
    fs::create_directories(root);

    const std::string matLegacy = "Content/Materials/M_Legacy.jetmat";
    const std::string matAlt = "Content/Materials/M_Alt.jetmat";
    const std::string meshLegacy = "Content/Meshes/Porch.jetmesh";
    const std::string meshSectioned = "Content/Meshes/Shell.jetmesh";
    WriteTestMat(root, matLegacy, "71b70d5a-30b8-49dc-bb48-97cc3c300003");
    WriteTestMat(root, matAlt, "71b70d5a-30b8-49dc-bb48-97cc3c310003");
    WriteTestMesh(root, meshLegacy, "71b70d5a-30b8-49dc-bb48-97cc3c300001", "body", matLegacy);
    WriteTestMesh(root, meshSectioned, "71b70d5a-30b8-49dc-bb48-97cc3c330001", "rim", matAlt);

    JET_CHECK(Host::NewModel(root, "Content/Models/House.jetmodel", "House"));
    Asset::AssetId origId{};
    JET_CHECK(Host::ReadIdentity(root, "Content/Models/House.jetmodel",
                                 Asset::AssetKind::ModelDocument, origId));

    const std::string modelText =
        "format = 'jetmodel'\n"
        "version = 1\n"
        "assetId = '" +
        Asset::ToString(origId) +
        "'\n"
        "name = 'House'\n"
        "[[nodes]]\nkey = 'pivot'\nkind = 'scene'\nparent = '@root'\n"
        "[nodes.transform]\ntranslation = [0.0, 0.0, 0.0]\nrotation = [0.0, 0.0, 0.0, 1.0]\nscale = [1.0, 1.0, 1.0]\n"
        "[[nodes]]\nkey = 'porch'\nkind = 'mesh'\nparent = 'pivot'\nvisible = true\n"
        "mesh = '" +
        meshLegacy + "'\nmaterial = '" + matLegacy +
        "'\n"
        "[nodes.transform]\ntranslation = [1.0, 0.0, 0.0]\nrotation = [0.0, 0.0, 0.0, 1.0]\nscale = [1.0, 1.0, 1.0]\n"
        "[[nodes]]\nkey = 'shell'\nkind = 'mesh'\nparent = 'pivot'\nvisible = true\n"
        "mesh = '" +
        meshSectioned +
        "'\n"
        "[nodes.materials]\nrim = '" +
        matAlt +
        "'\n"
        "[nodes.transform]\ntranslation = [0.0, 0.0, 0.0]\nrotation = [0.0, 0.0, 0.0, 1.0]\nscale = [1.0, 1.0, 1.0]\n";
    JET_CHECK(Host::WriteChanged(root / "Content/Models/House.jetmodel", modelText));
    JET_CHECK(Host::Canonicalize(root, "Content/Models/House.jetmodel"));
    const auto stampBefore = fs::last_write_time(root / "Content/Models/House.jetmodel");
    JET_CHECK(Host::Canonicalize(root, "Content/Models/House.jetmodel"));
    JET_CHECK(fs::last_write_time(root / "Content/Models/House.jetmodel") == stampBefore);

    // Duplicate produces a distinct AssetId while preserving every Content/... mesh/material reference.
    JET_CHECK(Host::Duplicate(root, "Content/Models/House.jetmodel",
                              "Content/Models/HouseCopy.jetmodel"));
    Asset::AssetId dupId{};
    JET_CHECK(Host::ReadIdentity(root, "Content/Models/HouseCopy.jetmodel",
                                 Asset::AssetKind::ModelDocument, dupId));
    JET_CHECK(dupId.IsValid() && dupId != origId);
    std::string dupText;
    JET_CHECK(Host::ReadText(root / "Content/Models/HouseCopy.jetmodel", dupText));
    JET_CHECK(dupText.find(meshLegacy) != std::string::npos);
    JET_CHECK(dupText.find(matLegacy) != std::string::npos);
    JET_CHECK(dupText.find(matAlt) != std::string::npos);
    JET_CHECK(dupText.find(meshSectioned) != std::string::npos);

    // Referencer Level v4 referencing House in both preparedModels and [[objects]] model.asset.
    JET_CHECK(Host::NewLevel(root, "Content/Levels/Main.jetlevel", "Main", 4));
    Asset::AssetId mainId{};
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/Main.jetlevel",
                                 Asset::AssetKind::LevelDocument, mainId));
    const std::string levelText =
        "format = 'jetlevel'\nversion = 4\nassetId = '" + Asset::ToString(mainId) +
        "'\nname = 'Main'\n"
        "dependencies = ['" +
        meshLegacy + "', '" + matLegacy + "', '" + matAlt + "', '" + meshSectioned +
        "']\n"
        "preparedModels = ['Content/Models/House.jetmodel']\n"
        "runtimeMaterials = ['" +
        matAlt +
        "']\n"
        "[[objects]]\nid = '71b70d5a-30b8-49dc-bb48-97cc3c329001'\ntype = 'jet.scene.object'\ndataVersion = 1\n"
        "name = 'HouseA'\nupdateEnabled = false\nvisible = true\n"
        "[objects.transform]\ntranslation = [0.0, 0.0, 0.0]\nrotation = [0.0, 0.0, 0.0, 1.0]\nscale = [1.0, 1.0, 1.0]\n"
        "[objects.data]\n"
        "[objects.model]\nasset = 'Content/Models/House.jetmodel'\n";
    JET_CHECK(Host::WriteChanged(root / "Content/Levels/Main.jetlevel", levelText));
    JET_CHECK(Host::WriteChanged(root / "Config/DefaultEngine.ini",
                                 "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\n"));
    JET_CHECK(
        Host::WriteChanged(root / "Project.psd1", "@{SchemaVersion=3;AdditionalLevelRoots=@()}"));
    JET_CHECK(Host::ValidateProject(root));

    // Move updates all referencers while keeping AssetId and Content refs intact.
    JET_CHECK(Host::Move(root, "Content/Models/House.jetmodel",
                         "Content/Models/Prefabs/TownHouse.jetmodel"));
    Asset::AssetId movedId{};
    JET_CHECK(Host::ReadIdentity(root, "Content/Models/Prefabs/TownHouse.jetmodel",
                                 Asset::AssetKind::ModelDocument, movedId));
    JET_CHECK(movedId == origId);
    JET_CHECK(!fs::exists(root / "Content/Models/House.jetmodel"));

    std::string updatedLevel, updatedModel;
    JET_CHECK(Host::ReadText(root / "Content/Levels/Main.jetlevel", updatedLevel));
    JET_CHECK(Host::ReadText(root / "Content/Models/Prefabs/TownHouse.jetmodel", updatedModel));
    JET_CHECK(updatedLevel.find("Content/Models/Prefabs/TownHouse.jetmodel") != std::string::npos);
    JET_CHECK(updatedLevel.find("Content/Models/House.jetmodel") == std::string::npos);
    JET_CHECK(updatedModel.find(meshLegacy) != std::string::npos);
    JET_CHECK(updatedModel.find(matLegacy) != std::string::npos);
    JET_CHECK(updatedModel.find(matAlt) != std::string::npos);
    JET_CHECK(Host::ValidateProject(root));
}

JET_TEST(
    "T076 Model authoring rejects path, case, symlink, stray .meta, and corrupt-source conflicts before mutating inputs") {
    TempDirGuard guard{fs::temp_directory_path() / MakeTempName("jet-t076-conflicts-")};
    const fs::path& root = guard.root;
    fs::create_directories(root);

    JET_CHECK(Host::NewLevel(root, "Content/Levels/Main.jetlevel", "Main", 4));
    JET_CHECK(Host::NewModel(root, "Content/Models/Alpha.jetmodel", "Alpha"));
    JET_CHECK(Host::WriteChanged(root / "Config/DefaultEngine.ini",
                                 "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\n"));
    JET_CHECK(
        Host::WriteChanged(root / "Project.psd1", "@{SchemaVersion=3;AdditionalLevelRoots=@()}"));
    JET_CHECK(Host::ValidateProject(root));

    // Case-folding conflict: moving/duplicating to different case must fail and preserve original file.
    JET_CHECK(!Host::Move(root, "Content/Models/Alpha.jetmodel", "Content/Models/alpha.jetmodel"));
    JET_CHECK(
        !Host::Duplicate(root, "Content/Models/Alpha.jetmodel", "Content/Models/alpha.jetmodel"));
    JET_CHECK(fs::exists(root / "Content/Models/Alpha.jetmodel"));

    // Cross-kind Move/Duplicate & escape paths reject cleanly.
    JET_CHECK(!Host::Move(root, "Content/Models/Alpha.jetmodel", "Content/Models/Beta.jetlevel"));
    JET_CHECK(
        !Host::Duplicate(root, "Content/Models/Alpha.jetmodel", "Content/Models/Beta.jetlevel"));
    JET_CHECK(!Host::Move(root, "Content/Models/Alpha.jetmodel", "../Escape.jetmodel"));
    JET_CHECK(!Host::NewModel(root, "Levels/OutsideContent.jetmodel", "Bad"));

    // Corrupt body blocks Canonicalize/Duplicate/Move without touching files.
    JET_CHECK(Host::NewModel(root, "Content/Models/Broken.jetmodel", "Broken"));
    const std::string corrupt =
        "format='jetmodel'\nversion=1\nassetId='71b70d5a-30b8-49dc-bb48-97cc3c329088'\nname='Broken'\n[[nodes]]\nkey='pivot'\nkind='scene'\nparent='@root'\n";
    JET_CHECK(Host::WriteChanged(root / "Content/Models/Broken.jetmodel", corrupt));
    JET_CHECK(!Host::Canonicalize(root, "Content/Models/Broken.jetmodel"));
    JET_CHECK(!Host::Duplicate(root, "Content/Models/Broken.jetmodel",
                               "Content/Models/BrokenCopy.jetmodel"));
    JET_CHECK(
        !Host::Move(root, "Content/Models/Broken.jetmodel", "Content/Models/BrokenMoved.jetmodel"));
    JET_CHECK(!fs::exists(root / "Content/Models/BrokenCopy.jetmodel"));
    JET_CHECK(!fs::exists(root / "Content/Models/BrokenMoved.jetmodel"));

    fs::remove(root / "Content/Models/Broken.jetmodel");
    JET_CHECK(Host::ValidateProject(root));

    // Stray .meta file fails ValidateProject.
    JET_CHECK(Host::WriteChanged(
        root / "Content/Models/Orphan.jetmodel.meta",
        "format='jetasset'\nversion=1\nassetId='71b70d5a-30b8-49dc-bb48-97cc3c329099'\nkind='model'\n"));
    JET_CHECK(!Host::ValidateProject(root));
    fs::remove(root / "Content/Models/Orphan.jetmodel.meta");

    // Symlink / junction check
    fs::create_directories(root / "OutsideTarget");
    std::error_code ec;
    fs::create_directory_symlink(root / "OutsideTarget", root / "Content/Models/LinkedDir", ec);
    if (!ec) {
        JET_CHECK(!Host::ValidateProject(root));
        JET_CHECK(!Host::Canonicalize(root, "Content/Models/LinkedDir/Alpha.jetmodel"));
        fs::remove(root / "Content/Models/LinkedDir", ec);
    }
}

JET_TEST(
    "T076 Mid-Move failure rolls back model rename and v3 migration rejects models and Level-v4 cleanly") {
    TempDirGuard guard{fs::temp_directory_path() / MakeTempName("jet-t076-guard-")};
    const fs::path& root = guard.root;
    fs::create_directories(root);

    JET_CHECK(Host::NewModel(root, "Content/Models/Prop.jetmodel", "Prop"));
    JET_CHECK(Host::NewLevel(root, "Content/Levels/Old.jetlevel", "Old", 2));
    JET_CHECK(Host::NewLevel(root, "Content/Levels/V4.jetlevel", "V4", 4));
    Asset::AssetId v4Id{};
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/V4.jetlevel",
                                 Asset::AssetKind::LevelDocument, v4Id));
    const std::string v4Body = "format = 'jetlevel'\nversion = 4\nassetId = '" +
                               Asset::ToString(v4Id) +
                               "'\nname = 'V4'\ndependencies = []\n"
                               "preparedModels = ['Content/Models/Prop.jetmodel']\nobjects = []\n";
    JET_CHECK(Host::WriteChanged(root / "Content/Levels/V4.jetlevel", v4Body));
    JET_CHECK(Host::WriteChanged(root / "Config/DefaultEngine.ini",
                                 "[Levels]\nGameDefaultLevel=Content/Levels/V4.jetlevel\n"));
    JET_CHECK(Host::WriteChanged(
        root / "Project.psd1",
        "@{SchemaVersion=3;AdditionalLevelRoots=@('Content/Levels/Old.jetlevel')}"));

    std::string v3Plan;
    JET_CHECK(Host::PlanComponentMigration(root, "Content/Levels/Old.jetlevel", v3Plan));
    JET_CHECK(!v3Plan.empty());
    std::string rejectedPlan = "untouched";
    JET_CHECK(!Host::PlanComponentMigration(root, "Content/Levels/V4.jetlevel", rejectedPlan));
    JET_CHECK(rejectedPlan == "untouched");
    JET_CHECK(!Host::PlanComponentMigration(root, "Content/Models/Prop.jetmodel", rejectedPlan));
    JET_CHECK(rejectedPlan == "untouched");

    std::error_code ec;
    fs::permissions(root / "Content/Levels/V4.jetlevel",
                    fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                    fs::perm_options::remove, ec);
    const bool roApplied = !ec && ((fs::status(root / "Content/Levels/V4.jetlevel").permissions() &
                                    fs::perms::owner_write) == fs::perms::none);
    if (roApplied) {
        Asset::AssetId idBefore{};
        JET_CHECK(Host::ReadIdentity(root, "Content/Models/Prop.jetmodel",
                                     Asset::AssetKind::ModelDocument, idBefore));
        JET_CHECK(
            !Host::Move(root, "Content/Models/Prop.jetmodel", "Content/Models/PropMoved.jetmodel"));
        JET_CHECK(fs::exists(root / "Content/Models/Prop.jetmodel"));
        JET_CHECK(!fs::exists(root / "Content/Models/PropMoved.jetmodel"));
        Asset::AssetId idAfter{};
        JET_CHECK(Host::ReadIdentity(root, "Content/Models/Prop.jetmodel",
                                     Asset::AssetKind::ModelDocument, idAfter));
        JET_CHECK(idBefore == idAfter);
        std::string v4After;
        JET_CHECK(Host::ReadText(root / "Content/Levels/V4.jetlevel", v4After));
        JET_CHECK(v4After.find("Content/Models/Prop.jetmodel") != std::string::npos);
        fs::permissions(root / "Content/Levels/V4.jetlevel", fs::perms::owner_write,
                        fs::perm_options::add, ec);
    }
}

JET_TEST(
    "T079 Move rewrites OptInModelLevelRoots in Project.psd1 and rejects nested symlink prefix") {
    TempDirGuard guard{fs::temp_directory_path() / MakeTempName("jet-t079-roots-")};
    const fs::path& root = guard.root;
    fs::create_directories(root);

    JET_CHECK(Host::NewModel(root, "Content/Models/Prop.jetmodel", "Prop"));
    JET_CHECK(Host::NewLevel(root, "Content/Levels/Main.jetlevel", "Main", 4));
    JET_CHECK(Host::NewLevel(root, "Content/Levels/MeshModelEntry.jetlevel", "MeshModelEntry", 4));
    Asset::AssetId entryId{};
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/MeshModelEntry.jetlevel",
                                 Asset::AssetKind::LevelDocument, entryId));
    const std::string entryBody =
        "format = 'jetlevel'\nversion = 4\nassetId = '" + Asset::ToString(entryId) +
        "'\nname = 'MeshModelEntry'\ndependencies = []\n"
        "preparedModels = ['Content/Models/Prop.jetmodel']\nobjects = []\n";
    JET_CHECK(Host::WriteChanged(root / "Content/Levels/MeshModelEntry.jetlevel", entryBody));
    JET_CHECK(Host::WriteChanged(root / "Config/DefaultEngine.ini",
                                 "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\n"));
    JET_CHECK(Host::WriteChanged(
        root / "Project.psd1",
        "@{\nSchemaVersion=3\nAdditionalLevelRoots=@()\nOptInSectionedLevelRoots=@('Content/Levels/Main.jetlevel')\nOptInModelLevelRoots=@('Content/Levels/MeshModelEntry.jetlevel')\n}\n"));

    Asset::AssetId idBefore{};
    JET_CHECK(!Host::ReadIdentity(root, "Content/Models/MeshModelEntry.jetlevel",
                                  Asset::AssetKind::LevelDocument, idBefore));
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/MeshModelEntry.jetlevel",
                                 Asset::AssetKind::LevelDocument, idBefore));
    JET_CHECK(Host::Move(root, "Content/Levels/MeshModelEntry.jetlevel",
                         "Content/Levels/MeshModelRenamed.jetlevel"));
    Asset::AssetId idAfter{};
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/MeshModelRenamed.jetlevel",
                                 Asset::AssetKind::LevelDocument, idAfter));
    JET_CHECK(idBefore == idAfter);

    std::string psd1After;
    JET_CHECK(Host::ReadText(root / "Project.psd1", psd1After));
    JET_CHECK(psd1After.find("Content/Levels/MeshModelRenamed.jetlevel") != std::string::npos);
    JET_CHECK(psd1After.find("Content/Levels/MeshModelEntry.jetlevel") == std::string::npos);
    JET_CHECK(Host::ValidateProject(root));

    fs::create_directories(root / "OutsideNested");
    fs::create_directories(root / "Content/Models/Sub");
    std::error_code ec;
    fs::create_directory_symlink(root / "OutsideNested", root / "Content/Models/Sub/Link", ec);
    if (!ec) {
        JET_CHECK(!Host::Canonicalize(root, "Content/Models/Sub/Link/Nested.jetmodel"));
        JET_CHECK(!Host::ValidateProject(root));
        fs::remove(root / "Content/Models/Sub/Link", ec);
    }
}
