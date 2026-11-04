#include "WorldLevelCooker.h"
#include <iostream>
#include <map>
#include <set>
using namespace JetEngine;
int main(int argc,char** argv){
    using namespace SceneFramework::Host;
    try{
        if(argc<2)throw std::runtime_error("expected create-starter/new-level/duplicate/move/validate/canonicalize/cook");std::string command=argv[1];
        std::map<std::string,std::string> args;for(int i=2;i<argc;i+=2){if(i+1==argc||std::string_view(argv[i]).substr(0,2)!="--"||!args.emplace(argv[i],argv[i+1]).second)throw std::runtime_error("invalid/duplicate CLI argument");}
        std::set<std::string> allowed={"--project-root"};if(command=="create-starter"){allowed.insert("--mesh-id");allowed.insert("--material-id");}else if(command=="new-level"){allowed.insert("--path");allowed.insert("--name");}else if(command=="duplicate"||command=="move"){allowed.insert("--source");allowed.insert("--destination");}else if(command=="canonicalize")allowed.insert("--path");else if(command=="cook"){allowed.insert("--platform");allowed.insert("--asset-manifest");allowed.insert("--out");}else if(command!="validate")throw std::runtime_error("unknown command");
        if(args.size()!=allowed.size())throw std::runtime_error("missing/unknown CLI argument");for(auto& pair:args)if(!allowed.count(pair.first)||pair.second.empty())throw std::runtime_error("unknown/empty CLI argument");
        auto root=std::filesystem::weakly_canonical(args.at("--project-root"));if(!std::filesystem::is_directory(root))throw std::runtime_error("project root directory missing");auto result=Core::RuntimeResult::Success();
        if(command=="validate")result=ValidateProject(root);
        else if(command=="new-level")result=NewLevel(root,args.at("--path"),args.at("--name"));
        else if(command=="canonicalize")result=Canonicalize(root,args.at("--path"));
        else if(command=="duplicate")result=Duplicate(root,args.at("--source"),args.at("--destination"));
        else if(command=="move")result=Move(root,args.at("--source"),args.at("--destination"));
        else if(command=="create-starter"){Asset::AssetId mesh,material;if(!SceneFramework::CanonicalId(args.at("--mesh-id"),mesh)||!SceneFramework::CanonicalId(args.at("--material-id"),material))throw std::runtime_error("invalid mesh/material UUID");result=CreateStarter(root,mesh,material);}
        else {auto output=std::filesystem::weakly_canonical(args.at("--out"));bool ignored=false;for(const auto& part:output)if(part=="Intermediate"||part=="DerivedData"||part=="Saved")ignored=true;if(!ignored)throw std::runtime_error("cook output requires Intermediate/DerivedData/Saved root");result=CookProject(root,args.at("--platform"),args.at("--asset-manifest"),output);}
        if(!result){std::cerr<<"[WorldLevelTool."<<command<<"] "<<root.generic_string()<<": "<<result.Stage()<<": "<<result.Message()<<'\n';return 2;}std::cout<<"WorldLevelTool "<<command<<" succeeded\n";return 0;
    }catch(const std::exception& e){std::cerr<<"[WorldLevelTool.DataInvalid] "<<e.what()<<'\n';return 2;}
}
