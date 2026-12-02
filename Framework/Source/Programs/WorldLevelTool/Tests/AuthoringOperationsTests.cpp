#include <toml++/toml.hpp>
#include <sstream>
#include "AuthoringOperations.h"
#include "TestFramework.h"
#include <chrono>
#include "HostJson.h"
#include "CookedPayload.h"
#include "JetEnvCodec.h"
#include "JetMaterialFormat.h"
#include "JetMeshCodec.h"
#include "MeshSections.h"
#include "WorldLevelCooker.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
using namespace JetEngine;
namespace Host = SceneFramework::Host;
namespace HAF = JetEngine::HostAssetFormat;

namespace {
void WriteDummyMat(const std::filesystem::path& root, const std::string& relPath,
                   const std::string& uuidStr, const std::string& baseTexPath = "") {
    HAF::JetMaterialDesc mat{};
    JET_CHECK(SceneFramework::CanonicalId(uuidStr, mat.assetId));
    mat.masterMaterial = HAF::JetMasterMaterial::Unlit;
    mat.textures.baseColorMap = baseTexPath;
    std::string tomlText;
    JET_CHECK(HAF::SerializeJetMaterialToml(mat, tomlText));
    JET_CHECK(Host::WriteChanged(root / relPath, tomlText));
}
void WriteDummyMesh(const std::filesystem::path& root, const std::string& relPath,
                    const std::string& uuidStr, const std::string& slotKey,
                    const std::string& matPath) {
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
    "Authoring documents preserve save and move embedded assetId, duplicate with new identity, and create zero .meta") {
    auto root = std::filesystem::temp_directory_path() /
                ("jet-author-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{root};
    JET_CHECK(Host::NewLevel(root, "Content/Levels/A.jetlevel", "A"));
    JET_CHECK(!std::filesystem::exists(root / "Content/Levels/A.jetlevel.meta"));
    Asset::AssetId before;
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/A.jetlevel", Asset::AssetKind::LevelDocument,
                                 before));
    auto stamp = std::filesystem::last_write_time(root / "Content/Levels/A.jetlevel");
    JET_CHECK(Host::Canonicalize(root, "Content/Levels/A.jetlevel"));
    JET_CHECK(stamp == std::filesystem::last_write_time(root / "Content/Levels/A.jetlevel"));
    JET_CHECK(!Host::NewLevel(root, "Content/Levels/A.jetlevel", "Overwrite"));
    JET_CHECK(Host::Duplicate(root, "Content/Levels/A.jetlevel", "Content/Levels/B.jetlevel"));
    JET_CHECK(!std::filesystem::exists(root / "Content/Levels/B.jetlevel.meta"));
    Asset::AssetId duplicate;
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/B.jetlevel", Asset::AssetKind::LevelDocument,
                                 duplicate));
    JET_CHECK(duplicate != before);
    JET_CHECK(Host::Move(root, "Content/Levels/A.jetlevel", "Content/Levels/Moved.jetlevel"));
    Asset::AssetId moved;
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/Moved.jetlevel",
                                 Asset::AssetKind::LevelDocument, moved));
    JET_CHECK(moved == before);
    // Stray .meta file must be rejected by ScanSources/ValidateProject
    JET_CHECK(Host::WriteChanged(root / "Content/Levels/Moved.jetlevel.meta",
                                 "format='jetasset'\nversion=1\nassetId='" +
                                     Asset::ToString(moved) + "'\nkind='level'\n"));
    std::vector<Host::SourceEntry> entries;
    JET_CHECK(!Host::ScanSources(root, entries));
}

JET_TEST(
    "Standalone starter moves update Level startup selections without changing embedded identity") {
    auto root =
        std::filesystem::temp_directory_path() /
        ("jet-move-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{root};
    WriteDummyMat(root, "Content/Materials/M_Default.jetmat",
                  "71b70d5a-30b8-49dc-bb48-97cc3c300003");
    WriteDummyMesh(root, "Content/Meshes/Starter.jetmesh", "71b70d5a-30b8-49dc-bb48-97cc3c300001",
                   "body", "Content/Materials/M_Default.jetmat");
    JET_CHECK(Host::CreateStarter(root, "Content/Meshes/Starter.jetmesh",
                                  "Content/Materials/M_Default.jetmat"));
    JET_CHECK(!Host::CreateStarter(root, "Content/Meshes/Starter.jetmesh",
                                   "Content/Materials/M_Default.jetmat"));
    JET_CHECK(Host::ValidateProject(root));
    Asset::AssetId before;
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/Main.jetlevel",
                                 Asset::AssetKind::LevelDocument, before));
    JET_CHECK(
        Host::Move(root, "Content/Levels/Main.jetlevel", "Content/Levels/Persistent.jetlevel"));
    JET_CHECK(Host::ValidateProject(root));
    Asset::AssetId after;
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/Persistent.jetlevel",
                                 Asset::AssetKind::LevelDocument, after));
    JET_CHECK(before == after);
    JET_CHECK(!std::filesystem::exists(root / "Content/Worlds"));
    std::string text;
    JET_CHECK(Host::ReadText(root / "Config/DefaultEngine.ini", text));
    Host::StartupConfig startup;
    JET_CHECK(Host::ParseStartupConfig(text, startup));
    JET_CHECK(startup.levelRoot &&
              startup.gameDefaultLevel == "Content/Levels/Persistent.jetlevel" &&
              startup.editorStartupLevel == startup.gameDefaultLevel);
}

JET_TEST(
    "Level moves update v2 initial references INI and literal package roots preserving identities and reject cycles") {
    auto root = std::filesystem::temp_directory_path() /
                ("jet-level-move-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{root};
    JET_CHECK(Host::NewLevel(root, "Content/Levels/A.jetlevel", "A"));
    JET_CHECK(Host::NewLevel(root, "Content/Levels/Main.jetlevel", "Main"));
    Asset::AssetId mainId{}, aId{};
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/Main.jetlevel",
                                 Asset::AssetKind::LevelDocument, mainId));
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/A.jetlevel", Asset::AssetKind::LevelDocument,
                                 aId));
    const std::string main =
        "format='jetlevel'\nversion=2\nassetId='" + Asset::ToString(mainId) +
        "'\nname='Main'\ndependencies=[]\nobjects=[]\ninitialStreamingLevels=['Content/Levels/A.jetlevel']\n";
    JET_CHECK(Host::WriteChanged(root / "Content/Levels/Main.jetlevel", main));
    JET_CHECK(Host::WriteChanged(
        root / "Config/DefaultEngine.ini",
        "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\nEditorStartupLevel=Content/Levels/A.jetlevel\n"));
    JET_CHECK(Host::WriteChanged(
        root / "Project.psd1",
        "@{SchemaVersion=3;AdditionalLevelRoots=@('Content/Levels/A.jetlevel')}"));
    JET_CHECK(Host::ValidateProject(root));
    JET_CHECK(Host::Move(root, "Content/Levels/A.jetlevel", "Content/Levels/Moved.jetlevel"));
    JET_CHECK(Host::ValidateProject(root));
    Asset::AssetId moved;
    JET_CHECK(Host::ReadIdentity(root, "Content/Levels/Moved.jetlevel",
                                 Asset::AssetKind::LevelDocument, moved));
    JET_CHECK(aId == moved);
    std::string text;
    JET_CHECK(Host::ReadText(root / "Content/Levels/Main.jetlevel", text));
    JET_CHECK(text.find("Content/Levels/Moved.jetlevel") != std::string::npos);
    JET_CHECK(Host::WriteChanged(
        root / "Content/Levels/Moved.jetlevel",
        "format='jetlevel'\nversion=2\nassetId='" + Asset::ToString(aId) +
            "'\nname='A'\ndependencies=[]\nobjects=[]\ninitialStreamingLevels=['Content/Levels/Main.jetlevel']\n"));
    JET_CHECK(!Host::ValidateProject(root));
}

JET_TEST("Legacy World moves still update World roots and old startup keys with embedded assetId") {
    auto root = std::filesystem::temp_directory_path() /
                ("jet-world-move-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{root};
    JET_CHECK(Host::NewLevel(root, "Content/Levels/A.jetlevel", "A"));
    JET_CHECK(Host::WriteChanged(
        root / "Content/Worlds/A.jetworld",
        "format='jetworld'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90001'\nname='A'\npersistentLevel='Content/Levels/A.jetlevel'\n"));
    JET_CHECK(Host::WriteChanged(root / "Config/DefaultEngine.ini",
                                 "[Worlds]\nGameDefaultWorld=Content/Worlds/A.jetworld\n"));
    JET_CHECK(Host::WriteChanged(
        root / "Project.psd1",
        "@{SchemaVersion=2;AdditionalWorldRoots=@('Content/Worlds/A.jetworld')}"));
    JET_CHECK(Host::ValidateProject(root));
    JET_CHECK(Host::Move(root, "Content/Worlds/A.jetworld", "Content/Worlds/Moved.jetworld"));
    JET_CHECK(Host::Move(root, "Content/Levels/A.jetlevel", "Content/Levels/Moved.jetlevel"));
    JET_CHECK(Host::ValidateProject(root));
}

JET_TEST("Standalone starter rejects old project root metadata before writing any new source") {
    auto root = std::filesystem::temp_directory_path() /
                ("jet-starter-mode-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{root};
    WriteDummyMat(root, "Content/Materials/M.jetmat", "71b70d5a-30b8-49dc-bb48-97cc3c300003");
    WriteDummyMesh(root, "Content/Meshes/S.jetmesh", "71b70d5a-30b8-49dc-bb48-97cc3c300001", "body",
                   "Content/Materials/M.jetmat");
    JET_CHECK(
        Host::WriteChanged(root / "Project.psd1", "@{SchemaVersion=2;AdditionalWorldRoots=@()}"));
    JET_CHECK(!Host::CreateStarter(root, "Content/Meshes/S.jetmesh", "Content/Materials/M.jetmat"));
    JET_CHECK(!std::filesystem::exists(root / "Content/Levels") &&
              !std::filesystem::exists(root / "Config"));
    JET_CHECK(
        Host::WriteChanged(root / "Project.psd1", "@{SchemaVersion=3;AdditionalLevelRoots=@()}"));
    JET_CHECK(Host::CreateStarter(root, "Content/Meshes/S.jetmesh", "Content/Materials/M.jetmat"));
    JET_CHECK(Host::ValidateProject(root));
}

namespace {
namespace J = SceneFramework::Host::JsonDetail;
std::string Digest(std::string_view text) {
    return Asset::ToString(
        Asset::ComputeSha256({reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}));
}
J::Json Json(std::string_view text) {
    J::JsonReader reader{text};
    reader.stringLimit = 1024 * 1024;
    auto value = reader.Read();
    reader.Space();
    JET_CHECK(reader.at == text.size());
    return value;
}
struct MigrationFixture {
    std::filesystem::path root =
        std::filesystem::temp_directory_path() /
        ("jet-migration-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::vector<Host::MigrationMapping> mapping{
        {"Content/Worlds/Default.jetworld", "Content/Levels/DefaultEntry.jetlevel"},
        {"Content/Worlds/Alternate.jetworld", "Content/Levels/AlternateEntry.jetlevel"}};
    MigrationFixture() {
        std::filesystem::create_directories(root);
        JET_CHECK(Host::NewLevel(root, "Content/Levels/Common.jetlevel", "Common"));
        JET_CHECK(Host::NewLevel(root, "Content/Levels/A.jetlevel", "A"));
        JET_CHECK(Host::NewLevel(root, "Content/Levels/B.jetlevel", "B"));
        for (unsigned i = 0; i < 2; ++i) {
            const auto path = mapping[i].source;
            Write(
                path,
                "format='jetworld'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b9000" +
                    std::to_string(i + 1) + "'\nname='" + std::string(i ? "Alternate" : "Default") +
                    "'\npersistentLevel='Content/Levels/Common.jetlevel'\n[[levels]]\nkey='a'\nasset='Content/Levels/A.jetlevel'\nstartup='" +
                    (i ? "unloaded" : "active") +
                    "'\n[[levels]]\nkey='b'\nasset='Content/Levels/B.jetlevel'\nstartup='" +
                    (i ? "active" : "unloaded") + "'\n");
        }
        Write(
            "Config/DefaultEngine.ini",
            "[Worlds]\nGameDefaultWorld=Content/Worlds/Default.jetworld\nEditorStartupWorld=Content/Worlds/Alternate.jetworld\n");
        Write(
            "Project.psd1",
            "@{SchemaVersion=2;Name='Fixture';AdditionalWorldRoots=@('Content/Worlds/Alternate.jetworld');Factory='kept'}");
    }
    ~MigrationFixture() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
    void Write(const std::string& path, const std::string& bytes) {
        JET_CHECK(Host::WriteChanged(root / path, bytes));
    }
    std::string Read(const std::string& path) const {
        std::string bytes;
        JET_CHECK(Host::ReadText(root / path, bytes));
        return bytes;
    }
    std::string Plan() {
        std::string out;
        JET_CHECK(Host::PlanMigration(root, mapping, true, out));
        return out;
    }
    std::string Receipt(const std::string& plan) {
        Write("Saved/checker.bin", "protocol-only checker");
        Write("Saved/package/manifest.json", "{}");
        Write("Saved/codec.cpp", "protocol-only codec");
        auto artifact = [&](const char* path) {
            return "{\"Path\":" + J::Q((root / path).generic_u8string()) +
                   ",\"Hash\":" + J::Q(Digest(Read(path))) + "}";
        };
        return "{\"SchemaVersion\":1,\"Status\":\"Passed\",\"CheckerExitCode\":0,\"ProjectRoot\":" +
               J::Q(root.generic_u8string()) + ",\"PlanHash\":" + J::Q(Digest(plan)) +
               ",\"Checker\":" + artifact("Saved/checker.bin") + ",\"Artifacts\":[" +
               artifact("Saved/package/manifest.json") + "],\"CodecSources\":[" +
               artifact("Saved/codec.cpp") + "]}";
    }
};
} // namespace

JET_TEST(
    "Migration structural plan preserves shared Common leaf identities and creates distinct entry identities without source writes") {
    MigrationFixture f;
    auto common = f.Read("Content/Levels/Common.jetlevel"), metadata = f.Read("Project.psd1");
    auto plan = f.Plan();
    auto parsed = Json(plan);
    const auto& mappings = parsed.At("Mappings");
    JET_CHECK(mappings.array.size() == 2 &&
              mappings.array[0].At("LevelId").String() != mappings.array[1].At("LevelId").String());
    JET_CHECK(f.Read("Content/Levels/Common.jetlevel") == common &&
              f.Read("Project.psd1") == metadata);
    JET_CHECK(!std::filesystem::exists(f.root / f.mapping[0].destination));
    auto incomplete = f.mapping;
    incomplete.pop_back();
    std::string ignored;
    JET_CHECK(!Host::PlanMigration(f.root, incomplete, true, ignored));
    f.Write("Content/Levels/DefaultEntry.jetlevel", "user file");
    JET_CHECK(!Host::PlanMigration(f.root, f.mapping, true, ignored));
    JET_CHECK(f.Read("Content/Levels/DefaultEntry.jetlevel") == "user file");
}

JET_TEST(
    "Migration apply rejects missing stale plan input checker codec receipt and existing destinations before authored writes") {
    MigrationFixture f;
    auto plan = f.Plan(), receipt = f.Receipt(plan);
    const auto journal = f.root / "Saved/migration/journal.json";
    JET_CHECK(!Host::ApplyMigration(f.root, plan, "{}", journal));
    auto stale = receipt;
    stale.replace(stale.find(Digest(plan)), 64, std::string(64, '0'));
    JET_CHECK(!Host::ApplyMigration(f.root, plan, stale, journal));
    f.Write("Saved/codec.cpp", "changed codec");
    JET_CHECK(!Host::ApplyMigration(f.root, plan, receipt, journal));
    receipt = f.Receipt(plan);
    f.Write("Saved/checker.bin", "changed checker");
    JET_CHECK(!Host::ApplyMigration(f.root, plan, receipt, journal));
    receipt = f.Receipt(plan);
    f.Write("Saved/package/manifest.json", "changed checked package");
    JET_CHECK(!Host::ApplyMigration(f.root, plan, receipt, journal));
    receipt = f.Receipt(plan);
    f.Write("Content/Levels/B.jetlevel", f.Read("Content/Levels/B.jetlevel") + "\n# user edit\n");
    JET_CHECK(!Host::ApplyMigration(f.root, plan, receipt, journal));
    JET_CHECK(!std::filesystem::exists(f.root / f.mapping[0].destination));
}

JET_TEST(
    "Migration interrupted resume completes the guarded plan while rollback preserves concurrent edits and never overwrites committed source") {
    MigrationFixture f;
    auto plan = f.Plan(), receipt = f.Receipt(plan), oldWorld = f.Read(f.mapping[0].source);
    auto journal = f.root / "Saved/migration/journal.json";
    JET_CHECK(!Host::ApplyMigration(f.root, plan, receipt, journal, 1));
    JET_CHECK(std::filesystem::exists(f.root / f.mapping[0].destination));
    JET_CHECK(Host::RecoverMigration(f.root, journal, false));
    JET_CHECK(Host::ValidateProject(f.root));
    JET_CHECK(f.Read(f.mapping[0].source) == oldWorld);
    JET_CHECK(!Host::RecoverMigration(f.root, journal, true));
    auto config = f.Read("Config/DefaultEngine.ini");
    JET_CHECK(config.find("GameDefaultLevel=Content/Levels/DefaultEntry.jetlevel") !=
              std::string::npos);
    auto metadata = f.Read("Project.psd1");
    JET_CHECK(metadata.find("AdditionalLevelRoots") != std::string::npos &&
              metadata.find("Content/Levels/B.jetlevel") != std::string::npos &&
              metadata.find("Factory='kept'") != std::string::npos);

    MigrationFixture rollback;
    plan = rollback.Plan();
    receipt = rollback.Receipt(plan);
    journal = rollback.root / "Saved/migration/journal.json";
    JET_CHECK(!Host::ApplyMigration(rollback.root, plan, receipt, journal, 1));
    auto expected = rollback.Read(rollback.mapping[0].destination);
    rollback.Write(rollback.mapping[0].destination, "concurrent edit");
    JET_CHECK(!Host::RecoverMigration(rollback.root, journal, true));
    JET_CHECK(rollback.Read(rollback.mapping[0].destination) == "concurrent edit");
    rollback.Write(rollback.mapping[0].destination, expected);
    JET_CHECK(Host::RecoverMigration(rollback.root, journal, true));
    JET_CHECK(!std::filesystem::exists(rollback.root / rollback.mapping[0].destination) &&
              Host::ValidateProject(rollback.root));
}

namespace {
struct ComponentMigrationFixture : MigrationFixture {
    const std::string source = "Content/Levels/Main.jetlevel";
    ComponentMigrationFixture() {
        WriteDummyMat(root, "Content/Materials/M_Starter.jetmat",
                      "71b70d5a-30b8-49dc-bb48-97cc3c300003");
        WriteDummyMesh(root, "Content/Meshes/Starter.jetmesh",
                       "71b70d5a-30b8-49dc-bb48-97cc3c300001", "body",
                       "Content/Materials/M_Starter.jetmat");
        std::filesystem::remove(root / "Config/DefaultEngine.ini");
        Write("Project.psd1", "@{SchemaVersion=3;AdditionalLevelRoots=@()}");
        JET_CHECK(Host::CreateStarter(root, "Content/Meshes/Starter.jetmesh",
                                      "Content/Materials/M_Starter.jetmat"));
        Write("Config/README.md", "user documentation");
        Write("Config/LevelMigration.json", "{}\n");
    }
    std::string Plan() {
        std::string out;
        JET_CHECK(Host::PlanComponentMigration(root, source, out));
        return out;
    }
    std::string Receipt(const std::string& plan) {
        auto r = Json(MigrationFixture::Receipt(plan));
        r.table["SchemaVersion"].text = "2";
        r.table["Operation"].type = J::Json::Text;
        r.table["Operation"].text = "LevelUpgradeV3";
        r.table["Source"].type = J::Json::Text;
        r.table["Source"].text = source;
        return J::Serialize(r);
    }
};
} // namespace

JET_TEST(
    "Explicit schema three and four authoring creates declared Content-path mesh camera composition") {
    ComponentMigrationFixture f;
    Host::SourceDocument old;
    JET_CHECK(Host::ReadSource(f.root, f.source, old) &&
              old.canonical.find("version = 2") != std::string::npos);
    JET_CHECK(Host::NewLevel(f.root, "Content/Levels/V3.jetlevel", "V3", 3));
    Host::SourceDocument v3;
    JET_CHECK(Host::ReadSource(f.root, "Content/Levels/V3.jetlevel", v3) &&
              v3.canonical.find("version = 3") != std::string::npos);
    JET_CHECK(Host::NewLevel(f.root, "Content/Levels/V4.jetlevel", "V4", 4));
    Host::SourceDocument v4;
    JET_CHECK(Host::ReadSource(f.root, "Content/Levels/V4.jetlevel", v4) &&
              v4.canonical.find("version = 4") != std::string::npos);

    auto root = f.root / "Saved/starter";
    std::filesystem::create_directories(root);
    WriteDummyMat(root, "Content/Materials/M.jetmat", "71b70d5a-30b8-49dc-bb48-97cc3c300003");
    WriteDummyMesh(root, "Content/Meshes/S.jetmesh", "71b70d5a-30b8-49dc-bb48-97cc3c300001", "body",
                   "Content/Materials/M.jetmat");
    JET_CHECK(
        Host::CreateStarter(root, "Content/Meshes/S.jetmesh", "Content/Materials/M.jetmat", 3));
    JET_CHECK(Host::ReadSource(root, f.source, v3) &&
              v3.canonical.find("version = 3") != std::string::npos);
    SceneFramework::WorldValue value;
    JET_CHECK(SceneFramework::DecodeWorldValue({v3.body.data(), v3.body.size()}, value));
    SceneFramework::LevelDocument level;
    JET_CHECK(SceneFramework::DecodeLevelDocument(value, level));
    JET_CHECK(level.dependencyCount == 2 && level.viewpoint.component == "camera");

    auto rootV4 = f.root / "Saved/starter_v4";
    std::filesystem::create_directories(rootV4);
    WriteDummyMat(rootV4, "Content/Materials/M.jetmat", "71b70d5a-30b8-49dc-bb48-97cc3c300003");
    WriteDummyMesh(rootV4, "Content/Meshes/S.jetmesh", "71b70d5a-30b8-49dc-bb48-97cc3c300001",
                   "body", "Content/Materials/M.jetmat");
    Host::SourceDocument s4;
    JET_CHECK(
        Host::CreateStarter(rootV4, "Content/Meshes/S.jetmesh", "Content/Materials/M.jetmat", 4));
    JET_CHECK(Host::ReadSource(rootV4, f.source, s4) &&
              s4.canonical.find("version = 4") != std::string::npos);
    SceneFramework::WorldValue value4;
    JET_CHECK(SceneFramework::DecodeWorldValue({s4.body.data(), s4.body.size()}, value4));
    SceneFramework::LevelDocument level4;
    JET_CHECK(SceneFramework::DecodeLevelDocument(value4, level4));
    JET_CHECK(level4.semanticVersion == 4 && level4.dependencyCount == 2 &&
              level4.viewpoint.component == "camera");
}

JET_TEST("LevelUpgradeV3 dry run and apply preserves embedded assetId and Content paths") {
    ComponentMigrationFixture f;
    auto before = f.Read(f.source);
    auto text = f.Plan();
    auto plan = Json(text);
    JET_CHECK(plan.At("SchemaVersion").UInt() == 2 &&
              plan.At("Operation").String() == "LevelUpgradeV3" &&
              plan.At("TargetSemanticVersion").UInt() == 3);
    auto receipt = f.Receipt(text);
    JET_CHECK(Host::ApplyComponentMigration(f.root, text, receipt,
                                            f.root / "Saved/upgrade/journal.json"));
    JET_CHECK(Host::ValidateProject(f.root));
    std::string ignored;
    JET_CHECK(!Host::PlanComponentMigration(f.root, f.source, ignored));
}

JET_TEST(
    "Slice 3: Move rewrites TOML (.jetlevel/.jetmodel/.jetmat) AND binary .jetmesh defaultMaterialPath") {
    auto root = std::filesystem::temp_directory_path() /
                ("jet-move-binary-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{root};

    WriteDummyMat(root, "Content/Materials/M_Old.jetmat", "71b70d5a-30b8-49dc-bb48-97cc3c300010");
    WriteDummyMesh(root, "Content/Meshes/Prop.jetmesh", "71b70d5a-30b8-49dc-bb48-97cc3c300011",
                   "body", "Content/Materials/M_Old.jetmat");

    const std::string modelText =
        "format = 'jetmodel'\nversion = 1\nassetId = '71b70d5a-30b8-49dc-bb48-97cc3c300012'\nname = 'PropModel'\n"
        "[[nodes]]\nkey = 'root_mesh'\nkind = 'mesh'\nparent = '@root'\nmesh = 'Content/Meshes/Prop.jetmesh'\nvisible = true\n"
        "[nodes.transform]\ntranslation = [0.0, 0.0, 0.0]\nrotation = [0.0, 0.0, 0.0, 1.0]\nscale = [1.0, 1.0, 1.0]\n"
        "[nodes.materials]\nbody = 'Content/Materials/M_Old.jetmat'\n";
    JET_CHECK(Host::WriteChanged(root / "Content/Models/Prop.jetmodel", modelText));

    const std::string levelText =
        "format = 'jetlevel'\nversion = 4\nassetId = '71b70d5a-30b8-49dc-bb48-97cc3c300013'\nname = 'Main'\n"
        "runtimeMaterials = ['Content/Materials/M_Old.jetmat']\n"
        "[[objects]]\nid = '79c77b44-ef79-4b40-a42a-5c1d29b90020'\ntype = 'jet.scene.object'\ndataVersion = 1\n"
        "name = 'PropObj'\nupdateEnabled = false\nvisible = true\n"
        "[objects.transform]\ntranslation = [0.0, 0.0, 0.0]\nrotation = [0.0, 0.0, 0.0, 1.0]\nscale = [1.0, 1.0, 1.0]\n"
        "[objects.data]\n"
        "[objects.model]\nasset = 'Content/Models/Prop.jetmodel'\n"
        "[[objects.model.nodeOverrides]]\nnode = 'root_mesh'\n"
        "[objects.model.nodeOverrides.materials]\nbody = 'Content/Materials/M_Old.jetmat'\n";
    JET_CHECK(Host::WriteChanged(root / "Content/Levels/Main.jetlevel", levelText));
    JET_CHECK(Host::WriteChanged(root / "Config/DefaultEngine.ini",
                                 "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\n"));
    JET_CHECK(
        Host::WriteChanged(root / "Project.psd1", "@{SchemaVersion=3;AdditionalLevelRoots=@()}"));
    JET_CHECK(Host::ValidateProject(root));

    // Move M_Old.jetmat -> M_New.jetmat: must rewrite .jetmesh binary slot AND .jetmodel/.jetlevel TOML!
    JET_CHECK(
        Host::Move(root, "Content/Materials/M_Old.jetmat", "Content/Materials/Sub/M_New.jetmat"));
    JET_CHECK(!std::filesystem::exists(root / "Content/Materials/M_Old.jetmat"));
    JET_CHECK(std::filesystem::exists(root / "Content/Materials/Sub/M_New.jetmat"));
    JET_CHECK(Host::ValidateProject(root));

    // Verify binary .jetmesh slot defaultMaterialPath was rewritten
    std::ifstream meshIn(root / "Content/Meshes/Prop.jetmesh", std::ios::binary);
    std::vector<std::uint8_t> meshBytes((std::istreambuf_iterator<char>(meshIn)), {});
    HAF::JetMeshData decodedMesh{};
    JET_CHECK(HAF::DecodeJetMesh({meshBytes.data(), meshBytes.size()}, decodedMesh));
    JET_CHECK(decodedMesh.slots.size() == 1 &&
              decodedMesh.slots[0].defaultMaterialPath == "Content/Materials/Sub/M_New.jetmat");

    // Verify TOML files were updated
    std::string updatedModel, updatedLevel;
    JET_CHECK(Host::ReadText(root / "Content/Models/Prop.jetmodel", updatedModel));
    JET_CHECK(Host::ReadText(root / "Content/Levels/Main.jetlevel", updatedLevel));
    JET_CHECK(updatedModel.find("Content/Materials/Sub/M_New.jetmat") != std::string::npos);
    JET_CHECK(updatedModel.find("M_Old.jetmat") == std::string::npos);
    JET_CHECK(updatedLevel.find("Content/Materials/Sub/M_New.jetmat") != std::string::npos);
    JET_CHECK(updatedLevel.find("M_Old.jetmat") == std::string::npos);
}

JET_TEST(
    "Slice 3: ValidateProject warns on raw .glb/.png with AssetCooker import hint and cross-checks AssetCooker .jetmodel") {
    auto root = std::filesystem::temp_directory_path() /
                ("jet-raw-warn-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{root};

    WriteDummyMat(root, "Content/Models/M_Asset_0.jetmat", "71b70d5a-30b8-49dc-bb48-97cc3c300030");
    WriteDummyMesh(root, "Content/Models/Asset_Mesh0.jetmesh",
                   "71b70d5a-30b8-49dc-bb48-97cc3c300031", "mat_0",
                   "Content/Models/M_Asset_0.jetmat");

    // Exact .jetmodel format emitted by AssetCooker::GltfImporter::SerializeJetModelToml
    const std::string assetCookerModel = "format = 'jetmodel'\n"
                                         "version = 1\n"
                                         "assetId = '71b70d5a-30b8-49dc-bb48-97cc3c300032'\n"
                                         "name = 'Asset'\n"
                                         "\n[[nodes]]\n"
                                         "key = 'root_pivot'\n"
                                         "kind = 'scene'\n"
                                         "parent = '@root'\n"
                                         "[nodes.transform]\n"
                                         "translation = [ 0.0, 0.0, 0.0 ]\n"
                                         "rotation = [ 0.0, 0.0, 0.0, 1.0 ]\n"
                                         "scale = [ 1.0, 1.0, 1.0 ]\n"
                                         "\n[[nodes]]\n"
                                         "key = 'child_mesh'\n"
                                         "kind = 'mesh'\n"
                                         "parent = 'root_pivot'\n"
                                         "mesh = 'Content/Models/Asset_Mesh0.jetmesh'\n"
                                         "visible = true\n"
                                         "[nodes.transform]\n"
                                         "translation = [ 1.0, 2.0, 3.0 ]\n"
                                         "rotation = [ 0.0, 0.0, 0.0, 1.0 ]\n"
                                         "scale = [ 1.0, 1.0, 1.0 ]\n";
    JET_CHECK(Host::WriteChanged(root / "Content/Models/Asset.jetmodel", assetCookerModel));
    JET_CHECK(Host::NewLevel(root, "Content/Levels/Main.jetlevel", "Main", 4));
    JET_CHECK(Host::WriteChanged(root / "Config/DefaultEngine.ini",
                                 "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\n"));
    JET_CHECK(
        Host::WriteChanged(root / "Project.psd1", "@{SchemaVersion=3;AdditionalLevelRoots=@()}"));

    // Place raw .glb and .png under Content/
    JET_CHECK(Host::WriteChanged(root / "Content/Raw/Box.glb", "glTF"));
    JET_CHECK(Host::WriteChanged(root / "Content/Raw/Albedo.png", "PNG"));

    std::vector<std::string> warnings;
    JET_CHECK(Host::ValidateProject(root, nullptr, nullptr, &warnings));
    JET_CHECK(warnings.size() == 2);
    for (const auto& w : warnings) {
        JET_CHECK(w.find("AssetCooker import") != std::string::npos);
    }
}

JET_TEST(
    "Slice 3: WorldLevelCooker cooks closure >64 assets across levels using Content/... paths") {
    auto work = std::filesystem::temp_directory_path() /
                ("jet-cook-gt64-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{work};

    const auto techRoot = work / "Intermediate/tech";
    const auto proj = work / "Proj";
    std::filesystem::create_directories(techRoot / "Materials");
    std::filesystem::create_directories(proj / "Content/Materials");
    std::filesystem::create_directories(proj / "Content/Levels");
    std::filesystem::create_directories(proj / "Config");

    // Build 70 valid JETCOOK1 UnlitColor materials in technical manifest + matching Content/Materials/*.jetmat files
    std::string man = "{\"SchemaVersion\":1,\"Shaders\":[],\"Assets\":[";
    auto makeMatBytes = [](const Asset::AssetId& id, Asset::ContentKey& outKey,
                           Asset::ContentKey& outDigest) {
        std::vector<std::uint8_t> matChunk;
        auto pushU32 = [&](std::uint32_t v) {
            for (unsigned i = 0; i < 4; ++i)
                matChunk.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        };
        auto pushU64 = [&](std::uint64_t v) {
            for (unsigned i = 0; i < 8; ++i)
                matChunk.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        };
        pushU64(1);
        pushU32(1);
        pushU32(0);
        for (int b = 0; b < 32; ++b)
            matChunk.push_back(static_cast<std::uint8_t>(b + 1)); // nonzero shader key
        outKey = Asset::ComputeSha256({matChunk.data(), matChunk.size()});
        std::vector<std::uint8_t> out;
        auto rawStr = [&](const char* s) {
            while (*s)
                out.push_back(static_cast<std::uint8_t>(*s++));
        };
        auto u32 = [&](std::uint32_t v) {
            for (unsigned i = 0; i < 4; ++i)
                out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        };
        auto u64 = [&](std::uint64_t v) {
            for (unsigned i = 0; i < 8; ++i)
                out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
        };
        rawStr("JETCOOK1");
        u32(1);
        u32(96);
        out.insert(out.end(), id.bytes.begin(), id.bytes.end());
        out.insert(out.end(), outKey.bytes.begin(), outKey.bytes.end());
        u64(96 + 32 + matChunk.size());
        u64(96);
        u32(1);
        u32(3);
        u64(0);
        u32(5);
        u32(1);
        u64(128);
        u64(matChunk.size());
        u32(0);
        u32(0);
        out.insert(out.end(), matChunk.begin(), matChunk.end());
        outDigest = Asset::ComputeSha256({out.data(), out.size()});
        return out;
    };

    std::vector<std::string> matPaths;
    for (int i = 0; i < 70; ++i) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "71b70d5a-30b8-49dc-bb48-97cc3c40%04x", i + 1);
        std::string idStr(buf);
        Asset::AssetId id{};
        JET_CHECK(SceneFramework::CanonicalId(idStr, id));
        std::string relMat = "Content/Materials/M_" + std::to_string(i) + ".jetmat";
        WriteDummyMat(proj, relMat, idStr);
        matPaths.push_back(relMat);

        Asset::ContentKey key{}, digest{};
        auto bytes = makeMatBytes(id, key, digest);
        std::string cookedRel = "Materials/" + idStr + ".jec";
        JET_CHECK(Host::WriteChanged(
            techRoot / cookedRel,
            std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size())));
        if (i)
            man += ",";
        man += "{\"Id\":\"" + idStr + "\",\"Kind\":3,\"Key\":\"" + Asset::ToString(key) +
               "\",\"Digest\":\"" + Asset::ToString(digest) + "\",\"Path\":\"" + cookedRel +
               "\",\"ByteSize\":" + std::to_string(bytes.size()) + ",\"Dependencies\":[]}";
    }
    man += "]}";
    const auto manPath = techRoot / "manifest.json";
    JET_CHECK(Host::WriteChanged(manPath, man));

    // Level A declares 35 materials + initialStreamingLevels = [Level B]; Level B declares 35 materials.
    // Each level has <= 64 direct deps, while total cooked closure is 72 assets (> 64)!
    auto makeDepsList = [&](int from, int to) {
        std::string s = "[";
        for (int i = from; i < to; ++i) {
            if (i > from)
                s += ",";
            s += "'" + matPaths[static_cast<std::size_t>(i)] + "'";
        }
        return s + "]";
    };
    JET_CHECK(Host::WriteChanged(
        proj / "Content/Levels/Main.jetlevel",
        "format='jetlevel'\nversion=4\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90910'\nname='Main'\n"
        "dependencies=" +
            makeDepsList(0, 35) +
            "\ninitialStreamingLevels=['Content/Levels/Sub.jetlevel']\nobjects=[]\n"));
    JET_CHECK(Host::WriteChanged(
        proj / "Content/Levels/Sub.jetlevel",
        "format='jetlevel'\nversion=4\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90911'\nname='Sub'\n"
        "dependencies=" +
            makeDepsList(35, 70) + "\nobjects=[]\n"));
    JET_CHECK(Host::WriteChanged(proj / "Config/DefaultEngine.ini",
                                 "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\n"));
    JET_CHECK(
        Host::WriteChanged(proj / "Project.psd1", "@{SchemaVersion=3;AdditionalLevelRoots=@()}"));
    // Raw file in Content/ must be ignored by cook!
    JET_CHECK(Host::WriteChanged(proj / "Content/Raw/Ignored.glb", "glTF"));

    const auto outCook = work / "Saved/cook_gt64";
    JET_CHECK(Host::CookProject(proj, "Windows", manPath, outCook));
    std::string outManText;
    JET_CHECK(Host::ReadText(outCook / "manifest.json", outManText));
    auto outMan = Json(outManText);
    JET_CHECK(outMan.At("Assets").array.size() == 72);
}

JET_TEST(
    "WorldLevelCooker validates v4 jet.mesh v2 used slot defaults, overrides, and rejects bad slots/legacy meshes while preserving v3 output") {
    const char* fixEnv = std::getenv("JETENGINE_COOKED_FIXTURES");
    const std::filesystem::path fixRoot = fixEnv ? fixEnv : "DerivedData/CookedFixtures";
    std::ifstream idx(fixRoot / "MeshSections/index.txt");
    JET_CHECK(idx.good());
    auto work = std::filesystem::temp_directory_path() /
                ("jet-cook-v4-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{work};
    const auto techRoot = work / "Intermediate/tech", cookedBase = techRoot / "Cooked";
    std::filesystem::create_directories(cookedBase / "MeshSections");
    struct Item {
        std::string p, id, k, d;
        unsigned kind = 0;
        std::uint64_t sz = 0;
        std::vector<std::uint8_t> bytes;
        std::vector<std::string> deps;
    };
    std::vector<Item> items;
    std::string p, id, k, d;
    unsigned kind = 0;
    std::uint64_t sz = 0;
    std::string meshValidId, matCId, legacyMeshId;
    while (idx >> p >> kind >> id >> k >> d >> sz) {
        if (p != "MeshSections/tex_a.jec" && p != "MeshSections/tex_b.jec" &&
            p != "MeshSections/mat_a.jec" && p != "MeshSections/mat_b.jec" &&
            p != "MeshSections/mat_c.jec" && p != "MeshSections/mat_unused.jec" &&
            p != "MeshSections/mesh_valid.jec")
            continue;
        std::ifstream in(fixRoot / p, std::ios::binary);
        JET_CHECK(in.good());
        std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
        std::filesystem::create_directories((cookedBase / p).parent_path());
        std::ofstream out(cookedBase / p, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        Asset::CookedPayloadDesc desc{};
        JET_CHECK(SceneFramework::CanonicalId(id, desc.id) &&
                  Asset::TryParseContentKey(k, desc.key) &&
                  Asset::TryParseContentKey(d, desc.digest));
        desc.kind = static_cast<Asset::AssetKind>(kind);
        desc.byteSize = bytes.size();
        Asset::CookedPayloadView view{};
        JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, desc, {}, view));
        std::vector<std::string> deps;
        if (desc.kind == Asset::AssetKind::Material) {
            const auto* data = bytes.data() + view.chunks[0].offset;
            const auto count = std::uint32_t(data[12]) | (std::uint32_t(data[13]) << 8) |
                               (std::uint32_t(data[14]) << 16) | (std::uint32_t(data[15]) << 24);
            for (std::uint32_t i = 0; i < count; ++i) {
                Asset::AssetId tid{};
                std::copy_n(data + 48 + i * 16, 16, tid.bytes.begin());
                deps.push_back(Asset::ToString(tid));
            }
        } else if (desc.kind == Asset::AssetKind::Mesh && view.chunkCount == 5) {
            for (std::uint32_t i = 0; i < view.chunks[4].count; ++i) {
                Asset::AssetId mid{};
                std::copy_n(bytes.data() + view.chunks[4].offset + std::size_t(i) * 48, 16,
                            mid.bytes.begin());
                deps.push_back(Asset::ToString(mid));
            }
        }
        if (p == "MeshSections/mesh_valid.jec")
            meshValidId = id;
        if (p == "MeshSections/mat_c.jec")
            matCId = id;
        items.push_back(
            {std::string("Cooked/") + p, id, k, d, kind, sz, std::move(bytes), std::move(deps)});
    }
    {
        std::ifstream rIdx(fixRoot / "index.txt");
        std::string rp, rid, rk, rd;
        unsigned rkind = 0;
        std::uint64_t rsz = 0;
        while (rIdx >> rp >> rkind >> rid >> rk >> rd >> rsz) {
            if (rkind == 1 && legacyMeshId.empty()) {
                std::ifstream in(fixRoot / rp, std::ios::binary);
                std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
                std::filesystem::create_directories((cookedBase / rp).parent_path());
                std::ofstream out(cookedBase / rp, std::ios::binary);
                out.write(reinterpret_cast<const char*>(bytes.data()),
                          static_cast<std::streamsize>(bytes.size()));
                legacyMeshId = rid;
                items.push_back(
                    {std::string("Cooked/") + rp, rid, rk, rd, rkind, rsz, std::move(bytes), {}});
                break;
            }
        }
    }
    JET_CHECK(!meshValidId.empty() && !matCId.empty() && !legacyMeshId.empty());
    std::string man = "{\"SchemaVersion\":1,\"Shaders\":[],\"Assets\":[";
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& it = items[i];
        if (i)
            man += ",";
        man += "{\"Id\":\"" + it.id + "\",\"Kind\":" + std::to_string(it.kind) + ",\"Key\":\"" +
               it.k + "\",\"Digest\":\"" + it.d + "\",\"Path\":\"" + it.p +
               "\",\"ByteSize\":" + std::to_string(it.sz) + ",\"Dependencies\":[";
        for (std::size_t j = 0; j < it.deps.size(); ++j) {
            if (j)
                man += ",";
            man += "\"" + it.deps[j] + "\"";
        }
        man += "]}";
    }
    man += "]}";
    const auto manPath = techRoot / "manifest.json";
    JET_CHECK(Host::WriteChanged(manPath, man));

    const auto proj = work / "Proj";
    std::filesystem::create_directories(proj / "Content/Levels");
    std::filesystem::create_directories(proj / "Config");
    WriteDummyMat(proj, "Content/Materials/MatC.jetmat", matCId);
    WriteDummyMesh(proj, "Content/Meshes/MeshValid.jetmesh", meshValidId, "accent_trim",
                   "Content/Materials/MatC.jetmat");
    WriteDummyMesh(proj, "Content/Meshes/LegacyMesh.jetmesh", legacyMeshId, "body",
                   "Content/Materials/MatC.jetmat");

    JET_CHECK(
        Host::WriteChanged(proj / "Project.psd1", "@{SchemaVersion=3;AdditionalLevelRoots=@()}"));
    JET_CHECK(Host::WriteChanged(proj / "Config/DefaultEngine.ini",
                                 "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\n"));
    const std::string camObj =
        "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90902'\ntype='jet.scene.object'\ndataVersion=1\nname='Cam'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n[[objects.components]]\nkey='camera'\ntype='jet.camera'\ndataVersion=1\n[objects.components.data]\nverticalFovRadians=1.0\nnearPlane=0.1\nfarPlane=1000.0\n";
    auto makeMain = [&](const std::string& meshPath, const std::string& slotKey) {
        return "format='jetlevel'\nversion=4\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90901'\nname='Main'\n" +
               camObj +
               "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90903'\ntype='jet.scene.object'\ndataVersion=1\nname='Shell'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,3]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n[[objects.components]]\nkey='shell'\ntype='jet.mesh'\ndataVersion=2\n[objects.components.data]\nmesh='" +
               meshPath + "'\nvisible=true\n[objects.components.data.materials]\n" + slotKey +
               "='Content/Materials/MatC.jetmat'\n[viewpoint]\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90902'\ncomponent='camera'\n";
    };
    // Dependencies auto-inferred from [[objects]]!
    JET_CHECK(Host::WriteChanged(proj / "Content/Levels/Main.jetlevel",
                                 makeMain("Content/Meshes/MeshValid.jetmesh", "accent_trim")));
    const auto outA = work / "Saved/cookA", outB = work / "Saved/cookB";
    JET_CHECK(Host::CookProject(proj, "Windows", manPath, outA));
    JET_CHECK(Host::CookProject(proj, "Windows", manPath, outB));
    std::string manA, manB;
    JET_CHECK(Host::ReadText(outA / "manifest.json", manA) &&
              Host::ReadText(outB / "manifest.json", manB) && manA == manB);
    auto parsedMan = Json(manA);
    bool sawLevel = false;
    for (const auto& a : parsedMan.At("Assets").array) {
        if (a.At("Id").String() == "79c77b44-ef79-4b40-a42a-5c1d29b90901") {
            sawLevel = true;
            JET_CHECK(a.At("Kind").UInt() == 5);
            std::ifstream lin(outA / a.At("Path").String(), std::ios::binary);
            std::vector<std::uint8_t> lb((std::istreambuf_iterator<char>(lin)), {});
            Asset::CookedPayloadDesc ldesc{};
            Asset::CookedPayloadView lview{};
            JET_CHECK(SceneFramework::CanonicalId(a.At("Id").String(), ldesc.id) &&
                      Asset::TryParseContentKey(a.At("Key").String(), ldesc.key) &&
                      Asset::TryParseContentKey(a.At("Digest").String(), ldesc.digest));
            ldesc.kind = Asset::AssetKind::LevelDocument;
            ldesc.byteSize = a.At("ByteSize").UInt();
            JET_CHECK(Asset::ValidateCookedPayload({lb.data(), lb.size()}, ldesc, {}, lview));
            SceneFramework::WorldValue wv{};
            JET_CHECK(
                SceneFramework::DecodeWorldValue({lb.data() + lview.chunks[0].offset,
                                                  static_cast<std::size_t>(lview.chunks[0].length)},
                                                 wv));
            SceneFramework::LevelDocument ld{};
            JET_CHECK(SceneFramework::DecodeLevelDocument(wv, ld) && ld.semanticVersion == 4);
        }
    }
    JET_CHECK(sawLevel);

    // Negative cases: unknown slot key, legacy JETCOOK1 mesh on jet.mesh v2
    JET_CHECK(Host::WriteChanged(proj / "Content/Levels/Main.jetlevel",
                                 makeMain("Content/Meshes/MeshValid.jetmesh", "unknown_slot")));
    JET_CHECK(!Host::CookProject(proj, "Windows", manPath, work / "Saved/badSlot"));
    JET_CHECK(Host::WriteChanged(proj / "Content/Levels/Main.jetlevel",
                                 makeMain("Content/Meshes/LegacyMesh.jetmesh", "accent_trim")));
    JET_CHECK(!Host::CookProject(proj, "Windows", manPath, work / "Saved/badLegacyMesh"));

    // Preserve v3 cook output intact
    JET_CHECK(Host::WriteChanged(
        proj / "Content/Levels/Main.jetlevel",
        "format='jetlevel'\nversion=3\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90901'\nname='Main'\n" +
            camObj +
            "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90903'\ntype='jet.scene.object'\ndataVersion=1\nname='V3'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,3]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n[[objects.components]]\nkey='body'\ntype='jet.mesh'\ndataVersion=1\n[objects.components.data]\nmesh='Content/Meshes/LegacyMesh.jetmesh'\nmaterial='Content/Materials/MatC.jetmat'\n[viewpoint]\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90902'\ncomponent='camera'\n"));
    JET_CHECK(Host::CookProject(proj, "Windows", manPath, work / "Saved/cookV3"));

    // Negative case: sectioned JETCOOK3 mesh on jet.mesh dataVersion=1 must fail fast at cook
    JET_CHECK(Host::WriteChanged(
        proj / "Content/Levels/Main.jetlevel",
        "format='jetlevel'\nversion=4\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90901'\nname='Main'\n" +
            camObj +
            "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90903'\ntype='jet.scene.object'\ndataVersion=1\nname='BadV1'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,3]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n[[objects.components]]\nkey='body'\ntype='jet.mesh'\ndataVersion=1\n[objects.components.data]\nmesh='Content/Meshes/MeshValid.jetmesh'\nmaterial='Content/Materials/MatC.jetmat'\n[viewpoint]\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90902'\ncomponent='camera'\n"));
    JET_CHECK(!Host::CookProject(proj, "Windows", manPath, work / "Saved/badV1Sectioned"));
}

JET_TEST("Move of .jetenv asset rewrites dependencies and jet.skyLight environment field in Schema 5 level") {
    auto work = std::filesystem::temp_directory_path() /
                ("jet-move-env-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    } cleanup{work};
    const auto proj = work / "Proj";
    JET_CHECK(Host::WriteChanged(
        proj / "Project.psd1",
        "@{ SchemaVersion = 3; Name = 'MoveEnvTest'; AdditionalLevelRoots = @() }\n", true));
    JET_CHECK(Host::WriteChanged(
        proj / "Config/DefaultEngine.ini",
        "[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\nEditorStartupLevel=Content/Levels/Main.jetlevel\n",
        true));

    // Create a minimal valid JETENV01 file at Content/Environments/OldSky.jetenv
    HAF::JetEnvData env{};
    JET_CHECK(SceneFramework::CanonicalId("79c77b44-ef79-4b40-a42a-5c1d29b90e99", env.assetId));
    env.sourceEncoding = HAF::JetEnvSourceEncoding::Hdr;
    env.importSource = "sky.hdr";
    const std::string hdrStub = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n\x00\x00\x00\x00";
    env.sourceBytes.assign(hdrStub.begin(), hdrStub.end());
    std::vector<std::uint8_t> encodedEnv;
    JET_CHECK(HAF::EncodeJetEnv(env, encodedEnv));
    std::filesystem::create_directories(proj / "Content/Environments");
    {
        std::ofstream ef(proj / "Content/Environments/OldSky.jetenv", std::ios::binary);
        ef.write(reinterpret_cast<const char*>(encodedEnv.data()),
                 static_cast<std::streamsize>(encodedEnv.size()));
    }

    const std::string lvlSrc =
        "format='jetlevel'\nversion=5\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90e98'\nname='Main'\n"
        "dependencies=['Content/Environments/OldSky.jetenv']\n"
        "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90e97'\ntype='jet.scene.object'\ndataVersion=1\n"
        "name='Sky'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n"
        "[[objects.components]]\nkey='sky'\ntype='jet.skyLight'\ndataVersion=1\n[objects.components.data]\n"
        "environment='Content/Environments/OldSky.jetenv'\nintensityLux=30000.0\n";
    JET_CHECK(Host::WriteChanged(proj / "Content/Levels/Main.jetlevel", lvlSrc, true));

    JET_CHECK(Host::Move(proj, "Content/Environments/OldSky.jetenv",
                         "Content/Environments/NewSky.jetenv"));
    JET_CHECK(!std::filesystem::exists(proj / "Content/Environments/OldSky.jetenv"));
    JET_CHECK(std::filesystem::exists(proj / "Content/Environments/NewSky.jetenv"));

    std::string rewritten;
    JET_CHECK(Host::ReadText(proj / "Content/Levels/Main.jetlevel", rewritten));
    JET_CHECK(rewritten.find("Content/Environments/OldSky.jetenv") == std::string::npos);
    JET_CHECK(rewritten.find("Content/Environments/NewSky.jetenv") != std::string::npos);

    Asset::AssetId movedId{};
    JET_CHECK(Host::ReadIdentity(proj, "Content/Environments/NewSky.jetenv",
                                 Asset::AssetKind::Environment, movedId));
    JET_CHECK(movedId == env.assetId);
}
