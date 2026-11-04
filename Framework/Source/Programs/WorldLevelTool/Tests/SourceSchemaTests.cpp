#include "SourceDocumentParser.h"
#include "StartupConfigParser.h"
#include "TestFramework.h"
using namespace JetEngine;
namespace Host=SceneFramework::Host;
JET_TEST("Source schema accepts empty Level and rejects unknown fields before publication") {
    Host::SourceDocument out;
    const std::string valid="format='jetlevel'\nversion=1\nname='Empty'\ndependencies=[]\nobjects=[]\n";
    JET_CHECK(Host::ParseSource(valid,Asset::AssetKind::LevelDocument,{},out));
    auto original=out.body;
    JET_CHECK(!Host::ParseSource(valid+"unexpected=1\n",Asset::AssetKind::LevelDocument,{},out));
    JET_CHECK(out.body==original);
    JET_CHECK(!Host::ParseSource(valid+"name='Duplicate'\n",Asset::AssetKind::LevelDocument,{},out));
    JET_CHECK(!Host::ParseSource("format='jetlevel'\nversion=2\nname='X'\ndependencies=[]\nobjects=[]",Asset::AssetKind::LevelDocument,{},out));
}
JET_TEST("Startup INI rejects duplicate unknown missing and nonportable selections") {
    Host::StartupConfig config;
    JET_CHECK(Host::ParseStartupConfig("; comment\r\n[Worlds]\r\nGameDefaultWorld = Content/Worlds/Default.jetworld\r\n",config));
    JET_CHECK(config.gameDefaultWorld=="Content/Worlds/Default.jetworld");
    for(const auto* text:{"[Worlds]\n", "[Worlds]\nGameDefaultWorld=../escape.jetworld", "[Worlds]\nGameDefaultWorld=C:/escape", "[Worlds]\nGameDefaultWorld=Content/a.jetworld\nGameDefaultWorld=Content/b.jetworld", "[Worlds]\nGameDefaultWorld=Content/a.jetworld\nUnknown=x", "[Other]\nGameDefaultWorld=Content/a.jetworld"}) {
        JET_CHECK(!Host::ParseStartupConfig(text,config));
        JET_CHECK(config.gameDefaultWorld=="Content/Worlds/Default.jetworld");
    }
    for(const auto* path:{"Content/../x", "Content//a.jetworld", "C:/x", "/Content/x", "Content/CON.jetworld", "Content/a\\b", "Content/a. ", "Content/./x"})JET_CHECK(!Host::PortableSourcePath(path));
}
JET_TEST("Sidecars require exact canonical nonzero identity and matching kind") {
    Asset::AssetId id;
    const std::string meta="format='jetasset'\nversion=1\nassetId='79c77b44-ef79-4b40-a42a-5c1d29b90001'\nkind='world'\n";
    JET_CHECK(Host::ParseSidecar(meta,Asset::AssetKind::WorldDocument,id));auto old=id;
    JET_CHECK(!Host::ParseSidecar(meta,Asset::AssetKind::LevelDocument,id));JET_CHECK(id==old);
    JET_CHECK(!Host::ParseSidecar(meta+"other=1",Asset::AssetKind::WorldDocument,id));
}
JET_TEST("World schema caps declared slots and four required initial populations") {
    auto resolve=[](std::string_view path,Asset::AssetId& id){id={};id.bytes[0]=1;id.bytes[15]=static_cast<std::uint8_t>(path.back());return Core::RuntimeResult::Success();};
    std::string text="format='jetworld'\nversion=1\nname='World'\npersistentLevel='Content/Levels/P0'\n";
    Host::SourceDocument out;
    for(int i=1;i<=15;++i){text+="[[levels]]\nkey='slot_"+std::to_string(i)+"'\nasset='Content/Levels/P"+std::to_string(i)+"'\nstartup='unloaded'\n";}
    // Distinct fixture IDs, including two-digit paths.
    auto unique=[](std::string_view path,Asset::AssetId& id){id={};id.bytes[0]=1;id.bytes[15]=static_cast<std::uint8_t>(std::stoi(std::string(path.substr(path.find_last_of('P')+1)))+1);return Core::RuntimeResult::Success();};
    JET_CHECK(Host::ParseSource(text,Asset::AssetKind::WorldDocument,unique,out));
    JET_CHECK(!Host::ParseSource(text+"[[levels]]\nkey='overflow'\nasset='Content/Levels/P16'\nstartup='unloaded'\n",Asset::AssetKind::WorldDocument,unique,out));
    text="format='jetworld'\nversion=1\nname='World'\npersistentLevel='Content/Levels/P0'\n";
    for(int i=1;i<=4;++i)text+="[[levels]]\nkey='slot_"+std::to_string(i)+"'\nasset='Content/Levels/P"+std::to_string(i)+"'\nstartup='active'\n";
    JET_CHECK(!Host::ParseSource(text,Asset::AssetKind::WorldDocument,unique,out));
}
JET_TEST("Host rejects nonfinite values date/time invalid UTF-8 and oversized custom tables") {
    Host::SourceDocument output;std::string base="format='jetlevel'\nversion=1\nname='Bad'\ndependencies=[]\nobjects=[]\n";
    for(auto field:{"value=nan\n","value=1979-05-27T07:32:00Z\n","value=inf\n"})JET_CHECK(!Host::ParseSource(base+field,Asset::AssetKind::LevelDocument,{},output));
    std::string bad=base+"value='";bad+=char(0xff);bad+="'";JET_CHECK(!Host::ParseSource(bad,Asset::AssetKind::LevelDocument,{},output));
    JET_CHECK(!Host::ParseSource(std::string(1024*1024+1,'a'),Asset::AssetKind::LevelDocument,{},output));
}
JET_TEST("Packaging roots are data-only top-level literals with comments quoted keys and deliberate path identity") {
    std::vector<std::string> roots;std::size_t at=0,length=0;
    JET_CHECK(Host::ParseAdditionalWorldRoots("@{ # AdditionalWorldRoots=@('Content/Bad.jetworld')\n 'AdditionalWorldRoots' = @( 'Content/Worlds/A.jetworld', # comment\n 'Content/Worlds/It''s.jetworld' )\n Other=@{AdditionalWorldRoots=@('Content/Nested.jetworld')} }",roots,at,length));
    JET_CHECK(roots.size()==2&&roots[1]=="Content/Worlds/It's.jetworld"&&length>0);
    JET_CHECK(!Host::ParseAdditionalWorldRoots("@{AdditionalWorldRoots=@($env:ROOT)}",roots,at,length));
    JET_CHECK(!Host::ParseAdditionalWorldRoots("@{AdditionalWorldRoots=@('Content/A.jetworld');additionalworldroots=@()}",roots,at,length));
}
