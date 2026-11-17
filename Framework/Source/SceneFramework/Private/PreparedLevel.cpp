#include "Host/ContentCheck.h"
#include "PreparedLevel.h"
#include "SceneComponent.h"
#include "CameraComponent.h"
#include "StaticMeshComponent.h"
#include "ViewMatrices.h"
#include "EntityTransform.h"
#include "DocumentValidation.h"
#include <cstring>
namespace JetEngine::SceneFramework::Detail {
Core::RuntimeResult PreparedLevel::Decode(const Asset::CookedPayloadView& payload,const Asset::ProjectContentDesc& catalog,const WorldTypeRegistry& registry){
    LevelDocument validated;auto result=DecodeCookedLevel(payload,catalog,validated);if(!result)return result;
    const auto chunk=payload.chunks[0];void* copy=nullptr;result=storage_.Allocate(static_cast<std::size_t>(chunk.length),alignof(std::max_align_t),copy);if(!result)return result;
    std::memcpy(copy,payload.bytes.data+chunk.offset,static_cast<std::size_t>(chunk.length));WorldValue body;result=DecodeWorldValue({static_cast<const std::uint8_t*>(copy),static_cast<std::size_t>(chunk.length)},body);if(!result)return result;
    result=DecodeLevelDocument(body,level_);if(!result)return result;requirements_={};requirements_.owners=level_.objects.Size();
    sectionedMeshes_={};sectionedMeshCount_=0;sectionedResolvedMask_=0;
    if(!level_.objects.Size())return Core::RuntimeResult::Success();
    void* array=nullptr;result=storage_.Allocate(sizeof(Object)*level_.objects.Size(),alignof(Object),array);if(!result)return result;objects_=static_cast<Object*>(array);
    auto kinds=[&](GameFramework::PlayVisual v){bool mesh=false,material=false;for(const auto& file:catalog.Files()){mesh|=file.payload.id==v.mesh&&file.payload.kind==Asset::AssetKind::Mesh;material|=file.payload.id==v.material&&file.payload.kind==Asset::AssetKind::Material;}return mesh&&material;};
    for(std::uint32_t i=0;i<level_.objects.Size();++i){
        new(objects_+i)Object{};auto& o=objects_[i];result=DecodeLevelObject(level_.objects.At(i),o.source,level_.semanticVersion);if(!result)return result;
        if(o.source.spawn.visual.mesh.IsValid()&&!kinds(o.source.spawn.visual))return DocumentError("Prepared visual mesh/material kind");
        result=registry.Decode(o.source,level_,storage_,o.codec,o.config);if(!result)return DocumentError("Object "+Asset::ToString(o.source.localId)+" type "+std::string(o.source.type)+": "+result.Message(),result.Code());
        requirements_.ownerBytes+=o.codec->type->size;const auto n=o.source.components.Size();requirements_.components+=n;
        if(!n)continue;array=nullptr;result=storage_.Allocate(sizeof(Component)*n,alignof(Component),array);if(!result)return result;o.components=static_cast<Component*>(array);
        for(unsigned j=0;j<n;++j){new(o.components+j)Component{};auto& c=o.components[j];result=DecodeLevelComponent(o.source.components.At(j),c.source);if(!result)return result;
            result=registry.Decode(c.source,level_,storage_,c.codec,c.config);if(!result)return DocumentError("Object "+Asset::ToString(o.source.localId)+" component "+std::string(c.source.key)+" type "+std::string(c.source.type)+": "+result.Message(),result.Code());requirements_.componentBytes+=c.codec->type->size;
            if(c.source.type=="jet.mesh"){
                if(c.source.dataVersion==1&&(c.source.data.Get("mesh")||c.source.data.Get("material"))){GameFramework::PlayVisual visual;if(!Id(c.source.data.Get("mesh"),visual.mesh)||!Id(c.source.data.Get("material"),visual.material)||!kinds(visual))return DocumentError("Prepared component mesh/material kind");}
                else if(c.source.dataVersion==2){
                    c.sectioned=const_cast<SectionedMeshConfig*>(static_cast<const SectionedMeshConfig*>(c.config));
                    if(!HasCatalogKind(catalog,c.sectioned->settings.mesh,Asset::AssetKind::Mesh))return DocumentError("Prepared sectioned mesh kind");
                    for(std::uint32_t m=0;m<c.sectioned->settings.overrides.count;++m)if(!HasCatalogKind(catalog,c.sectioned->settings.overrides.entries[m].material,Asset::AssetKind::Material))return DocumentError("Prepared sectioned override material kind");
                    bool listed=false;
                    for(std::uint32_t k=0;k<sectionedMeshCount_;++k)if(sectionedMeshes_[k]==c.sectioned->settings.mesh){listed=true;break;}
                    if(!listed){
                        if(sectionedMeshCount_>=sectionedMeshes_.size())return DocumentError("Sectioned mesh preflight limit",Core::RuntimeResultCode::CapacityExceeded);
                        sectionedMeshes_[sectionedMeshCount_++]=c.sectioned->settings.mesh;
                    }
                }
            }
        }
        // Structural keys/cycles were checked without codecs. Now check spatial
        // families and resolve the immutable same-owner graph before constructors.
        for(unsigned j=0;j<n;++j){auto& c=o.components[j];if(c.source.parent=="@root")continue;
            for(unsigned k=0;k<n;++k)if(o.components[k].source.key==c.source.parent)c.parent=k;
            if(c.parent==UINT32_MAX||!ObjectRuntime::ClassDescendsFrom(o.components[c.parent].codec->type,GameFramework::SceneComponent::StaticClass()))return DocumentError("Component parent is not spatial");
        }
    }
    if(level_.semanticVersion>=3&&level_.viewpoint.present){auto& vp=level_.viewpoint;bool found=false;
        for(unsigned i=0;i<level_.objects.Size();++i){const auto& o=objects_[i];if(o.source.localId!=vp.object)continue;
            for(unsigned j=0;j<o.source.components.Size();++j){const auto& c=o.components[j];if(c.source.key!=vp.component)continue;
                if(!ObjectRuntime::ClassDescendsFrom(c.codec->type,GameFramework::CameraComponent::StaticClass()))return DocumentError("Saved target is not a declared camera");
                // Camera ancestry scratch shares the same pool as retained
                // descriptors/configuration, including alignment/block overhead.
                void* scratch=nullptr;const auto count=o.source.components.Size();result=storage_.Allocate(sizeof(std::uint32_t)*count,alignof(std::uint32_t),scratch);if(!result)return result;
                auto* path=static_cast<std::uint32_t*>(scratch);unsigned depth=0,at=j;while(at!=UINT32_MAX){if(depth==count)return DocumentError("Camera graph depth");path[depth++]=at;at=o.components[at].parent;}
                auto matrix=World::ToWorldMatrix(o.source.spawn.transform);while(depth)matrix=matrix*World::ToWorldMatrix(o.components[path[--depth]].source.local);
                auto inverse=Math::Mat4::identity();result=RenderCore::TryMakeViewFromWorld(matrix,inverse);if(!result)return result;found=true;
            }
        }if(!found)return DocumentError("Saved camera missing");
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::ResolveSectionedMesh(Asset::AssetId meshId,const Asset::MeshSectionsView& sections,const Asset::ProjectContentDesc& catalog){
    std::uint32_t slot=UINT32_MAX;
    for(std::uint32_t k=0;k<sectionedMeshCount_;++k)if(sectionedMeshes_[k]==meshId){slot=k;break;}
    if(slot==UINT32_MAX)return Core::RuntimeResult::Success();
    for(std::uint32_t i=0;i<level_.objects.Size();++i){
        auto& o=objects_[i];
        const auto n=o.source.components.Size();
        for(unsigned j=0;j<n;++j){
            auto& c=o.components[j];
            if(!c.sectioned||c.sectioned->settings.mesh!=meshId)continue;
            auto r=ApplyMeshSectionsToConfig(*c.sectioned,sections,catalog);if(!r)return r;
        }
    }
    sectionedResolvedMask_|=(1ull<<slot);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::VerifySectionedMeshesResolved()const{
    for(std::uint32_t k=0;k<sectionedMeshCount_;++k)if((sectionedResolvedMask_&(1ull<<k))==0ull)return DocumentError("Sectioned mesh sections unresolved before construction");
    for(std::uint32_t i=0;i<level_.objects.Size();++i){
        const auto& o=objects_[i];
        const auto n=o.source.components.Size();
        for(unsigned j=0;j<n;++j)if(o.components[j].sectioned&&!o.components[j].sectioned->sectionsResolved)return DocumentError("Sectioned mesh component unresolved before construction");
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::Populate(GameFramework::PlayLevel level,Asset::AssetId viewpoint,GameFramework::PlayObjectRef& selected){
    if(auto r=VerifySectionedMeshesResolved();!r)return r;
    for(std::uint32_t i=0;i<level_.objects.Size();++i){auto& o=objects_[i];if(o.created.IsValid())return DocumentError("Prepared population already consumed");auto created=o.codec->construct(level,o.source.spawn,o.config);if(!created)return created.result;o.created=created.object;o.level=level.Reference();if(o.source.localId==viewpoint)selected=created.object;}return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::ComposeObject(GameFramework::PlayLevel level,GameFramework::PlayObjectRef owner,GameFramework::ComponentBuilder& builder){
    for(unsigned i=0;i<level_.objects.Size();++i){auto& o=objects_[i];if(o.created!=owner)continue;
        const auto current=level.Reference();if(o.level.world!=current.world||o.level.worldGeneration!=current.worldGeneration||o.level.index!=current.index||o.level.generation!=current.generation||o.composed)return DocumentError("Prepared owner mapping mismatch");o.composed=true;
        const auto n=o.source.components.Size();for(unsigned j=0;j<n;++j){auto& c=o.components[j];GameFramework::ComponentSpawnDesc desc;desc.key=c.source.key;desc.updateEnabled=c.source.updateEnabled;
            auto made=GameFramework::IPlayLevelContentSession::ConstructComponent(builder,*c.codec->type,desc,c.codec->construct,c.config);if(!made)return made.result;c.created=made.component;
        }
        for(unsigned j=0;j<n;++j){auto& c=o.components[j];if(!ObjectRuntime::ClassDescendsFrom(c.codec->type,GameFramework::SceneComponent::StaticClass()))continue;
            GameFramework::ScenePlacementDesc placement;placement.local=c.source.local;placement.parent=c.parent==UINT32_MAX?builder.Root():o.components[c.parent].created;auto r=builder.SetScenePlacement(c.created,placement);if(!r)return r;
        }return Core::RuntimeResult::Success();
    }return Core::RuntimeResult::Success(); // Code-created owner has no source members.
}
Core::RuntimeResult PreparedLevel::ValidateAdmission(const GameFramework::PlayLimits& limits,std::size_t& aggregate)const{
    auto next=aggregate;auto add=[&](std::size_t bytes){if(bytes>limits.maxObjectBytes||bytes>limits.nativeObjectBytes||next>limits.nativeObjectBytes-bytes)return false;next+=bytes;return true;};
    if(requirements_.owners>limits.maxObjects||requirements_.owners>limits.maxPendingPreparations||requirements_.owners>limits.maxComponents||requirements_.components>limits.maxComponents-requirements_.owners)return DocumentError("Declared composition count reservation",Core::RuntimeResultCode::CapacityExceeded);
    for(unsigned i=0;i<level_.objects.Size();++i){auto& o=objects_[i];if(o.source.components.Size()+1>limits.maxComponentsPerOwner||!add(o.codec->type->size)||!add(sizeof(GameFramework::SceneComponent)))return DocumentError("Owner/root reservation",Core::RuntimeResultCode::CapacityExceeded);
        for(unsigned j=0;j<o.source.components.Size();++j)if(!add(o.components[j].codec->type->size))return DocumentError("Declared component native reservation",Core::RuntimeResultCode::CapacityExceeded);
    }aggregate=next;return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::ValidateViewpoint(Asset::AssetId id)const{
    for(unsigned i=0;i<level_.objects.Size();++i)if(objects_[i].source.localId==id){auto inverse=Math::Mat4::identity();return RenderCore::TryMakeViewFromWorld(World::ToWorldMatrix(objects_[i].source.spawn.transform),inverse);}return DocumentError("Viewpoint local UUID missing from required Level");
}
}

namespace JetEngine::SceneFramework::Host {
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView& view,const Asset::ProjectContentDesc& catalog,const WorldTypeRegistry& registry,PlanPool& pool,const GameFramework::PlayLimits& limits,GameFramework::CompositionRequirements& out){
    return PreflightCookedLevel(view,catalog,registry,pool,limits,out,nullptr,nullptr);
}
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView& view,const Asset::ProjectContentDesc& catalog,const WorldTypeRegistry& registry,PlanPool& pool,const GameFramework::PlayLimits& limits,GameFramework::CompositionRequirements& out,MeshSectionsProvider provider,void* user){
    Detail::PreparedLevel plan(pool);auto r=plan.Decode(view,catalog,registry);if(!r)return r;
    if(plan.SectionedMeshCount()>0&&!provider)return DocumentError("Sectioned mesh preflight requires mesh payload provider",Core::RuntimeResultCode::Unsupported);
    for(std::uint32_t i=0;i<plan.SectionedMeshCount();++i){
        struct VisitCtx {Detail::PreparedLevel& plan;Asset::AssetId meshId;const Asset::ProjectContentDesc& catalog;};
        VisitCtx ctx{plan,plan.SectionedMeshAt(i),catalog};
        r=provider(user,ctx.meshId,&ctx,+[](void* raw,const Asset::MeshSectionsView& sections)->Core::RuntimeResult{
            auto* c=static_cast<VisitCtx*>(raw);
            return c->plan.ResolveSectionedMesh(c->meshId,sections,c->catalog);
        });
        if(!r)return r;
    }
    r=plan.VerifySectionedMeshesResolved();if(!r)return r;
    std::size_t aggregate=0;r=plan.ValidateAdmission(limits,aggregate);if(r)out=plan.Requirements();return r;
}
}
