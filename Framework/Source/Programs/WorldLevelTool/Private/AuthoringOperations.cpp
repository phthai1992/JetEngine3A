#include "AuthoringOperations.h"
#include "HostFilePath.h"
#include <toml++/toml.hpp>
#include <fstream>
#include <random>
#include <sstream>
#include <cstring>
#include <algorithm>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif
namespace JetEngine::SceneFramework::Host {
namespace fs=std::filesystem;
namespace {
Asset::AssetKind Kind(std::string_view path){return path.size()>=9&&path.substr(path.size()-9)==".jetworld"?Asset::AssetKind::WorldDocument:Asset::AssetKind::LevelDocument;}
bool Extension(std::string_view p){return (p.size()>=9&&(p.substr(p.size()-9)==".jetworld"||p.substr(p.size()-9)==".jetlevel"));}
Asset::AssetId NewId(){std::random_device random;Asset::AssetId id;for(auto& b:id.bytes)b=static_cast<std::uint8_t>(random());id.bytes[6]=(id.bytes[6]&15)|64;id.bytes[8]=(id.bytes[8]&63)|128;return id;}
std::string Meta(Asset::AssetId id,Asset::AssetKind kind){return "format = 'jetasset'\nversion = 1\nassetId = '"+Asset::ToString(id)+"'\nkind = '"+(kind==Asset::AssetKind::WorldDocument?"world":"level")+"'\n";}
std::string Format(const toml::table& table){std::ostringstream out;out<<toml::toml_formatter{table}<<'\n';return out.str();}
Core::RuntimeResult Pair(const fs::path& root,std::string_view relative,std::string_view source,Asset::AssetId id){
    if(!Extension(relative))return DocumentError("Document extension");fs::path path;auto r=CheckedPath(root,relative,path);if(!r)return r;if(fs::exists(path)||fs::exists(SidecarPath(path)))return DocumentError("Destination exists; refusing overwrite");
    SourceDocument parsed;r=ParseSource(source,Kind(relative),[&](auto p,auto& asset){return ReadIdentity(root,p,Asset::AssetKind::LevelDocument,asset);},parsed);if(!r)return r;
    r=WriteChanged(path,parsed.canonical,true);if(!r)return r;
    // The sidecar is the new pair's commit marker. An interrupted source-only
    // publication is diagnosed by every scan/read; no identity is fabricated.
    return WriteChanged(SidecarPath(path),Meta(id,Kind(relative)),true);
}
}
Core::RuntimeResult WriteChanged(const fs::path& path,std::string_view bytes,bool noOverwrite){
    if(noOverwrite&&fs::exists(path))return DocumentError("Destination exists; refusing overwrite");
    if(fs::is_regular_file(HostFilePath(path))&&fs::file_size(HostFilePath(path))==bytes.size()){std::ifstream input(HostFilePath(path),std::ios::binary);std::array<char,4096> chunk{};std::size_t at=0;bool same=true;while(at<bytes.size()){auto n=std::min(chunk.size(),bytes.size()-at);if(!input.read(chunk.data(),static_cast<std::streamsize>(n))||std::memcmp(chunk.data(),bytes.data()+at,n)){same=false;break;}at+=n;}if(same)return Core::RuntimeResult::Success();}
    std::error_code ec;fs::create_directories(HostFilePath(path.parent_path()),ec);if(ec)return DocumentError("Create output directory",Core::RuntimeResultCode::IoFailure);
    auto temporary=path;temporary+="."+Asset::ToString(NewId())+".tmp";{std::ofstream file(HostFilePath(temporary),std::ios::binary|std::ios::trunc);file.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));file.flush();if(!file)return DocumentError("Write temporary output",Core::RuntimeResultCode::IoFailure);}
    // The host publishes a complete file with one namespace replacement.
#if defined(_WIN32)
    DWORD flags=MOVEFILE_WRITE_THROUGH;if(!noOverwrite)flags|=MOVEFILE_REPLACE_EXISTING;
    if(!MoveFileExW(HostFilePath(temporary).c_str(),HostFilePath(path).c_str(),flags)){fs::remove(temporary,ec);return DocumentError("Atomic output publication",Core::RuntimeResultCode::IoFailure);}
#else
    if(noOverwrite&&fs::exists(path)){fs::remove(temporary,ec);return DocumentError("Destination exists; refusing overwrite");}
    fs::rename(temporary,path,ec);if(ec)return DocumentError("Atomic output publication",Core::RuntimeResultCode::IoFailure);
#endif
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult ReadSource(const fs::path& root,std::string_view relative,SourceDocument& out){fs::path path;auto r=CheckedPath(root,relative,path);if(!r)return r;Asset::AssetId id;r=ReadIdentity(root,relative,Kind(relative),id);if(!r)return r;std::string text;r=ReadText(path,text);if(!r)return r;return ParseSource(text,Kind(relative),[&](auto p,auto& asset){return ReadIdentity(root,p,Asset::AssetKind::LevelDocument,asset);},out);}
Core::RuntimeResult NewLevel(const fs::path& root,std::string_view path,std::string_view name){if(path.size()<9||path.substr(path.size()-9)!=".jetlevel"||name.empty()||name.size()>128||!ValidUtf8(name))return DocumentError("New Level path/name");toml::table table{{"format","jetlevel"},{"version",1},{"name",std::string(name)},{"dependencies",toml::array{}},{"objects",toml::array{}}};return Pair(root,path,Format(table),NewId());}
Core::RuntimeResult Canonicalize(const fs::path& root,std::string_view path){SourceDocument source;auto r=ReadSource(root,path,source);if(!r)return r;fs::path destination;r=CheckedPath(root,path,destination);if(!r)return r;return WriteChanged(destination,source.canonical);}
Core::RuntimeResult Duplicate(const fs::path& root,std::string_view source,std::string_view destination){if(Kind(source)!=Kind(destination))return DocumentError("Duplicate document kind");SourceDocument parsed;auto r=ReadSource(root,source,parsed);if(!r)return r;return Pair(root,destination,parsed.canonical,NewId());}
Core::RuntimeResult ValidateProject(const fs::path& root,std::vector<SourceEntry>* entries,StartupConfig* config){
    std::vector<SourceEntry> sources;auto r=ScanSources(root,sources);if(!r)return r;for(const auto& entry:sources){SourceDocument parsed;r=ReadSource(root,entry.path,parsed);if(!r)return DocumentError(entry.path+": "+r.Message(),r.Code());}
    fs::path ini;r=CheckedPath(root,"Config/DefaultEngine.ini",ini,false);if(!r)return r;std::string text;r=ReadText(ini,text);if(!r)return r;StartupConfig startup;r=ParseStartupConfig(text,startup);if(!r)return r;Asset::AssetId id;r=ReadIdentity(root,startup.gameDefaultWorld,Asset::AssetKind::WorldDocument,id);if(!r)return DocumentError("GameDefaultWorld "+startup.gameDefaultWorld+": "+r.Message(),r.Code());if(!startup.editorStartupWorld.empty()){r=ReadIdentity(root,startup.editorStartupWorld,Asset::AssetKind::WorldDocument,id);if(!r)return r;}
    if(entries)*entries=std::move(sources);if(config)*config=std::move(startup);return Core::RuntimeResult::Success();
}
Core::RuntimeResult Move(const fs::path& root,std::string_view source,std::string_view destination){
    if(Kind(source)!=Kind(destination)||!Extension(destination))return DocumentError("Move document kind");fs::path from,to;auto r=CheckedPath(root,source,from);if(!r)return r;r=CheckedPath(root,destination,to);if(!r)return r;
    if(fs::exists(to)||fs::exists(SidecarPath(to)))return DocumentError("Move destination exists");Asset::AssetId id;r=ReadIdentity(root,source,Kind(source),id);if(!r)return r;SourceDocument parsed;r=ReadSource(root,source,parsed);if(!r)return r;
    std::vector<SourceEntry> entries;r=ScanSources(root,entries);if(!r)return r;
    struct Edit {fs::path path;std::string before,after;};std::vector<Edit> edits;
    for(const auto& entry:entries){if(entry.kind!=Asset::AssetKind::WorldDocument)continue;SourceDocument validWorld;r=ReadSource(root,entry.path,validWorld);if(!r)return r;std::string text;r=ReadText(root/entry.path,text);if(!r)return r;auto toml=toml::parse(text);if(!toml)return DocumentError("Move referencer TOML");auto& table=toml.table();bool changed=false;
        if(table["persistentLevel"].value<std::string>()==source){table.insert_or_assign("persistentLevel",std::string(destination));changed=true;}
        if(auto* levels=table["levels"].as_array())for(auto& slot:*levels)if(auto* t=slot.as_table())if((*t)["asset"].value<std::string>()==source){t->insert_or_assign("asset",std::string(destination));changed=true;}
        if(changed)edits.push_back({root/entry.path,text,Format(table)});
    }
    auto ini=root/"Config/DefaultEngine.ini";if(fs::exists(ini)){std::string text;r=ReadText(ini,text);if(!r)return r;StartupConfig c;r=ParseStartupConfig(text,c);if(!r)return r;bool changed=false;if(c.gameDefaultWorld==source){c.gameDefaultWorld=destination;changed=true;}if(c.editorStartupWorld==source){c.editorStartupWorld=destination;changed=true;}if(changed)edits.push_back({ini,text,"[Worlds]\nGameDefaultWorld="+c.gameDefaultWorld+"\n"+(c.editorStartupWorld.empty()?"":"EditorStartupWorld="+c.editorStartupWorld+"\n")});}
    auto metadata=root/"Project.psd1";if(Kind(source)==Asset::AssetKind::WorldDocument&&fs::exists(metadata)){
        std::string before;r=ReadText(metadata,before);if(!r)return r;std::vector<std::string> roots;std::size_t begin=0,length=0;r=ParseAdditionalWorldRoots(before,roots,begin,length);if(!r)return r;bool changed=false;
        for(auto& path:roots)if(path==source){path=destination;changed=true;}
        if(changed){std::string literal="@(";for(std::size_t i=0;i<roots.size();++i){if(i)literal+=", ";literal+='\'';for(char c:roots[i]){literal+=c;if(c=='\'')literal+='\'';}literal+='\'';}literal+=')';auto after=before;after.replace(begin,length,literal);edits.push_back({metadata,before,after});}
    }
    fs::create_directories(to.parent_path());std::error_code ec;fs::rename(from,to,ec);if(ec)return DocumentError("Move source",Core::RuntimeResultCode::IoFailure);fs::rename(SidecarPath(from),SidecarPath(to),ec);if(ec){std::error_code ignored;fs::rename(to,from,ignored);return DocumentError("Move sidecar",Core::RuntimeResultCode::IoFailure);}
    std::size_t done=0;for(;done<edits.size();++done){r=WriteChanged(edits[done].path,edits[done].after);if(!r)break;}
    if(!r){while(done){--done;(void)WriteChanged(edits[done].path,edits[done].before);}fs::rename(to,from,ec);fs::rename(SidecarPath(to),SidecarPath(from),ec);return r;}return Core::RuntimeResult::Success();
}
Core::RuntimeResult CreateStarter(const fs::path& root,Asset::AssetId mesh,Asset::AssetId material){
    if(!mesh.IsValid()||!material.IsValid()||mesh==material)return DocumentError("Starter project mesh/material IDs");
    for(auto path:{"Config/DefaultEngine.ini","Content/Worlds/Default.jetworld","Content/Levels/Common.jetlevel","Content/Levels/RoomA.jetlevel","Content/Levels/RoomB.jetlevel"})if(fs::exists(root/path)||fs::exists(SidecarPath(root/path)))return DocumentError("Starter destination exists; refusing overwrite");
    auto camera=NewId();auto object=NewId();auto base=[](const char* name){return std::string("format='jetlevel'\nversion=1\nname='")+name+"'\ndependencies=[]\n";};
    auto objectText=[](Asset::AssetId id,const char* name,const char* translation){return "[[objects]]\nid='"+Asset::ToString(id)+"'\ntype='jet.scene.object'\ndataVersion=1\nname='"+name+"'\nupdateEnabled=false\nvisible=true\n[objects.transform]\ntranslation="+translation+"\nrotation=[0,0,0,1]\nscale=[1,1,1]\n[objects.data]\n";};
    auto r=Pair(root,"Content/Levels/Common.jetlevel",base("Common")+objectText(camera,"MainCamera","[0,0,0]"),NewId());if(!r)return r;
    auto room=base("RoomA")+objectText(object,"Starter","[0,0,3]")+"[objects.visual]\nmesh='"+Asset::ToString(mesh)+"'\nmaterial='"+Asset::ToString(material)+"'\n";r=Pair(root,"Content/Levels/RoomA.jetlevel",room,NewId());if(!r)return r;
    r=NewLevel(root,"Content/Levels/RoomB.jetlevel","RoomB");if(!r)return r;
    auto world="format='jetworld'\nversion=1\nname='Default'\npersistentLevel='Content/Levels/Common.jetlevel'\n[[levels]]\nkey='room_a'\nasset='Content/Levels/RoomA.jetlevel'\nstartup='active'\n[[levels]]\nkey='room_b'\nasset='Content/Levels/RoomB.jetlevel'\nstartup='unloaded'\n[viewpoint]\nlevel='persistent'\nobject='"+Asset::ToString(camera)+"'\nverticalFovRadians=1.0\nnearPlane=0.1\nfarPlane=1000.0\n";
    r=Pair(root,"Content/Worlds/Default.jetworld",world,NewId());if(!r)return r;return WriteChanged(root/"Config/DefaultEngine.ini","[Worlds]\nGameDefaultWorld=Content/Worlds/Default.jetworld\nEditorStartupWorld=Content/Worlds/Default.jetworld\n");
}
}
