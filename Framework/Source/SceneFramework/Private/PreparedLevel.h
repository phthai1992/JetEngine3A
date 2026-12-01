#pragma once
#include "MeshSections.h"
#include "PreparedModelStore.h"
#include "WorldTypeRegistry.h"
#include <array>
namespace JetEngine::SceneFramework::Detail {
struct SectionedMeshConfig;
class PreparedLevel final {
public:
    explicit PreparedLevel(PlanPool& pool) : storage_(pool) {
    }
    Core::RuntimeResult Decode(const Asset::CookedPayloadView&, const Asset::ProjectContentDesc&,
                               const WorldTypeRegistry&);
    std::uint32_t SectionedMeshCount() const noexcept {
        return sectionedMeshCount_;
    }
    Asset::AssetId SectionedMeshAt(std::uint32_t i) const noexcept {
        return i < sectionedMeshCount_ ? sectionedMeshes_[i] : Asset::AssetId{};
    }
    Core::RuntimeResult ResolveSectionedMesh(Asset::AssetId, const Asset::MeshSectionsView&,
                                             const Asset::ProjectContentDesc&);
    Core::RuntimeResult VerifySectionedMeshesResolved() const;
    std::uint32_t PreparedModelCount() const noexcept {
        return preparedModelCount_;
    }
    const Asset::AssetId* PreparedModelIds() const noexcept {
        return preparedModelIds_.data();
    }
    Asset::AssetId PreparedModelAt(std::uint32_t i) const noexcept {
        return i < preparedModelCount_ ? preparedModelIds_[i] : Asset::AssetId{};
    }
    Core::RuntimeResult ResolvePreparedModels(const PreparedModelStore&,
                                              const Asset::ProjectContentDesc&);
    Core::RuntimeResult VerifyModelsResolved() const;
    Core::RuntimeResult Populate(GameFramework::PlayLevel, Asset::AssetId viewpoint,
                                 GameFramework::PlayObjectRef&);
    Core::RuntimeResult ComposeObject(GameFramework::PlayLevel, GameFramework::PlayObjectRef,
                                      GameFramework::ComponentBuilder&);
    GameFramework::CompositionRequirements Requirements() const noexcept {
        return requirements_;
    }
    std::uint32_t ObjectCount() const noexcept {
        return level_.objects.Size();
    }
    Core::RuntimeResult ValidateAdmission(const GameFramework::PlayLimits&,
                                          std::size_t& aggregate) const;
    Core::RuntimeResult ValidateViewpoint(Asset::AssetId) const;
    const LevelDocument& Document() const noexcept {
        return level_;
    }

private:
    struct ModelNodeRuntime final {
        ModelNodeName key{};
        std::int32_t parentIndex = kModelInvalidParentIndex;
        Math::Transform local = Math::Transform::Identity();
        bool isMesh = false, visible = true;
        GameFramework::PlayMeshSectionsSettings meshSettings{};
        GameFramework::PlayComponentRef created{};
    };
    struct Component {
        LevelComponent source{};
        const ComponentTypeCodec* codec = nullptr;
        const void* config = nullptr;
        SectionedMeshConfig* sectioned = nullptr;
        GameFramework::PlayComponentRef created{};
        std::uint32_t parent = UINT32_MAX, modelParent = UINT32_MAX;
    };
    struct Object {
        LevelObject source{};
        const WorldTypeCodec* codec = nullptr;
        const void* config = nullptr;
        Component* components = nullptr;
        ModelNodeRuntime* modelNodes = nullptr;
        std::uint32_t modelNodeCount = 0;
        std::size_t modelComponentBytes = 0;
        GameFramework::PlayObjectRef created{};
        GameFramework::PlayLevelRef level{};
        bool composed = false;
    };
    PlanDecodeContext storage_;
    LevelDocument level_{};
    Object* objects_ = nullptr;
    GameFramework::CompositionRequirements requirements_{};
    std::array<Asset::AssetId, 64> sectionedMeshes_{};
    std::uint32_t sectionedMeshCount_ = 0;
    std::uint64_t sectionedResolvedMask_ = 0;
    std::array<Asset::AssetId, 64> preparedModelIds_{};
    std::uint32_t preparedModelCount_ = 0;
    bool modelsResolved_ = false;
    bool hasObjectModels_ = false;
};
}
