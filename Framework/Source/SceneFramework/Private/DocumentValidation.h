#pragma once
#include "LevelDocument.h"
#include "MeshSections.h"
#include "PlayTypes.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
namespace JetEngine::SceneFramework::Detail {
inline bool Fields(WorldValue v,std::initializer_list<std::string_view> required,std::initializer_list<std::string_view> optional={})noexcept{
    if(v.Kind()!=WorldValueKind::Table)return false;for(auto key:required)if(!v.Get(key))return false;
    for(std::uint32_t i=0;i<v.Size();++i){auto k=v.Key(i);if(std::find(required.begin(),required.end(),k)==required.end()&&std::find(optional.begin(),optional.end(),k)==optional.end())return false;}return true;
}
inline bool Text(WorldValue v,std::string_view& text,std::size_t maximum,bool empty=false)noexcept{return v.String(text)&&(empty||!text.empty())&&text.size()<=maximum;}
inline bool Id(WorldValue v,Asset::AssetId& id)noexcept{std::string_view text;return v.String(text)&&CanonicalId(text,id);}
inline bool Version(WorldValue v)noexcept{std::int64_t n=0;return v.Integer(n)&&n==1;}
inline bool Key(std::string_view text,bool type=false)noexcept{if(text.empty()||text.size()>(type?96u:64u)||text[0]<'a'||text[0]>'z')return false;for(char c:text)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||(type&&(c=='.'||c=='-'))))return false;return true;}
inline bool Float(WorldValue v,float& out)noexcept{double value;if(v.Kind()!=WorldValueKind::Number||!v.Number(value)||!std::isfinite(value)||!std::isfinite(static_cast<float>(value))||double(static_cast<float>(value))!=value)return false;out=static_cast<float>(value);return true;}
inline bool AddDependency(LevelDocument& doc,Asset::AssetId id)noexcept {for(std::uint32_t i=0;i<doc.dependencyCount;++i)if(doc.dependencies[i]==id)return true;if(doc.dependencyCount==64)return false;doc.dependencies[doc.dependencyCount++]=id;return true;}
inline bool CustomDepth(WorldValue v,unsigned depth=0)noexcept{if(depth>8)return false;if(v.Kind()==WorldValueKind::Array||v.Kind()==WorldValueKind::Table)for(std::uint32_t i=0;i<v.Size();++i)if(!CustomDepth(v.At(i),depth+1))return false;return true;}
inline Core::RuntimeResult CheckedPayload(const Asset::CookedPayloadView& candidate,Asset::AssetKind kind,Asset::CookedPayloadView& out){
    if(candidate.descriptor.kind!=kind)return DocumentError("Document envelope kind");Asset::CookedValidationLimits limits;limits.maxPayloadBytes=1024*1024;return Asset::ValidateCookedPayload(candidate.bytes,candidate.descriptor,limits,out);
}
Core::RuntimeResult ExactDependencies(const Asset::CookedPayloadView&,const Asset::ProjectContentDesc&,const Asset::AssetId*,std::size_t,Asset::AssetKind,bool includeOpening=false);
struct SectionedMeshConfig final {
    GameFramework::PlayMeshSectionsSettings settings{};
    bool visible=true;
    bool sectionsResolved=false;
};
inline bool HasCatalogKind(const Asset::ProjectContentDesc& catalog,Asset::AssetId id,Asset::AssetKind kind)noexcept{
    for(const auto& file:catalog.Files())if(file.payload.id==id)return file.payload.kind==kind;
    return false;
}
inline Core::RuntimeResult ApplyMeshSectionsToConfig(SectionedMeshConfig& cfg,const Asset::MeshSectionsView& view,const Asset::ProjectContentDesc& catalog)noexcept{
    if(view.assetId!=cfg.settings.mesh)return DocumentError("Sectioned mesh AssetId mismatch");
    if(!view.slotCount||view.slotCount>Asset::kMaxMeshSlots)return DocumentError("Sectioned mesh slot count");
    for(std::uint32_t s=0;s<view.slotCount;++s){
        if(!Asset::TryMakeMeshSlotKey(view.slots[s].key.View(),cfg.settings.slotKeys[s]))return DocumentError("Sectioned mesh slot key");
        if((view.usedSlotMask&(1u<<s))!=0u){
            if(!view.slots[s].defaultMaterial.IsValid()||!HasCatalogKind(catalog,view.slots[s].defaultMaterial,Asset::AssetKind::Material))
                return DocumentError("Used mesh slot missing valid Material catalog default");
        }
        cfg.settings.baseMaterials[s]=view.slots[s].defaultMaterial;
    }
    cfg.settings.meshKey=view.contentKey;
    cfg.settings.layoutRevision=view.layoutRevision;
    cfg.settings.slotCount=view.slotCount;
    cfg.settings.usedSlotMask=view.usedSlotMask;
    cfg.settings.modelNodeMask=0u;
    for(std::uint32_t o=0;o<cfg.settings.overrides.count;++o){
        const auto& ov=cfg.settings.overrides.entries[o];
        if(!HasCatalogKind(catalog,ov.material,Asset::AssetKind::Material))return DocumentError("Sectioned mesh override material missing from catalog");
        bool found=false;
        for(std::uint32_t s=0;s<view.slotCount;++s)if(view.slots[s].key.View()==ov.key.View()){found=true;break;}
        if(!found)return DocumentError("Sectioned mesh override names unknown slot key");
    }
    cfg.sectionsResolved=true;
    return Core::RuntimeResult::Success();
}
}
