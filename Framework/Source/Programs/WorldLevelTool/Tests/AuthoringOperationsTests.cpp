#include "AuthoringOperations.h"
#include "TestFramework.h"
#include <chrono>
using namespace JetEngine;
namespace Host=SceneFramework::Host;
JET_TEST("Authoring pairs preserve save and move identity and duplicate with new identity") {
    auto root=std::filesystem::temp_directory_path()/("jet-author-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{root};
    JET_CHECK(Host::NewLevel(root,"Content/Levels/A.jetlevel","A"));Asset::AssetId before;
    JET_CHECK(Host::ReadIdentity(root,"Content/Levels/A.jetlevel",Asset::AssetKind::LevelDocument,before));
    auto stamp=std::filesystem::last_write_time(root/"Content/Levels/A.jetlevel");
    JET_CHECK(Host::Canonicalize(root,"Content/Levels/A.jetlevel"));JET_CHECK(stamp==std::filesystem::last_write_time(root/"Content/Levels/A.jetlevel"));
    JET_CHECK(!Host::NewLevel(root,"Content/Levels/A.jetlevel","Overwrite"));
    JET_CHECK(Host::Duplicate(root,"Content/Levels/A.jetlevel","Content/Levels/B.jetlevel"));Asset::AssetId duplicate;
    JET_CHECK(Host::ReadIdentity(root,"Content/Levels/B.jetlevel",Asset::AssetKind::LevelDocument,duplicate));JET_CHECK(duplicate!=before);
    JET_CHECK(Host::Move(root,"Content/Levels/A.jetlevel","Content/Levels/Moved.jetlevel"));Asset::AssetId moved;
    JET_CHECK(Host::ReadIdentity(root,"Content/Levels/Moved.jetlevel",Asset::AssetKind::LevelDocument,moved));JET_CHECK(moved==before);
    std::filesystem::remove(root/"Content/Levels/Moved.jetlevel.meta");
    JET_CHECK(!Host::ReadIdentity(root,"Content/Levels/Moved.jetlevel",Asset::AssetKind::LevelDocument,moved));
}
JET_TEST("Supported source moves update World referencers and startup INI without changing sidecar identity") {
    auto root=std::filesystem::temp_directory_path()/("jet-move-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directories(root);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{root};
    Asset::AssetId mesh,material;JET_CHECK(SceneFramework::CanonicalId("71b70d5a-30b8-49dc-bb48-97cc3c300001",mesh));JET_CHECK(SceneFramework::CanonicalId("71b70d5a-30b8-49dc-bb48-97cc3c300003",material));JET_CHECK(Host::CreateStarter(root,mesh,material));JET_CHECK(!Host::CreateStarter(root,mesh,material));
    JET_CHECK(Host::ValidateProject(root));Asset::AssetId before;JET_CHECK(Host::ReadIdentity(root,"Content/Levels/Common.jetlevel",Asset::AssetKind::LevelDocument,before));
    JET_CHECK(Host::Move(root,"Content/Levels/Common.jetlevel","Content/Levels/Persistent.jetlevel"));JET_CHECK(Host::ValidateProject(root));Asset::AssetId after;JET_CHECK(Host::ReadIdentity(root,"Content/Levels/Persistent.jetlevel",Asset::AssetKind::LevelDocument,after));JET_CHECK(before==after);
    JET_CHECK(Host::Move(root,"Content/Worlds/Default.jetworld","Content/Worlds/Moved.jetworld"));JET_CHECK(Host::ValidateProject(root));std::string text;JET_CHECK(Host::ReadText(root/"Config/DefaultEngine.ini",text));Host::StartupConfig startup;JET_CHECK(Host::ParseStartupConfig(text,startup));JET_CHECK(startup.gameDefaultWorld=="Content/Worlds/Moved.jetworld"&&startup.editorStartupWorld==startup.gameDefaultWorld);
}
