#include <toml++/toml.hpp>
#include <sstream>
#include "AuthoringOperations.h"
#include "TestFramework.h"
#include <chrono>
#include "HostJson.h"
#include "CookedPayload.h"
#include "MeshSections.h"
#include "WorldLevelCooker.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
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
JET_TEST("Standalone starter moves update Level startup selections without changing sidecar identity") {
    auto root=std::filesystem::temp_directory_path()/("jet-move-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directories(root);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{root};
    Asset::AssetId mesh,material;JET_CHECK(SceneFramework::CanonicalId("71b70d5a-30b8-49dc-bb48-97cc3c300001",mesh));JET_CHECK(SceneFramework::CanonicalId("71b70d5a-30b8-49dc-bb48-97cc3c300003",material));JET_CHECK(Host::CreateStarter(root,mesh,material));JET_CHECK(!Host::CreateStarter(root,mesh,material));
    JET_CHECK(Host::ValidateProject(root));Asset::AssetId before;JET_CHECK(Host::ReadIdentity(root,"Content/Levels/Main.jetlevel",Asset::AssetKind::LevelDocument,before));
    JET_CHECK(Host::Move(root,"Content/Levels/Main.jetlevel","Content/Levels/Persistent.jetlevel"));JET_CHECK(Host::ValidateProject(root));Asset::AssetId after;JET_CHECK(Host::ReadIdentity(root,"Content/Levels/Persistent.jetlevel",Asset::AssetKind::LevelDocument,after));JET_CHECK(before==after);
    JET_CHECK(!std::filesystem::exists(root/"Content/Worlds"));std::string text;JET_CHECK(Host::ReadText(root/"Config/DefaultEngine.ini",text));Host::StartupConfig startup;JET_CHECK(Host::ParseStartupConfig(text,startup));JET_CHECK(startup.levelRoot&&startup.gameDefaultLevel=="Content/Levels/Persistent.jetlevel"&&startup.editorStartupLevel==startup.gameDefaultLevel);
}
JET_TEST("Level moves update v2 initial references INI and literal package roots preserving identities and reject cycles") {
    auto root=std::filesystem::temp_directory_path()/("jet-level-move-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directories(root);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{root};
    JET_CHECK(Host::NewLevel(root,"Content/Levels/A.jetlevel","A"));JET_CHECK(Host::NewLevel(root,"Content/Levels/Main.jetlevel","Main"));
    const std::string main="format='jetlevel'\nversion=2\nname='Main'\ndependencies=[]\nobjects=[]\ninitialStreamingLevels=['Content/Levels/A.jetlevel']\n";
    JET_CHECK(Host::WriteChanged(root/"Content/Levels/Main.jetlevel",main));
    JET_CHECK(Host::WriteChanged(root/"Config/DefaultEngine.ini","[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\nEditorStartupLevel=Content/Levels/A.jetlevel\n"));
    JET_CHECK(Host::WriteChanged(root/"Project.psd1","@{SchemaVersion=3;AdditionalLevelRoots=@('Content/Levels/A.jetlevel')}"));JET_CHECK(Host::ValidateProject(root));
    Asset::AssetId old;JET_CHECK(Host::ReadIdentity(root,"Content/Levels/A.jetlevel",Asset::AssetKind::LevelDocument,old));
    JET_CHECK(Host::Move(root,"Content/Levels/A.jetlevel","Content/Levels/Moved.jetlevel"));JET_CHECK(Host::ValidateProject(root));Asset::AssetId moved;JET_CHECK(Host::ReadIdentity(root,"Content/Levels/Moved.jetlevel",Asset::AssetKind::LevelDocument,moved));JET_CHECK(old==moved);
    std::string text;JET_CHECK(Host::ReadText(root/"Content/Levels/Main.jetlevel",text));JET_CHECK(text.find("Content/Levels/Moved.jetlevel")!=std::string::npos);
    JET_CHECK(Host::WriteChanged(root/"Content/Levels/Moved.jetlevel","format='jetlevel'\nversion=2\nname='A'\ndependencies=[]\nobjects=[]\ninitialStreamingLevels=['Content/Levels/Main.jetlevel']\n"));JET_CHECK(!Host::ValidateProject(root));
}
JET_TEST("Legacy World moves still update World roots and old startup keys") {
    auto root=std::filesystem::temp_directory_path()/("jet-world-move-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directories(root);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{root};
    JET_CHECK(Host::NewLevel(root,"Content/Levels/A.jetlevel","A"));
    JET_CHECK(Host::WriteChanged(root/"Content/Worlds/A.jetworld","format='jetworld'\nversion=1\nname='A'\npersistentLevel='Content/Levels/A.jetlevel'\n"));JET_CHECK(Host::WriteChanged(root/"Content/Worlds/A.jetworld.meta","format='jetasset'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90001'\nkind='world'\n"));
    JET_CHECK(Host::WriteChanged(root/"Config/DefaultEngine.ini","[Worlds]\nGameDefaultWorld=Content/Worlds/A.jetworld\n"));JET_CHECK(Host::WriteChanged(root/"Project.psd1","@{SchemaVersion=2;AdditionalWorldRoots=@('Content/Worlds/A.jetworld')}"));
    JET_CHECK(Host::ValidateProject(root));JET_CHECK(Host::Move(root,"Content/Worlds/A.jetworld","Content/Worlds/Moved.jetworld"));JET_CHECK(Host::Move(root,"Content/Levels/A.jetlevel","Content/Levels/Moved.jetlevel"));JET_CHECK(Host::ValidateProject(root));
}
JET_TEST("Standalone starter rejects old project root metadata before writing any new source") {
    auto root=std::filesystem::temp_directory_path()/("jet-starter-mode-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directories(root);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{root};
    Asset::AssetId mesh,material;mesh.bytes[0]=1;material.bytes[0]=2;JET_CHECK(Host::WriteChanged(root/"Project.psd1","@{SchemaVersion=2;AdditionalWorldRoots=@()}"));JET_CHECK(!Host::CreateStarter(root,mesh,material));JET_CHECK(!std::filesystem::exists(root/"Content")&&!std::filesystem::exists(root/"Config"));
    JET_CHECK(Host::WriteChanged(root/"Project.psd1","@{SchemaVersion=3;AdditionalLevelRoots=@()}"));JET_CHECK(Host::CreateStarter(root,mesh,material));JET_CHECK(Host::ValidateProject(root));
}
namespace {
namespace J=SceneFramework::Host::JsonDetail;
std::string Digest(std::string_view text){return Asset::ToString(Asset::ComputeSha256({reinterpret_cast<const std::uint8_t*>(text.data()),text.size()}));}
J::Json Json(std::string_view text){J::JsonReader reader{text};reader.stringLimit=1024*1024;auto value=reader.Read();reader.Space();JET_CHECK(reader.at==text.size());return value;}
struct MigrationFixture {
    std::filesystem::path root=std::filesystem::temp_directory_path()/("jet-migration-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::vector<Host::MigrationMapping> mapping{{"Content/Worlds/Default.jetworld","Content/Levels/DefaultEntry.jetlevel"},{"Content/Worlds/Alternate.jetworld","Content/Levels/AlternateEntry.jetlevel"}};
    MigrationFixture(){std::filesystem::create_directories(root);JET_CHECK(Host::NewLevel(root,"Content/Levels/Common.jetlevel","Common"));JET_CHECK(Host::NewLevel(root,"Content/Levels/A.jetlevel","A"));JET_CHECK(Host::NewLevel(root,"Content/Levels/B.jetlevel","B"));
        for(unsigned i=0;i<2;++i){const auto path=mapping[i].source;Write(path,"format='jetworld'\nversion=1\nname='"+std::string(i?"Alternate":"Default")+"'\npersistentLevel='Content/Levels/Common.jetlevel'\n[[levels]]\nkey='a'\nasset='Content/Levels/A.jetlevel'\nstartup='"+(i?"unloaded":"active")+"'\n[[levels]]\nkey='b'\nasset='Content/Levels/B.jetlevel'\nstartup='"+(i?"active":"unloaded")+"'\n");Write(path+".meta","format='jetasset'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b9000"+std::to_string(i+1)+"'\nkind='world'\n");}
        Write("Config/DefaultEngine.ini","[Worlds]\nGameDefaultWorld=Content/Worlds/Default.jetworld\nEditorStartupWorld=Content/Worlds/Alternate.jetworld\n");Write("Project.psd1","@{SchemaVersion=2;Name='Fixture';AdditionalWorldRoots=@('Content/Worlds/Alternate.jetworld');Factory='kept'}");}
    ~MigrationFixture(){std::error_code ec;std::filesystem::remove_all(root,ec);}
    void Write(const std::string& path,const std::string& bytes){JET_CHECK(Host::WriteChanged(root/path,bytes));}
    std::string Read(const std::string& path)const{std::string bytes;JET_CHECK(Host::ReadText(root/path,bytes));return bytes;}
    std::string Plan(){std::string out;JET_CHECK(Host::PlanMigration(root,mapping,true,out));return out;}
    // Protocol fixture only. Real-codec validation is exercised by the separate
    // two-project orchestration tests, never certified by this dummy checker.
    std::string Receipt(const std::string& plan){Write("Saved/checker.bin","protocol-only checker");Write("Saved/package/manifest.json","{}");Write("Saved/codec.cpp","protocol-only codec");auto artifact=[&](const char* path){return "{\"Path\":"+J::Q((root/path).generic_u8string())+",\"Hash\":"+J::Q(Digest(Read(path)))+"}";};return "{\"SchemaVersion\":1,\"Status\":\"Passed\",\"CheckerExitCode\":0,\"ProjectRoot\":"+J::Q(root.generic_u8string())+",\"PlanHash\":"+J::Q(Digest(plan))+",\"Checker\":"+artifact("Saved/checker.bin")+",\"Artifacts\":["+artifact("Saved/package/manifest.json")+"],\"CodecSources\":["+artifact("Saved/codec.cpp")+"]}";}
};
}
JET_TEST("Migration structural plan preserves shared Common leaf identities and creates distinct entry identities without source writes") {
    MigrationFixture f;auto common=f.Read("Content/Levels/Common.jetlevel"),sidecar=f.Read("Content/Levels/Common.jetlevel.meta"),metadata=f.Read("Project.psd1");auto plan=f.Plan();auto parsed=Json(plan);const auto& mappings=parsed.At("Mappings");JET_CHECK(mappings.array.size()==2&&mappings.array[0].At("LevelId").String()!=mappings.array[1].At("LevelId").String());JET_CHECK(f.Read("Content/Levels/Common.jetlevel")==common&&f.Read("Content/Levels/Common.jetlevel.meta")==sidecar&&f.Read("Project.psd1")==metadata);JET_CHECK(!std::filesystem::exists(f.root/f.mapping[0].destination));
    auto incomplete=f.mapping;incomplete.pop_back();std::string ignored;JET_CHECK(!Host::PlanMigration(f.root,incomplete,true,ignored));f.Write("Content/Levels/DefaultEntry.jetlevel","user file");JET_CHECK(!Host::PlanMigration(f.root,f.mapping,true,ignored));JET_CHECK(f.Read("Content/Levels/DefaultEntry.jetlevel")=="user file");
}
JET_TEST("Migration apply rejects missing stale plan input checker codec receipt and existing destinations before authored writes") {
    MigrationFixture f;auto plan=f.Plan(),receipt=f.Receipt(plan);const auto journal=f.root/"Saved/migration/journal.json";JET_CHECK(!Host::ApplyMigration(f.root,plan,"{}",journal));auto stale=receipt;stale.replace(stale.find(Digest(plan)),64,std::string(64,'0'));JET_CHECK(!Host::ApplyMigration(f.root,plan,stale,journal));
    f.Write("Saved/codec.cpp","changed codec");JET_CHECK(!Host::ApplyMigration(f.root,plan,receipt,journal));receipt=f.Receipt(plan);f.Write("Saved/checker.bin","changed checker");JET_CHECK(!Host::ApplyMigration(f.root,plan,receipt,journal));receipt=f.Receipt(plan);f.Write("Saved/package/manifest.json","changed checked package");JET_CHECK(!Host::ApplyMigration(f.root,plan,receipt,journal));receipt=f.Receipt(plan);
    f.Write("Content/Levels/B.jetlevel",f.Read("Content/Levels/B.jetlevel")+"\n# user edit\n");JET_CHECK(!Host::ApplyMigration(f.root,plan,receipt,journal));JET_CHECK(!std::filesystem::exists(f.root/f.mapping[0].destination));
    MigrationFixture other;plan=other.Plan();receipt=other.Receipt(plan);other.Write(other.mapping[0].destination,"concurrent destination");JET_CHECK(!Host::ApplyMigration(other.root,plan,receipt,other.root/"Saved/migration/journal.json"));JET_CHECK(other.Read(other.mapping[0].destination)=="concurrent destination");
}
JET_TEST("Migration interrupted resume completes the guarded plan while rollback preserves concurrent edits and never overwrites committed source") {
    MigrationFixture f;auto plan=f.Plan(),receipt=f.Receipt(plan),oldWorld=f.Read(f.mapping[0].source),oldCommon=f.Read("Content/Levels/Common.jetlevel.meta");auto journal=f.root/"Saved/migration/journal.json";JET_CHECK(!Host::ApplyMigration(f.root,plan,receipt,journal,2));JET_CHECK(std::filesystem::exists(f.root/f.mapping[0].destination));JET_CHECK(Host::RecoverMigration(f.root,journal,false));JET_CHECK(Host::ValidateProject(f.root));JET_CHECK(f.Read(f.mapping[0].source)==oldWorld&&f.Read("Content/Levels/Common.jetlevel.meta")==oldCommon);JET_CHECK(!Host::RecoverMigration(f.root,journal,true));auto config=f.Read("Config/DefaultEngine.ini");JET_CHECK(config.find("GameDefaultLevel=Content/Levels/DefaultEntry.jetlevel")!=std::string::npos);auto metadata=f.Read("Project.psd1");JET_CHECK(metadata.find("AdditionalLevelRoots")!=std::string::npos&&metadata.find("Content/Levels/B.jetlevel")!=std::string::npos&&metadata.find("Factory='kept'")!=std::string::npos);
    MigrationFixture rollback;plan=rollback.Plan();receipt=rollback.Receipt(plan);journal=rollback.root/"Saved/migration/journal.json";JET_CHECK(!Host::ApplyMigration(rollback.root,plan,receipt,journal,2));auto expected=rollback.Read(rollback.mapping[0].destination);rollback.Write(rollback.mapping[0].destination,"concurrent edit");JET_CHECK(!Host::RecoverMigration(rollback.root,journal,true));JET_CHECK(rollback.Read(rollback.mapping[0].destination)=="concurrent edit");rollback.Write(rollback.mapping[0].destination,expected);JET_CHECK(Host::RecoverMigration(rollback.root,journal,true));JET_CHECK(!std::filesystem::exists(rollback.root/rollback.mapping[0].destination)&&Host::ValidateProject(rollback.root));
}
JET_TEST("Migration rejects unsupported cross Level viewpoints and ambiguous mapping before planning outputs") {
    MigrationFixture f;f.Write(f.mapping[0].source,f.Read(f.mapping[0].source)+"[viewpoint]\nlevel='a'\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90009'\nverticalFovRadians=1.0\nnearPlane=0.1\nfarPlane=1000.0\n");std::string out;JET_CHECK(!Host::PlanMigration(f.root,f.mapping,true,out));std::vector<Host::MigrationMapping> mapping;JET_CHECK(!Host::ReadMigrationMapping("{\"SchemaVersion\":1,\"Worlds\":[{\"Source\":\"x\",\"Destination\":\"y\"}]}",mapping));JET_CHECK(!std::filesystem::exists(f.root/f.mapping[0].destination));
}
JET_TEST("Migration rejects authored journals resume conflicts altered backups and overlapping active transactions") {
    MigrationFixture f;auto plan=f.Plan(),receipt=f.Receipt(plan);JET_CHECK(!Host::ApplyMigration(f.root,plan,receipt,f.root/"Content/Saved/journal.json"));JET_CHECK(!std::filesystem::exists(f.root/"Content/Saved"));auto journal=f.root/"Saved/transaction/journal.json";JET_CHECK(!Host::ApplyMigration(f.root,plan,receipt,journal,2));JET_CHECK(!Host::ApplyMigration(f.root,plan,receipt,f.root/"Saved/other/journal.json"));auto before=f.Read("Project.psd1");f.Write("Project.psd1",before+"\n# user metadata\n");JET_CHECK(!Host::RecoverMigration(f.root,journal,false));JET_CHECK(f.Read("Project.psd1")==before+"\n# user metadata\n");JET_CHECK(Host::RecoverMigration(f.root,journal,true));JET_CHECK(f.Read("Project.psd1")==before+"\n# user metadata\n");
    MigrationFixture backup;plan=backup.Plan();receipt=backup.Receipt(plan);journal=backup.root/"Saved/transaction/journal.json";JET_CHECK(!Host::ApplyMigration(backup.root,plan,receipt,journal,5));backup.Write("Saved/transaction/backups/4.bin","changed backup");JET_CHECK(!Host::RecoverMigration(backup.root,journal,false));JET_CHECK(!Host::RecoverMigration(backup.root,journal,true));
}
JET_TEST("Migrated Level moves preserve identity and update manual roots local opening references and new startup selection") {
    MigrationFixture f;auto plan=f.Plan(),receipt=f.Receipt(plan);JET_CHECK(Host::ApplyMigration(f.root,plan,receipt,f.root/"Saved/transaction/journal.json"));Asset::AssetId before;JET_CHECK(Host::ReadIdentity(f.root,"Content/Levels/B.jetlevel",Asset::AssetKind::LevelDocument,before));JET_CHECK(Host::Move(f.root,"Content/Levels/B.jetlevel","Content/Levels/MovedB.jetlevel"));JET_CHECK(Host::Move(f.root,"Content/Levels/DefaultEntry.jetlevel","Content/Levels/Main.jetlevel"));JET_CHECK(Host::ValidateProject(f.root));Asset::AssetId after;JET_CHECK(Host::ReadIdentity(f.root,"Content/Levels/MovedB.jetlevel",Asset::AssetKind::LevelDocument,after)&&after==before);JET_CHECK(f.Read("Project.psd1").find("Content/Levels/MovedB.jetlevel")!=std::string::npos);JET_CHECK(f.Read("Config/DefaultEngine.ini").find("GameDefaultLevel=Content/Levels/Main.jetlevel")!=std::string::npos);JET_CHECK(f.Read("Content/Levels/AlternateEntry.jetlevel").find("Content/Levels/MovedB.jetlevel")!=std::string::npos);
}
JET_TEST("Migration resumes a recorded partial sibling temporary and preserves foreign temporary bytes") {
    for(bool foreign:{false,true}){MigrationFixture f;auto text=f.Plan(),receipt=f.Receipt(text);JET_CHECK(!Host::SaveMigrationPlan(f.root,f.root/"Content/Saved/plan.json",text));auto journal=f.root/"Saved/transaction/journal.json";JET_CHECK(!Host::ApplyMigration(f.root,text,receipt,journal,2));auto state=Json(f.Read("Saved/transaction/journal.json")),plan=Json(text);state.table["InFlight"].text="2";state.table["State"].text="Applying";f.Write("Saved/transaction/journal.json",J::Serialize(state));const auto& edit=plan.At("Outputs").array[2];auto temporary=edit.At("Path").String()+"."+Digest(J::Serialize(plan)).substr(0,16)+".migration.tmp";auto after=edit.At("After").String();f.Write(temporary,foreign?"foreign bytes":after.substr(0,after.size()/2));auto result=Host::RecoverMigration(f.root,journal,false);if(foreign){JET_CHECK(!result&&f.Read(temporary)=="foreign bytes");JET_CHECK(!Host::RecoverMigration(f.root,journal,true));}else{JET_CHECK(result&&Host::ValidateProject(f.root)&&!std::filesystem::exists(f.root/temporary));}}
}

namespace {
struct ComponentMigrationFixture:MigrationFixture {
    const std::string source="Content/Levels/Main.jetlevel";
    ComponentMigrationFixture(){
        Asset::AssetId mesh,material;JET_CHECK(SceneFramework::CanonicalId("71b70d5a-30b8-49dc-bb48-97cc3c300001",mesh));JET_CHECK(SceneFramework::CanonicalId("71b70d5a-30b8-49dc-bb48-97cc3c300003",material));
        // Keep old World fixtures present: an upgrade must not touch them.
        std::filesystem::remove(root/"Config/DefaultEngine.ini");
        Write("Project.psd1","@{SchemaVersion=3;AdditionalLevelRoots=@()}");
        JET_CHECK(Host::CreateStarter(root,mesh,material));Write("Config/README.md","user documentation");Write("Config/LevelMigration.json","{}\n");
    }
    std::string Plan(){std::string out;JET_CHECK(Host::PlanComponentMigration(root,source,out));return out;}
    std::string Receipt(const std::string& plan){auto r=Json(MigrationFixture::Receipt(plan));r.table["SchemaVersion"].text="2";r.table["Operation"].type=J::Json::Text;r.table["Operation"].text="LevelUpgradeV3";r.table["Source"].type=J::Json::Text;r.table["Source"].text=source;return J::Serialize(r);}
};
}
JET_TEST("Explicit schema three authoring preserves default schema two and creates declared mesh camera composition") {
    ComponentMigrationFixture f;Host::SourceDocument old;JET_CHECK(Host::ReadSource(f.root,f.source,old)&&old.canonical.find("version = 2")!=std::string::npos);
    JET_CHECK(Host::NewLevel(f.root,"Content/Levels/V3.jetlevel","V3",3));Host::SourceDocument v3;JET_CHECK(Host::ReadSource(f.root,"Content/Levels/V3.jetlevel",v3)&&v3.canonical.find("version = 3")!=std::string::npos);
    JET_CHECK(Host::NewLevel(f.root,"Content/Levels/V4.jetlevel","V4",4));Host::SourceDocument v4;JET_CHECK(Host::ReadSource(f.root,"Content/Levels/V4.jetlevel",v4)&&v4.canonical.find("version = 4")!=std::string::npos);
    JET_CHECK(!Host::NewLevel(f.root,"Content/Levels/Bad.jetlevel","Bad",5));JET_CHECK(!std::filesystem::exists(f.root/"Content/Levels/Bad.jetlevel"));
    auto root=f.root/"Saved/starter";std::filesystem::create_directories(root);Asset::AssetId mesh,material;mesh.bytes[0]=1;material.bytes[0]=2;
    JET_CHECK(Host::CreateStarter(root,mesh,material,3));JET_CHECK(Host::ReadSource(root,f.source,v3)&&v3.canonical.find("version = 3")!=std::string::npos);SceneFramework::WorldValue value;JET_CHECK(SceneFramework::DecodeWorldValue({v3.body.data(),v3.body.size()},value));SceneFramework::LevelDocument level;JET_CHECK(SceneFramework::DecodeLevelDocument(value,level));JET_CHECK(level.dependencyCount==2&&level.viewpoint.component=="camera");
    auto rootV4=f.root/"Saved/starter_v4";std::filesystem::create_directories(rootV4);Host::SourceDocument s4;
    JET_CHECK(Host::CreateStarter(rootV4,mesh,material,4));JET_CHECK(Host::ReadSource(rootV4,f.source,s4)&&s4.canonical.find("version = 4")!=std::string::npos);
    SceneFramework::WorldValue value4;JET_CHECK(SceneFramework::DecodeWorldValue({s4.body.data(),s4.body.size()},value4));SceneFramework::LevelDocument level4;JET_CHECK(SceneFramework::DecodeLevelDocument(value4,level4));JET_CHECK(level4.semanticVersion==4&&level4.dependencyCount==2&&level4.viewpoint.component=="camera");
    SceneFramework::LevelObject obj4;JET_CHECK(SceneFramework::DecodeLevelObject(level4.objects.At(1),obj4,4)&&obj4.components.Size()==1);SceneFramework::LevelComponent c4;JET_CHECK(SceneFramework::DecodeLevelComponent(obj4.components.At(0),c4)&&c4.type=="jet.mesh"&&c4.dataVersion==2);
}
JET_TEST("LevelUpgradeV3 dry run preserves preimages IDs owner data and ordered materialized visual dependencies") {
    for(unsigned version:{1u,2u}){ComponentMigrationFixture f;auto before=f.Read(f.source),meta=f.Read(f.source+".meta");auto at=before.find("version = 2");JET_CHECK(at!=std::string::npos);before.replace(at,11,"version = "+std::to_string(version));if(version==1){auto table=toml::parse(before).table();table.erase("viewpoint");std::ostringstream formatted;formatted<<toml::toml_formatter{table};before=formatted.str();}f.Write(f.source,before);
        auto text=f.Plan();auto plan=Json(text);JET_CHECK(plan.At("SchemaVersion").UInt()==2&&plan.At("Operation").String()=="LevelUpgradeV3"&&plan.At("SourceSemanticVersion").UInt()==version&&plan.At("TargetSemanticVersion").UInt()==3);JET_CHECK(plan.At("Outputs").array.size()==1&&plan.At("Outputs").array[0].At("Before").String()==before);JET_CHECK(f.Read(f.source)==before&&f.Read(f.source+".meta")==meta);
        Host::SourceDocument source;JET_CHECK(Host::ParseSource(plan.At("Outputs").array[0].At("After").String(),Asset::AssetKind::LevelDocument,{},source));SceneFramework::WorldValue value;JET_CHECK(SceneFramework::DecodeWorldValue({source.body.data(),source.body.size()},value));SceneFramework::LevelDocument level;JET_CHECK(SceneFramework::DecodeLevelDocument(value,level));JET_CHECK(level.semanticVersion==3&&level.dependencyCount==2&&level.viewpoint.present==(version==2)&&(version==1||level.viewpoint.component=="legacy_camera"));
        for(unsigned n=0;n<level.objects.Size();++n){SceneFramework::LevelObject object;JET_CHECK(SceneFramework::DecodeLevelObject(level.objects.At(n),object,3));JET_CHECK(before.find(Asset::ToString(object.localId))!=std::string::npos&&object.components.Size()==(version==1&&n==0?0u:1u));}
        auto receipt=f.Receipt(text);JET_CHECK(Host::ApplyComponentMigration(f.root,text,receipt,f.root/"Saved/upgrade/journal.json"));JET_CHECK(f.Read(f.source+".meta")==meta&&Host::ValidateProject(f.root));std::string ignored;JET_CHECK(!Host::PlanComponentMigration(f.root,f.source,ignored));
    }
}
JET_TEST("LevelUpgradeV3 rejects cross operation plans receipts journals and tampered after images") {
    ComponentMigrationFixture f;auto text=f.Plan(),receipt=f.Receipt(text);auto journal=f.root/"Saved/upgrade/journal.json";JET_CHECK(!Host::ApplyMigration(f.root,text,receipt,journal));JET_CHECK(!Host::ApplyComponentMigration(f.root,text,f.MigrationFixture::Receipt(text),journal));
    auto tampered=Json(text);tampered.table["Outputs"].array[0].table["After"].text+="\n# tampered\n";tampered.table["Outputs"].array[0].table["AfterHash"].text=Digest(tampered.table["Outputs"].array[0].At("After").String());auto changed=J::Serialize(tampered);JET_CHECK(!Host::ApplyComponentMigration(f.root,changed,f.Receipt(changed),journal));
    MigrationFixture old;auto oldPlan=old.Plan();JET_CHECK(!Host::ApplyComponentMigration(old.root,oldPlan,old.Receipt(oldPlan),old.root/"Saved/upgrade/journal.json"));JET_CHECK(!Host::ApplyMigration(old.root,oldPlan,old.Receipt(oldPlan),old.root/"Saved/old/journal.json",1));JET_CHECK(!Host::RecoverComponentMigration(old.root,old.root/"Saved/old/journal.json",false));
    JET_CHECK(!Host::ApplyComponentMigration(f.root,text,receipt,journal,1));JET_CHECK(!Host::RecoverMigration(f.root,journal,false));auto saved=f.Read("Saved/upgrade/journal.json");auto state=Json(saved);state.table["Validation"].text=f.MigrationFixture::Receipt(text);f.Write("Saved/upgrade/journal.json",J::Serialize(state));JET_CHECK(!Host::RecoverComponentMigration(f.root,journal,false)&&!Host::RecoverComponentMigration(f.root,journal,true));f.Write("Saved/upgrade/journal.json",saved);JET_CHECK(Host::RecoverComponentMigration(f.root,journal,false));JET_CHECK(!Host::RecoverComponentMigration(f.root,journal,true));
}
JET_TEST("LevelUpgradeV3 resume rollback and preimage conflicts preserve user work") {
    ComponentMigrationFixture f;auto text=f.Plan(),receipt=f.Receipt(text),before=f.Read(f.source);auto journal=f.root/"Saved/upgrade/journal.json";
    f.Write(f.source,before+"\n# authored edit\n");JET_CHECK(!Host::ApplyComponentMigration(f.root,text,receipt,journal));JET_CHECK(f.Read(f.source)==before+"\n# authored edit\n");f.Write(f.source,before);
    JET_CHECK(!Host::ApplyComponentMigration(f.root,text,receipt,journal,1));auto after=f.Read(f.source);f.Write(f.source,after+"\n# concurrent edit\n");JET_CHECK(!Host::RecoverComponentMigration(f.root,journal,false));JET_CHECK(!Host::RecoverComponentMigration(f.root,journal,true));JET_CHECK(f.Read(f.source)==after+"\n# concurrent edit\n");f.Write(f.source,after);JET_CHECK(Host::RecoverComponentMigration(f.root,journal,true));JET_CHECK(f.Read(f.source)==before);
    ComponentMigrationFixture other;text=other.Plan();receipt=other.Receipt(text);journal=other.root/"Saved/upgrade/journal.json";JET_CHECK(!Host::ApplyComponentMigration(other.root,text,receipt,journal,1));other.Write("Config/DefaultEngine.ini",other.Read("Config/DefaultEngine.ini")+"\n# retained user edit\n");JET_CHECK(!Host::RecoverComponentMigration(other.root,journal,false));JET_CHECK(Host::RecoverComponentMigration(other.root,journal,true));JET_CHECK(other.Read("Config/DefaultEngine.ini").find("# retained user edit")!=std::string::npos);
}
JET_TEST("LevelUpgradeV3 rejects reserved conversion key conflicts before publication") {
    for(auto key:{"legacy_visual","legacy_camera"}){ComponentMigrationFixture f;f.Write(f.source,f.Read(f.source)+"\n[[objects.components]]\nkey='"+key+"'\ntype='jet.scene'\ndataVersion=1\n[objects.components.data]\n");auto before=f.Read(f.source);std::string ignored;JET_CHECK(!Host::PlanComponentMigration(f.root,f.source,ignored));JET_CHECK(f.Read(f.source)==before);}
}

JET_TEST("LevelUpgradeV3 preserves explicit dependency order custom owner data and opening references while deduplicating inferred visuals") {
    ComponentMigrationFixture f;auto table=toml::parse(f.Read(f.source)).table();const std::string mesh="71b70d5a-30b8-49dc-bb48-97cc3c300001",material="71b70d5a-30b8-49dc-bb48-97cc3c300003";
    table.insert_or_assign("dependencies",toml::array{material});table.insert_or_assign("initialStreamingLevels",toml::array{"Content/Levels/A.jetlevel"});auto* objects=table["objects"].as_array();auto& first=*(*objects)[0].as_table();first.insert_or_assign("type","project.custom_owner");first.insert_or_assign("data",toml::table{{"precise",0.10000000000000002},{"label","preserved"}});auto duplicate=*(*objects)[1].as_table();duplicate.insert_or_assign("id","79c77b44-ef79-4b40-a42a-5c1d29b9000a");objects->push_back(std::move(duplicate));std::ostringstream text;text<<toml::toml_formatter{table};f.Write(f.source,text.str());
    auto plan=Json(f.Plan());auto after=toml::parse(plan.At("Outputs").array[0].At("After").String()).table();auto* deps=after["dependencies"].as_array();JET_CHECK(deps&&deps->size()==2&&(*deps)[0].value<std::string>()==material&&(*deps)[1].value<std::string>()==mesh);JET_CHECK(after["initialStreamingLevels"][0].value<std::string>()=="Content/Levels/A.jetlevel");JET_CHECK(after["objects"][0]["data"]["precise"].value<double>()==0.10000000000000002&&after["objects"][0]["data"]["label"].value<std::string>()=="preserved");
}
JET_TEST("WorldLevelCooker validates v4 jet.mesh v2 used slot defaults, overrides, and rejects bad slots/legacy meshes while preserving v3 output") {
    const char* fixEnv=std::getenv("JETENGINE_COOKED_FIXTURES");
    const std::filesystem::path fixRoot=fixEnv?fixEnv:"DerivedData/CookedFixtures";
    std::ifstream idx(fixRoot/"MeshSections/index.txt");JET_CHECK(idx.good());
    auto work=std::filesystem::temp_directory_path()/("jet-cook-v4-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{work};
    const auto techRoot=work/"Intermediate/tech",cookedBase=techRoot/"Cooked";
    std::filesystem::create_directories(cookedBase/"MeshSections");
    struct Item {std::string p,id,k,d;unsigned kind=0;std::uint64_t sz=0;std::vector<std::uint8_t> bytes;std::vector<std::string> deps;};
    std::vector<Item> items;
    std::string p,id,k,d;unsigned kind=0;std::uint64_t sz=0;
    std::string meshValidId,matCId,legacyMeshId;
    while(idx>>p>>kind>>id>>k>>d>>sz){
        if(p!="MeshSections/tex_a.jec"&&p!="MeshSections/tex_b.jec"&&p!="MeshSections/mat_a.jec"&&p!="MeshSections/mat_b.jec"&&p!="MeshSections/mat_c.jec"&&p!="MeshSections/mat_unused.jec"&&p!="MeshSections/mesh_valid.jec")continue;
        std::ifstream in(fixRoot/p,std::ios::binary);JET_CHECK(in.good());
        std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),{});
        std::filesystem::create_directories((cookedBase/p).parent_path());
        std::ofstream out(cookedBase/p,std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
        Asset::CookedPayloadDesc desc{};JET_CHECK(SceneFramework::CanonicalId(id,desc.id)&&Asset::TryParseContentKey(k,desc.key)&&Asset::TryParseContentKey(d,desc.digest));
        desc.kind=static_cast<Asset::AssetKind>(kind);desc.byteSize=bytes.size();
        Asset::CookedPayloadView view{};JET_CHECK(Asset::ValidateCookedPayload({bytes.data(),bytes.size()},desc,{},view));
        std::vector<std::string> deps;
        if(desc.kind==Asset::AssetKind::Material){
            const auto* data=bytes.data()+view.chunks[0].offset;
            const auto count=std::uint32_t(data[12])|(std::uint32_t(data[13])<<8)|(std::uint32_t(data[14])<<16)|(std::uint32_t(data[15])<<24);
            for(std::uint32_t i=0;i<count;++i){Asset::AssetId tid{};std::copy_n(data+48+i*16,16,tid.bytes.begin());deps.push_back(Asset::ToString(tid));}
        }else if(desc.kind==Asset::AssetKind::Mesh&&view.chunkCount==5){
            for(std::uint32_t i=0;i<view.chunks[4].count;++i){Asset::AssetId mid{};std::copy_n(bytes.data()+view.chunks[4].offset+std::size_t(i)*48,16,mid.bytes.begin());deps.push_back(Asset::ToString(mid));}
        }
        if(p=="MeshSections/mesh_valid.jec")meshValidId=id;
        if(p=="MeshSections/mat_c.jec")matCId=id;
        items.push_back({std::string("Cooked/")+p,id,k,d,kind,sz,std::move(bytes),std::move(deps)});
    }
    // Also grab a legacy JETCOOK1 mesh from root index.txt for negative test (v2 rejects JETCOOK1).
    {
        std::ifstream rIdx(fixRoot/"index.txt");
        std::string rp,rid,rk,rd;unsigned rkind=0;std::uint64_t rsz=0;
        while(rIdx>>rp>>rkind>>rid>>rk>>rd>>rsz){
            if(rkind==1&&legacyMeshId.empty()){
                std::ifstream in(fixRoot/rp,std::ios::binary);std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),{});
                std::filesystem::create_directories((cookedBase/rp).parent_path());
                std::ofstream out(cookedBase/rp,std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
                legacyMeshId=rid;items.push_back({std::string("Cooked/")+rp,rid,rk,rd,rkind,rsz,std::move(bytes),{}});break;
            }
        }
    }
    JET_CHECK(!meshValidId.empty()&&!matCId.empty()&&!legacyMeshId.empty());
    std::string man="{\"SchemaVersion\":1,\"Shaders\":[],\"Assets\":[";
    for(std::size_t i=0;i<items.size();++i){
        const auto& it=items[i];if(i)man+=",";
        man+="{\"Id\":\""+it.id+"\",\"Kind\":"+std::to_string(it.kind)+",\"Key\":\""+it.k+"\",\"Digest\":\""+it.d+"\",\"Path\":\""+it.p+"\",\"ByteSize\":"+std::to_string(it.sz)+",\"Dependencies\":[";
        for(std::size_t j=0;j<it.deps.size();++j){if(j)man+=",";man+="\""+it.deps[j]+"\"";}
        man+="]}";
    }
    man+="]}";
    const auto manPath=techRoot/"manifest.json";
    JET_CHECK(Host::WriteChanged(manPath,man));

    const auto proj=work/"Proj";std::filesystem::create_directories(proj/"Content/Levels");std::filesystem::create_directories(proj/"Config");
    JET_CHECK(Host::WriteChanged(proj/"Project.psd1","@{SchemaVersion=3;AdditionalLevelRoots=@()}"));
    JET_CHECK(Host::WriteChanged(proj/"Config/DefaultEngine.ini","[Levels]\nGameDefaultLevel=Content/Levels/Main.jetlevel\n"));
    JET_CHECK(Host::WriteChanged(proj/"Content/Levels/Main.jetlevel.meta","format='jetasset'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90901'\nkind='level'\n"));
    const std::string camObj="[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90902'\ntype='jet.scene.object'\ndataVersion=1\nname='Cam'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,0]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n[[objects.components]]\nkey='camera'\ntype='jet.camera'\ndataVersion=1\n[objects.components.data]\nverticalFovRadians=1.0\nnearPlane=0.1\nfarPlane=1000.0\n";
    auto makeMain=[&](const std::string& deps,const std::string& meshRef,const std::string& slotKey){
        return "format='jetlevel'\nversion=4\nname='Main'\ndependencies="+deps+"\n"+camObj+
            "[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90903'\ntype='jet.scene.object'\ndataVersion=1\nname='Shell'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,3]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n[[objects.components]]\nkey='shell'\ntype='jet.mesh'\ndataVersion=2\n[objects.components.data]\nmesh='"+meshRef+"'\nvisible=true\n[objects.components.data.materials]\n"+slotKey+"='"+matCId+"'\n[viewpoint]\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90902'\ncomponent='camera'\n";
    };
    JET_CHECK(Host::WriteChanged(proj/"Content/Levels/Main.jetlevel",makeMain("['"+meshValidId+"','"+matCId+"']",meshValidId,"accent_trim")));
    const auto outA=work/"Saved/cookA",outB=work/"Saved/cookB";
    JET_CHECK(Host::CookProject(proj,"Windows",manPath,outA));
    JET_CHECK(Host::CookProject(proj,"Windows",manPath,outB));
    std::string manA,manB;JET_CHECK(Host::ReadText(outA/"manifest.json",manA)&&Host::ReadText(outB/"manifest.json",manB)&&manA==manB);
    auto parsedMan=Json(manA);bool sawLevel=false;
    for(const auto& a:parsedMan.At("Assets").array){
        if(a.At("Id").String()=="79c77b44-ef79-4b40-a42a-5c1d29b90901"){
            sawLevel=true;JET_CHECK(a.At("Kind").UInt()==5);
            std::ifstream lin(outA/a.At("Path").String(),std::ios::binary);std::vector<std::uint8_t> lb((std::istreambuf_iterator<char>(lin)),{});
            Asset::CookedPayloadDesc ldesc{};Asset::CookedPayloadView lview{};
            JET_CHECK(SceneFramework::CanonicalId(a.At("Id").String(),ldesc.id)&&Asset::TryParseContentKey(a.At("Key").String(),ldesc.key)&&Asset::TryParseContentKey(a.At("Digest").String(),ldesc.digest));
            ldesc.kind=Asset::AssetKind::LevelDocument;ldesc.byteSize=a.At("ByteSize").UInt();
            JET_CHECK(Asset::ValidateCookedPayload({lb.data(),lb.size()},ldesc,{},lview));
            SceneFramework::WorldValue wv{};JET_CHECK(SceneFramework::DecodeWorldValue({lb.data()+lview.chunks[0].offset,static_cast<std::size_t>(lview.chunks[0].length)},wv));
            SceneFramework::LevelDocument ld{};JET_CHECK(SceneFramework::DecodeLevelDocument(wv,ld)&&ld.semanticVersion==4);
        }
    }
    JET_CHECK(sawLevel);

    // Negative cases: missing override dep, unknown slot key, legacy JETCOOK1 mesh on jet.mesh v2
    JET_CHECK(Host::WriteChanged(proj/"Content/Levels/Main.jetlevel",makeMain("['"+meshValidId+"']",meshValidId,"accent_trim")));
    JET_CHECK(!Host::CookProject(proj,"Windows",manPath,work/"Saved/badDep"));
    JET_CHECK(Host::WriteChanged(proj/"Content/Levels/Main.jetlevel",makeMain("['"+meshValidId+"','"+matCId+"']",meshValidId,"unknown_slot")));
    JET_CHECK(!Host::CookProject(proj,"Windows",manPath,work/"Saved/badSlot"));
    JET_CHECK(Host::WriteChanged(proj/"Content/Levels/Main.jetlevel",makeMain("['"+legacyMeshId+"','"+matCId+"']",legacyMeshId,"accent_trim")));
    JET_CHECK(!Host::CookProject(proj,"Windows",manPath,work/"Saved/badLegacyMesh"));

    // Preserve v3 cook output intact
    JET_CHECK(Host::WriteChanged(proj/"Content/Levels/Main.jetlevel","format='jetlevel'\nversion=3\nname='Main'\ndependencies=['"+legacyMeshId+"','"+matCId+"']\n"+camObj+"[[objects]]\nid='79c77b44-ef79-4b40-a42a-5c1d29b90903'\ntype='jet.scene.object'\ndataVersion=1\nname='V3'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation=[0,0,3]\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n[[objects.components]]\nkey='body'\ntype='jet.mesh'\ndataVersion=1\n[objects.components.data]\nmesh='"+legacyMeshId+"'\nmaterial='"+matCId+"'\n[viewpoint]\nobject='79c77b44-ef79-4b40-a42a-5c1d29b90902'\ncomponent='camera'\n"));
    JET_CHECK(Host::CookProject(proj,"Windows",manPath,work/"Saved/cookV3"));
}
