#pragma once
#include "CookedPayload.h"
#include "MeshSections.h"
#include "Core/Public/Math.h"
#include "RuntimeResult.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace JetEngine::SceneFramework {

class PlanDecodeContext;

inline constexpr std::uint32_t kModelDocumentVersion=1;
inline constexpr std::uint32_t kMaxModelNodes=64;
inline constexpr std::uint32_t kMaxModelNodeNameBytes=64;
inline constexpr std::uint32_t kMaxModelDependencies=64;
inline constexpr std::int32_t kModelInvalidParentIndex=-1;

struct ModelNodeName final {
    std::array<char,kMaxModelNodeNameBytes> bytes{};
    std::uint8_t length=0;

    [[nodiscard]] bool IsValid()const noexcept {
        if(length==0||length>kMaxModelNodeNameBytes)return false;
        for(std::uint8_t i=0;i<length;++i){
            const auto ch=static_cast<unsigned char>(bytes[i]);
            if(ch<0x20u||ch>0x7Eu)return false;
        }
        return true;
    }
    [[nodiscard]] std::string_view View()const noexcept {
        const auto clamped=(length<=kMaxModelNodeNameBytes)?length:static_cast<std::uint8_t>(kMaxModelNodeNameBytes);
        return {bytes.data(),clamped};
    }
    [[nodiscard]] bool operator==(const ModelNodeName& o)const noexcept {
        return length==o.length&&std::memcmp(bytes.data(),o.bytes.data(),length)==0;
    }
    [[nodiscard]] bool operator!=(const ModelNodeName& o)const noexcept { return !(*this==o); }
    [[nodiscard]] bool operator<(const ModelNodeName& o)const noexcept {
        const auto a=View(),b=o.View();
        return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end());
    }
};

inline bool TryMakeModelNodeName(std::string_view text,ModelNodeName& out)noexcept {
    if(text.empty()||text.size()>kMaxModelNodeNameBytes)return false;
    for(char c:text){
        const auto ch=static_cast<unsigned char>(c);
        if(ch<0x20u||ch>0x7Eu)return false;
    }
    ModelNodeName candidate{};
    candidate.length=static_cast<std::uint8_t>(text.size());
    std::copy_n(text.data(),text.size(),candidate.bytes.begin());
    out=candidate;
    return true;
}

struct ModelSlotOverride final {
    Asset::MeshSlotKey slotKey{};
    Asset::AssetId material{};
};

struct ModelNodeDesc final {
    ModelNodeName name{};
    std::int32_t parentIndex=kModelInvalidParentIndex;
    Math::Transform localTransform=Math::Transform::identity();
    Asset::AssetId mesh{};
    Asset::ContentKey meshKey{};
    std::uint32_t firstOverride=0;
    std::uint32_t overrideCount=0;
    bool visible=true;
};

struct ModelDependencyDesc final {
    Asset::AssetId id{};
    Asset::AssetKind kind=Asset::AssetKind::Material;
};

struct ModelDocument final {
    std::uint32_t version=kModelDocumentVersion;
    Asset::AssetId id{};
    Asset::ContentKey key{};
    Asset::ContentKey digest{};
    ModelNodeName name{};
    const ModelNodeDesc* nodes=nullptr;
    std::uint32_t nodeCount=0;
    const ModelSlotOverride* overrides=nullptr;
    std::uint32_t overrideCount=0;
    const ModelDependencyDesc* dependencies=nullptr;
    std::uint32_t dependencyCount=0;
};

[[nodiscard]] inline Core::RuntimeResult DecodeCookedModel(const Asset::CookedPayloadView&,PlanDecodeContext&,ModelDocument&)noexcept {
    return Core::RuntimeResult::Failure(
        Core::RuntimeResultCode::Unsupported,
        "Scene.ModelDocument",
        "Cooked model decoding is unsupported until US4 implementation.",
        Core::RuntimeResultSeverity::Recoverable);
}

} // namespace JetEngine::SceneFramework
