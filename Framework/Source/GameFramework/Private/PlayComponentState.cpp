#include "PlayComponentState.h"
namespace JetEngine::GameFramework::Detail {
PlayComponentState::PlayComponentState(const PlayLimits& limits)
    :records_(limits.maxComponents?new ComponentRecord[limits.maxComponents]:nullptr),
     mutations_(limits.maxComponents?new SceneMutationRecord[limits.maxComponents]:nullptr),
     order_(limits.maxComponents?new std::uint32_t[limits.maxComponents]:nullptr),
     owners_(limits.maxObjects?new ComponentOwnerLinks[limits.maxObjects]:nullptr),
     capacity_(limits.maxComponents),ownerCapacity_(limits.maxObjects){}
void PlayComponentState::Account(MetadataLayout& layout,const PlayLimits& limits)noexcept{
    layout.Array<ComponentRecord>(limits.maxComponents);
    layout.Array<SceneMutationRecord>(limits.maxComponents);
    layout.Array<std::uint32_t>(limits.maxComponents);
    layout.Array<ComponentOwnerLinks>(limits.maxObjects);
}
bool PlayComponentState::KeyReserved(std::uint32_t owner,std::uint32_t generation,const ComponentKey& key)const noexcept{
    // Ending and Retiring deliberately retain their reservation. Only certified
    // reaping may clear ComponentOccupied; never infer reaping from phase alone.
    for(std::uint32_t i=0;i<capacity_;++i){const auto& r=records_[i];
        if((r.flags&ComponentOccupied)&&r.owner==owner&&r.ownerGeneration==generation&&r.key==key)return true;
    }return false;
}
bool TakeSequence(std::uint64_t& next,std::uint64_t ceiling,std::uint64_t& out)noexcept{
    if(!next||next>=ceiling)return false;out=next++;return true;
}
bool AdvanceBoundary(std::uint64_t& boundary,std::uint64_t ceiling)noexcept{
    if(boundary>=ceiling)return false;++boundary;return true;
}
bool TerminalInvocationReserve(std::uint64_t objects,std::uint64_t components,std::uint64_t levels,std::uint64_t& out)noexcept{
    constexpr auto max=UINT64_MAX;
    if(components>max-objects)return false;const auto total=objects+components;
    if(total>(max-8)/2)return false;const auto base=2*total+8;
    if(levels>(max-base)/3)return false;out=base+3*levels;return true;
}
}
