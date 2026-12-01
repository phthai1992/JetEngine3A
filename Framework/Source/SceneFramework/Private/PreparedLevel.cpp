#include "Host/ContentCheck.h"
#include "PreparedLevel.h"
#include "ModelDocument.h"
#include "PreparedModelStore.h"
#include "SceneComponent.h"
#include <memory>
#include "CameraComponent.h"
#include "StaticMeshComponent.h"
#include "ViewMatrices.h"
#include "EntityTransform.h"
#include "DocumentValidation.h"
#include <cstring>
namespace JetEngine::SceneFramework::Detail {
Core::RuntimeResult PreparedLevel::Decode(const Asset::CookedPayloadView& payload,
                                          const Asset::ProjectContentDesc& catalog,
                                          const WorldTypeRegistry& registry) {
    LevelDocument validated;
    auto result = DecodeCookedLevel(payload, catalog, validated);
    if (!result)
        return result;
    const auto chunk = payload.chunks[0];
    void* copy = nullptr;
    result =
        storage_.Allocate(static_cast<std::size_t>(chunk.length), alignof(std::max_align_t), copy);
    if (!result)
        return result;
    std::memcpy(copy, payload.bytes.data + chunk.offset, static_cast<std::size_t>(chunk.length));
    WorldValue body;
    result = DecodeWorldValue(
        {static_cast<const std::uint8_t*>(copy), static_cast<std::size_t>(chunk.length)}, body);
    if (!result)
        return result;
    result = DecodeLevelDocument(body, level_);
    if (!result)
        return result;
    requirements_ = {};
    requirements_.owners = level_.objects.Size();
    sectionedMeshes_ = {};
    sectionedMeshCount_ = 0;
    sectionedResolvedMask_ = 0;
    preparedModelIds_ = {};
    preparedModelCount_ = 0;
    modelsResolved_ = false;
    hasObjectModels_ = false;
    auto addModelId = [&](Asset::AssetId id) -> Core::RuntimeResult {
        if (!id.IsValid())
            return Core::RuntimeResult::Success();
        for (std::uint32_t k = 0; k < preparedModelCount_; ++k)
            if (preparedModelIds_[k] == id)
                return Core::RuntimeResult::Success();
        if (preparedModelCount_ >= preparedModelIds_.size())
            return DocumentError("Level prepared model preflight limit",
                                 Core::RuntimeResultCode::CapacityExceeded);
        preparedModelIds_[preparedModelCount_++] = id;
        return Core::RuntimeResult::Success();
    };
    for (std::uint32_t k = 0; k < level_.preparedModelCount; ++k) {
        result = addModelId(level_.preparedModels[k]);
        if (!result)
            return result;
    }
    if (!level_.objects.Size()) {
        modelsResolved_ = (preparedModelCount_ == 0);
        return Core::RuntimeResult::Success();
    }
    void* array = nullptr;
    result = storage_.Allocate(sizeof(Object) * level_.objects.Size(), alignof(Object), array);
    if (!result)
        return result;
    objects_ = static_cast<Object*>(array);
    auto kinds = [&](GameFramework::PlayVisual v) {
        bool mesh = false, material = false;
        for (const auto& file : catalog.Files()) {
            mesh |= file.payload.id == v.mesh && file.payload.kind == Asset::AssetKind::Mesh;
            material |=
                file.payload.id == v.material && file.payload.kind == Asset::AssetKind::Material;
        }
        return mesh && material;
    };
    for (std::uint32_t i = 0; i < level_.objects.Size(); ++i) {
        new (objects_ + i) Object{};
        auto& o = objects_[i];
        result = DecodeLevelObject(level_.objects.At(i), o.source, level_.semanticVersion);
        if (!result)
            return result;
        if (o.source.hasModel) {
            hasObjectModels_ = true;
            result = addModelId(o.source.modelAsset);
            if (!result)
                return result;
        }
        if (o.source.spawn.visual.mesh.IsValid() && !kinds(o.source.spawn.visual))
            return DocumentError("Prepared visual mesh/material kind");
        result = registry.Decode(o.source, level_, storage_, o.codec, o.config);
        if (!result)
            return DocumentError("Object " + Asset::ToString(o.source.localId) + " type " +
                                     std::string(o.source.type) + ": " + result.Message(),
                                 result.Code());
        requirements_.ownerBytes += o.codec->type->size;
        const auto n = o.source.components.Size();
        requirements_.components += n;
        if (!n)
            continue;
        array = nullptr;
        result = storage_.Allocate(sizeof(Component) * n, alignof(Component), array);
        if (!result)
            return result;
        o.components = static_cast<Component*>(array);
        for (unsigned j = 0; j < n; ++j) {
            new (o.components + j) Component{};
            auto& c = o.components[j];
            result = DecodeLevelComponent(o.source.components.At(j), c.source);
            if (!result)
                return result;
            result = registry.Decode(c.source, level_, storage_, c.codec, c.config);
            if (!result)
                return DocumentError("Object " + Asset::ToString(o.source.localId) + " component " +
                                         std::string(c.source.key) + " type " +
                                         std::string(c.source.type) + ": " + result.Message(),
                                     result.Code());
            requirements_.componentBytes += c.codec->type->size;
            if (c.source.type == "jet.mesh") {
                if (c.source.dataVersion == 1 &&
                    (c.source.data.Get("mesh") || c.source.data.Get("material"))) {
                    GameFramework::PlayVisual visual;
                    if (!Id(c.source.data.Get("mesh"), visual.mesh) ||
                        !Id(c.source.data.Get("material"), visual.material) || !kinds(visual))
                        return DocumentError("Prepared component mesh/material kind");
                } else if (c.source.dataVersion == 2) {
                    c.sectioned = const_cast<SectionedMeshConfig*>(
                        static_cast<const SectionedMeshConfig*>(c.config));
                    if (!HasCatalogKind(catalog, c.sectioned->settings.mesh,
                                        Asset::AssetKind::Mesh))
                        return DocumentError("Prepared sectioned mesh kind");
                    for (std::uint32_t m = 0; m < c.sectioned->settings.overrides.count; ++m)
                        if (!HasCatalogKind(catalog,
                                            c.sectioned->settings.overrides.entries[m].material,
                                            Asset::AssetKind::Material))
                            return DocumentError("Prepared sectioned override material kind");
                    bool listed = false;
                    for (std::uint32_t k = 0; k < sectionedMeshCount_; ++k)
                        if (sectionedMeshes_[k] == c.sectioned->settings.mesh) {
                            listed = true;
                            break;
                        }
                    if (!listed) {
                        if (sectionedMeshCount_ >= sectionedMeshes_.size())
                            return DocumentError("Sectioned mesh preflight limit",
                                                 Core::RuntimeResultCode::CapacityExceeded);
                        sectionedMeshes_[sectionedMeshCount_++] = c.sectioned->settings.mesh;
                    }
                }
            }
        }
        // Structural keys/cycles were checked without codecs. Now check spatial
        // families and resolve the immutable same-owner graph before constructors.
        for (unsigned j = 0; j < n; ++j) {
            auto& c = o.components[j];
            if (c.source.parent == "@root")
                continue;
            for (unsigned k = 0; k < n; ++k)
                if (o.components[k].source.key == c.source.parent)
                    c.parent = k;
            if (c.parent != UINT32_MAX) {
                if (!ObjectRuntime::ClassDescendsFrom(o.components[c.parent].codec->type,
                                                      GameFramework::SceneComponent::StaticClass()))
                    return DocumentError("Component parent is not spatial");
            } else if (!o.source.hasModel)
                return DocumentError("Component parent is not spatial");
        }
        for (unsigned j = 0; j < n; ++j) {
            unsigned cur = o.components[j].parent, steps = 0;
            while (cur != UINT32_MAX) {
                if (++steps >= n)
                    return DocumentError("Component parent cycle");
                cur = o.components[cur].parent;
            }
        }
    }
    if (level_.semanticVersion >= 3 && level_.viewpoint.present) {
        auto& vp = level_.viewpoint;
        bool found = false;
        for (unsigned i = 0; i < level_.objects.Size(); ++i) {
            const auto& o = objects_[i];
            if (o.source.localId != vp.object)
                continue;
            if (o.source.hasModel) {
                found = true;
                break;
            } // Defer combined camera + model ancestry check until ResolvePreparedModels.
            for (unsigned j = 0; j < o.source.components.Size(); ++j) {
                const auto& c = o.components[j];
                if (c.source.key != vp.component)
                    continue;
                if (!ObjectRuntime::ClassDescendsFrom(
                        c.codec->type, GameFramework::CameraComponent::StaticClass()))
                    return DocumentError("Saved target is not a declared camera");
                // Camera ancestry scratch shares the same pool as retained
                // descriptors/configuration, including alignment/block overhead.
                void* scratch = nullptr;
                const auto count = o.source.components.Size();
                result = storage_.Allocate(sizeof(std::uint32_t) * count, alignof(std::uint32_t),
                                           scratch);
                if (!result)
                    return result;
                auto* path = static_cast<std::uint32_t*>(scratch);
                unsigned depth = 0, at = j;
                while (at != UINT32_MAX) {
                    if (depth == count)
                        return DocumentError("Camera graph depth");
                    path[depth++] = at;
                    at = o.components[at].parent;
                }
                auto matrix = World::ToWorldMatrix(o.source.spawn.transform);
                while (depth)
                    matrix =
                        matrix * World::ToWorldMatrix(o.components[path[--depth]].source.local);
                auto inverse = Math::Mat4::Identity();
                result = RenderCore::TryMakeViewFromWorld(matrix, inverse);
                if (!result)
                    return result;
                found = true;
            }
        }
        if (!found)
            return DocumentError("Saved camera missing");
    }
    modelsResolved_ = (preparedModelCount_ == 0);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::ResolveSectionedMesh(Asset::AssetId meshId,
                                                        const Asset::MeshSectionsView& sections,
                                                        const Asset::ProjectContentDesc& catalog) {
    std::uint32_t slot = UINT32_MAX;
    for (std::uint32_t k = 0; k < sectionedMeshCount_; ++k)
        if (sectionedMeshes_[k] == meshId) {
            slot = k;
            break;
        }
    if (slot == UINT32_MAX)
        return Core::RuntimeResult::Success();
    for (std::uint32_t i = 0; i < level_.objects.Size(); ++i) {
        auto& o = objects_[i];
        const auto n = o.source.components.Size();
        for (unsigned j = 0; j < n; ++j) {
            auto& c = o.components[j];
            if (!c.sectioned || c.sectioned->settings.mesh != meshId)
                continue;
            auto r = ApplyMeshSectionsToConfig(*c.sectioned, sections, catalog);
            if (!r)
                return r;
        }
    }
    sectionedResolvedMask_ |= (1ull << slot);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::VerifySectionedMeshesResolved() const {
    for (std::uint32_t k = 0; k < sectionedMeshCount_; ++k)
        if ((sectionedResolvedMask_ & (1ull << k)) == 0ull)
            return DocumentError("Sectioned mesh sections unresolved before construction");
    for (std::uint32_t i = 0; i < level_.objects.Size(); ++i) {
        const auto& o = objects_[i];
        const auto n = o.source.components.Size();
        for (unsigned j = 0; j < n; ++j)
            if (o.components[j].sectioned && !o.components[j].sectioned->sectionsResolved)
                return DocumentError("Sectioned mesh component unresolved before construction");
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::ResolvePreparedModels(const PreparedModelStore& store,
                                                         const Asset::ProjectContentDesc& catalog) {
    if (modelsResolved_)
        return Core::RuntimeResult::Success();
    for (std::uint32_t k = 0; k < preparedModelCount_; ++k) {
        const StoredModelNode* nodes = nullptr;
        const ModelSlotOverride* baselines = nullptr;
        std::uint32_t nc = 0, bc = 0;
        std::size_t cb = 0;
        auto r = store.GetModelDefinition(preparedModelIds_[k], nodes, nc, baselines, bc, cb);
        if (!r)
            return r;
    }
    for (std::uint32_t i = 0; i < level_.objects.Size(); ++i) {
        auto& o = objects_[i];
        if (!o.source.hasModel)
            continue;
        const StoredModelNode* nodes = nullptr;
        const ModelSlotOverride* baselines = nullptr;
        std::uint32_t nodeCount = 0, baselineCount = 0;
        std::size_t compBytes = 0;
        auto r = store.GetModelDefinition(o.source.modelAsset, nodes, nodeCount, baselines,
                                          baselineCount, compBytes);
        if (!r)
            return r;
        const std::uint32_t n = o.source.components.Size();
        if (n + nodeCount >= 64)
            return DocumentError("Model object combined components exceed 64 limit",
                                 Core::RuntimeResultCode::CapacityExceeded);
        void* rawNodes = nullptr;
        r = storage_.Allocate(sizeof(ModelNodeRuntime) * nodeCount, alignof(ModelNodeRuntime),
                              rawNodes);
        if (!r)
            return r;
        auto* runNodes = static_cast<ModelNodeRuntime*>(rawNodes);
        for (std::uint32_t m = 0; m < nodeCount; ++m) {
            new (runNodes + m) ModelNodeRuntime{};
            runNodes[m].key = nodes[m].key;
            runNodes[m].parentIndex = nodes[m].parentIndex;
            runNodes[m].local = nodes[m].localTransform;
            runNodes[m].isMesh = nodes[m].isMesh;
            runNodes[m].visible = nodes[m].visible;
            if (nodes[m].isMesh) {
                r = store.BuildNodeMeshSettings(nodes[m], baselines, runNodes[m].meshSettings);
                if (!r)
                    return r;
            }
        }
        for (std::uint32_t m = 0; m < nodeCount; ++m) {
            for (std::uint32_t j = 0; j < n; ++j) {
                if (o.components[j].source.key == runNodes[m].key.View())
                    return DocumentError("Model node key collides with explicit component key");
            }
        }
        if (o.source.nodeOverrides.Kind() == WorldValueKind::Array) {
            bool seenNode[kMaxModelNodes]{};
            for (std::uint32_t ovIdx = 0; ovIdx < o.source.nodeOverrides.Size(); ++ovIdx) {
                LevelNodeOverride ov{};
                r = DecodeLevelNodeOverride(o.source.nodeOverrides.At(ovIdx), ov);
                if (!r)
                    return r;
                std::uint32_t target = UINT32_MAX;
                for (std::uint32_t m = 0; m < nodeCount; ++m)
                    if (runNodes[m].key.View() == ov.node.View()) {
                        target = m;
                        break;
                    }
                if (target == UINT32_MAX)
                    return DocumentError("Level nodeOverride targets unknown model node");
                if (seenNode[target])
                    return DocumentError("Duplicate Level nodeOverride for same node");
                seenNode[target] = true;
                auto& mn = runNodes[target];
                if (ov.hasTransform)
                    mn.local = ov.transform;
                if (ov.hasVisible) {
                    if (!mn.isMesh)
                        return DocumentError("Level nodeOverride visible targets scene-only node");
                    mn.visible = ov.visible;
                }
                if (ov.materialCount > 0) {
                    if (!mn.isMesh)
                        return DocumentError("Level nodeOverride materials target scene-only node");
                    for (std::uint32_t mIdx = 0; mIdx < ov.materialCount; ++mIdx) {
                        const auto& matOv = ov.materials[mIdx];
                        if (!HasCatalogKind(catalog, matOv.material, Asset::AssetKind::Material))
                            return DocumentError(
                                "Level nodeOverride material missing or wrong kind");
                        for (std::uint32_t prev = 0; prev < mIdx; ++prev)
                            if (ov.materials[prev].slotKey == matOv.slotKey)
                                return DocumentError("Duplicate slot in Level nodeOverride");
                        bool slotOk = false;
                        for (std::uint32_t s = 0; s < mn.meshSettings.slotCount; ++s)
                            if (mn.meshSettings.slotKeys[s] == matOv.slotKey) {
                                slotOk = true;
                                break;
                            }
                        if (!slotOk)
                            return DocumentError("Level nodeOverride references unknown mesh slot");
                        if (mn.meshSettings.overrides.count >= Asset::kMaxMeshSlots)
                            return DocumentError("Level nodeOverride slot limit exceeded",
                                                 Core::RuntimeResultCode::CapacityExceeded);
                        mn.meshSettings.overrides.entries[mn.meshSettings.overrides.count++] = {
                            matOv.slotKey, matOv.material};
                    }
                }
            }
        }
        for (std::uint32_t j = 0; j < n; ++j) {
            auto& c = o.components[j];
            if (c.source.parent == "@root" || c.parent != UINT32_MAX)
                continue;
            for (std::uint32_t m = 0; m < nodeCount; ++m)
                if (runNodes[m].key.View() == c.source.parent) {
                    c.modelParent = m;
                    break;
                }
            if (c.modelParent == UINT32_MAX)
                return DocumentError(
                    "Component parent not found in explicit components or model nodes");
        }
        o.modelNodes = runNodes;
        o.modelNodeCount = nodeCount;
        o.modelComponentBytes = compBytes;
        requirements_.components += nodeCount;
        requirements_.componentBytes += compBytes;
    }
    if (level_.semanticVersion >= 3 && level_.viewpoint.present) {
        auto& vp = level_.viewpoint;
        for (unsigned i = 0; i < level_.objects.Size(); ++i) {
            const auto& o = objects_[i];
            if (o.source.localId != vp.object || !o.source.hasModel)
                continue;
            for (std::uint32_t m = 0; m < o.modelNodeCount; ++m)
                if (o.modelNodes[m].key.View() == vp.component)
                    return DocumentError("Saved target is not a declared camera");
            bool foundCam = false;
            for (unsigned j = 0; j < o.source.components.Size(); ++j) {
                const auto& c = o.components[j];
                if (c.source.key != vp.component)
                    continue;
                if (!ObjectRuntime::ClassDescendsFrom(
                        c.codec->type, GameFramework::CameraComponent::StaticClass()))
                    return DocumentError("Saved target is not a declared camera");
                const std::uint32_t maxPath = o.source.components.Size() + o.modelNodeCount;
                void* scratch = nullptr;
                auto ar = storage_.Allocate(sizeof(Math::Transform) * maxPath,
                                            alignof(Math::Transform), scratch);
                if (!ar)
                    return ar;
                auto* chain = static_cast<Math::Transform*>(scratch);
                std::uint32_t depth = 0;
                unsigned curComp = j;
                std::uint32_t curNode = UINT32_MAX;
                while (curComp != UINT32_MAX) {
                    if (depth >= maxPath)
                        return DocumentError("Camera graph depth");
                    chain[depth++] = o.components[curComp].source.local;
                    if (o.components[curComp].parent != UINT32_MAX)
                        curComp = o.components[curComp].parent;
                    else {
                        curNode = o.components[curComp].modelParent;
                        curComp = UINT32_MAX;
                    }
                }
                while (curNode != UINT32_MAX) {
                    if (depth >= maxPath)
                        return DocumentError("Camera graph depth");
                    chain[depth++] = o.modelNodes[curNode].local;
                    curNode = o.modelNodes[curNode].parentIndex >= 0
                                  ? static_cast<std::uint32_t>(o.modelNodes[curNode].parentIndex)
                                  : UINT32_MAX;
                }
                auto matrix = World::ToWorldMatrix(o.source.spawn.transform);
                while (depth)
                    matrix = matrix * World::ToWorldMatrix(chain[--depth]);
                auto inverse = Math::Mat4::Identity();
                ar = RenderCore::TryMakeViewFromWorld(matrix, inverse);
                if (!ar)
                    return ar;
                foundCam = true;
            }
            if (!foundCam)
                return DocumentError("Saved camera missing");
        }
    }
    modelsResolved_ = true;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::VerifyModelsResolved() const {
    return modelsResolved_ ? Core::RuntimeResult::Success()
                           : DocumentError("Prepared models unresolved before construction");
}
Core::RuntimeResult PreparedLevel::Populate(GameFramework::PlayLevel level,
                                            Asset::AssetId viewpoint,
                                            GameFramework::PlayObjectRef& selected) {
    if (auto r = VerifySectionedMeshesResolved(); !r)
        return r;
    if (auto r = VerifyModelsResolved(); !r)
        return r;
    for (std::uint32_t i = 0; i < level_.objects.Size(); ++i) {
        auto& o = objects_[i];
        if (o.created.IsValid())
            return DocumentError("Prepared population already consumed");
        auto created = o.codec->construct(level, o.source.spawn, o.config);
        if (!created)
            return created.result;
        o.created = created.object;
        o.level = level.Reference();
        if (o.source.localId == viewpoint)
            selected = created.object;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::ComposeObject(GameFramework::PlayLevel level,
                                                 GameFramework::PlayObjectRef owner,
                                                 GameFramework::ComponentBuilder& builder) {
    for (unsigned i = 0; i < level_.objects.Size(); ++i) {
        auto& o = objects_[i];
        if (o.created != owner)
            continue;
        const auto current = level.Reference();
        if (o.level.world != current.world || o.level.worldGeneration != current.worldGeneration ||
            o.level.index != current.index || o.level.generation != current.generation ||
            o.composed)
            return DocumentError("Prepared owner mapping mismatch");
        o.composed = true;
        for (std::uint32_t m = 0; m < o.modelNodeCount; ++m) {
            auto& mn = o.modelNodes[m];
            GameFramework::ComponentSpawnDesc desc;
            desc.key = mn.key.View();
            desc.updateEnabled = false;
            GameFramework::PlayComponentCreateResult made;
            if (mn.isMesh) {
                struct MeshArgs {
                    const GameFramework::PlayMeshSectionsSettings* settings;
                    bool visible;
                } args{&mn.meshSettings, mn.visible};
                made = GameFramework::IPlayLevelContentSession::ConstructComponent(
                    builder, GameFramework::StaticMeshComponent::StaticClass(), desc,
                    +[](GameFramework::ComponentBuilder& b,
                        const GameFramework::ComponentSpawnDesc& d, const void* cfg) {
                        const auto* a = static_cast<const MeshArgs*>(cfg);
                        return b.AddComponent<GameFramework::StaticMeshComponent>(d, *a->settings,
                                                                                  a->visible);
                    },
                    &args);
            } else {
                made = GameFramework::IPlayLevelContentSession::ConstructComponent(
                    builder, GameFramework::SceneComponent::StaticClass(), desc,
                    +[](GameFramework::ComponentBuilder& b,
                        const GameFramework::ComponentSpawnDesc& d,
                        const void*) { return b.AddComponent<GameFramework::SceneComponent>(d); },
                    nullptr);
            }
            if (!made)
                return made.result;
            mn.created = made.component;
        }
        for (std::uint32_t m = 0; m < o.modelNodeCount; ++m) {
            auto& mn = o.modelNodes[m];
            GameFramework::ScenePlacementDesc placement;
            placement.local = mn.local;
            placement.parent =
                mn.parentIndex == kModelInvalidParentIndex
                    ? builder.Root()
                    : o.modelNodes[static_cast<std::uint32_t>(mn.parentIndex)].created;
            auto r = builder.SetScenePlacement(mn.created, placement);
            if (!r)
                return r;
        }
        const auto n = o.source.components.Size();
        for (unsigned j = 0; j < n; ++j) {
            auto& c = o.components[j];
            GameFramework::ComponentSpawnDesc desc;
            desc.key = c.source.key;
            desc.updateEnabled = c.source.updateEnabled;
            auto made = GameFramework::IPlayLevelContentSession::ConstructComponent(
                builder, *c.codec->type, desc, c.codec->construct, c.config);
            if (!made)
                return made.result;
            c.created = made.component;
        }
        for (unsigned j = 0; j < n; ++j) {
            auto& c = o.components[j];
            if (!ObjectRuntime::ClassDescendsFrom(c.codec->type,
                                                  GameFramework::SceneComponent::StaticClass()))
                continue;
            GameFramework::ScenePlacementDesc placement;
            placement.local = c.source.local;
            placement.parent = c.parent != UINT32_MAX ? o.components[c.parent].created
                                                      : (c.modelParent != UINT32_MAX
                                                             ? o.modelNodes[c.modelParent].created
                                                             : builder.Root());
            auto r = builder.SetScenePlacement(c.created, placement);
            if (!r)
                return r;
        }
        return Core::RuntimeResult::Success();
    }
    return Core::RuntimeResult::Success(); // Code-created owner has no source members.
}
Core::RuntimeResult PreparedLevel::ValidateAdmission(const GameFramework::PlayLimits& limits,
                                                     std::size_t& aggregate) const {
    auto next = aggregate;
    auto add = [&](std::size_t bytes) {
        if (bytes > limits.maxObjectBytes || bytes > limits.nativeObjectBytes ||
            next > limits.nativeObjectBytes - bytes)
            return false;
        next += bytes;
        return true;
    };
    if (requirements_.owners > limits.maxObjects ||
        requirements_.owners > limits.maxPendingPreparations ||
        requirements_.owners > limits.maxComponents ||
        requirements_.components > limits.maxComponents - requirements_.owners)
        return DocumentError("Declared composition count reservation",
                             Core::RuntimeResultCode::CapacityExceeded);
    for (unsigned i = 0; i < level_.objects.Size(); ++i) {
        auto& o = objects_[i];
        if (o.source.components.Size() + o.modelNodeCount + 1 > limits.maxComponentsPerOwner ||
            !add(o.codec->type->size) || !add(sizeof(GameFramework::SceneComponent)))
            return DocumentError("Owner/root reservation",
                                 Core::RuntimeResultCode::CapacityExceeded);
        for (std::uint32_t m = 0; m < o.modelNodeCount; ++m)
            if (!add(o.modelNodes[m].isMesh ? sizeof(GameFramework::StaticMeshComponent)
                                            : sizeof(GameFramework::SceneComponent)))
                return DocumentError("Declared model node native reservation",
                                     Core::RuntimeResultCode::CapacityExceeded);
        for (unsigned j = 0; j < o.source.components.Size(); ++j)
            if (!add(o.components[j].codec->type->size))
                return DocumentError("Declared component native reservation",
                                     Core::RuntimeResultCode::CapacityExceeded);
    }
    aggregate = next;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult PreparedLevel::ValidateViewpoint(Asset::AssetId id) const {
    for (unsigned i = 0; i < level_.objects.Size(); ++i)
        if (objects_[i].source.localId == id) {
            auto inverse = Math::Mat4::Identity();
            return RenderCore::TryMakeViewFromWorld(
                World::ToWorldMatrix(objects_[i].source.spawn.transform), inverse);
        }
    return DocumentError("Viewpoint local UUID missing from required Level");
}
}

namespace JetEngine::SceneFramework::Host {
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView& view,
                                         const Asset::ProjectContentDesc& catalog,
                                         const WorldTypeRegistry& registry, PlanPool& pool,
                                         const GameFramework::PlayLimits& limits,
                                         GameFramework::CompositionRequirements& out) {
    return PreflightCookedLevel(view, catalog, registry, pool, limits, out, nullptr, nullptr,
                                nullptr, nullptr);
}
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView& view,
                                         const Asset::ProjectContentDesc& catalog,
                                         const WorldTypeRegistry& registry, PlanPool& pool,
                                         const GameFramework::PlayLimits& limits,
                                         GameFramework::CompositionRequirements& out,
                                         MeshSectionsProvider provider, void* user) {
    return PreflightCookedLevel(view, catalog, registry, pool, limits, out, provider, user, nullptr,
                                nullptr);
}
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView& view,
                                         const Asset::ProjectContentDesc& catalog,
                                         const WorldTypeRegistry& registry, PlanPool& pool,
                                         const GameFramework::PlayLimits& limits,
                                         GameFramework::CompositionRequirements& out,
                                         MeshSectionsProvider provider, void* user,
                                         CookedPayloadProvider assetProvider, void* assetUser) {
    Detail::PreparedLevel plan(pool);
    auto r = plan.Decode(view, catalog, registry);
    if (!r)
        return r;
    if (plan.SectionedMeshCount() > 0 && !provider && !assetProvider)
        return DocumentError("Sectioned mesh preflight requires mesh payload provider",
                             Core::RuntimeResultCode::Unsupported);
    if (plan.PreparedModelCount() > 0 && !assetProvider)
        return DocumentError("Model preflight requires session provider",
                             Core::RuntimeResultCode::Unsupported);
    for (std::uint32_t i = 0; i < plan.SectionedMeshCount(); ++i) {
        struct VisitCtx {
            Detail::PreparedLevel& plan;
            Asset::AssetId meshId;
            const Asset::ProjectContentDesc& catalog;
        };
        VisitCtx ctx{plan, plan.SectionedMeshAt(i), catalog};
        if (provider) {
            r = provider(
                user, ctx.meshId, &ctx,
                +[](void* raw, const Asset::MeshSectionsView& sections) -> Core::RuntimeResult {
                    auto* c = static_cast<VisitCtx*>(raw);
                    return c->plan.ResolveSectionedMesh(c->meshId, sections, c->catalog);
                });
        } else {
            r = assetProvider(
                assetUser, ctx.meshId, Asset::AssetKind::Mesh, &ctx,
                +[](void* raw, const Asset::CookedPayloadView& meshView) -> Core::RuntimeResult {
                    auto* c = static_cast<VisitCtx*>(raw);
                    Asset::MeshSectionsView sections{};
                    auto dr = Asset::DecodeMeshSections(meshView, sections);
                    if (!dr)
                        return dr;
                    return c->plan.ResolveSectionedMesh(c->meshId, sections, c->catalog);
                });
        }
        if (!r)
            return r;
    }
    r = plan.VerifySectionedMeshesResolved();
    if (!r)
        return r;
    if (plan.PreparedModelCount() > 0) {
        auto store = std::make_unique<Detail::PreparedModelStore>(pool, catalog);
        struct StoreCleanup {
            Detail::PreparedModelStore& s;
            ~StoreCleanup() {
                s.ClearAll();
            }
        } storeGuard{*store};
        for (std::uint32_t m = 0; m < plan.PreparedModelCount(); ++m) {
            struct ModelVisitCtx {
                Detail::PreparedModelStore& store;
                const Asset::ProjectContentDesc& catalog;
                CookedPayloadProvider assetProvider;
                void* assetUser;
            };
            ModelVisitCtx mctx{*store, catalog, assetProvider, assetUser};
            r = assetProvider(
                assetUser, plan.PreparedModelAt(m), Asset::AssetKind::ModelDocument, &mctx,
                +[](void* raw, const Asset::CookedPayloadView& modelView) -> Core::RuntimeResult {
                    auto* c = static_cast<ModelVisitCtx*>(raw);
                    auto storage = std::make_unique<ModelDecodedStorage>();
                    ModelDocument doc{};
                    auto dr = DecodeCookedModel(modelView, c->catalog, *storage, doc);
                    if (!dr)
                        return dr;
                    for (std::uint32_t d = 0; d < doc.dependencyCount; ++d) {
                        const auto& dep = doc.dependencies[d];
                        if (dep.kind != Asset::AssetKind::Mesh)
                            continue;
                        Asset::ContentKey meshKey{};
                        bool found = false;
                        for (const auto& cf : c->catalog.Files()) {
                            if (cf.payload.id == dep.id &&
                                cf.payload.kind == Asset::AssetKind::Mesh) {
                                meshKey = cf.payload.key;
                                found = true;
                                break;
                            }
                        }
                        if (!found)
                            return DocumentError("Prepared model mesh missing from catalog");
                        struct MeshVisitCtx {
                            Detail::PreparedModelStore& store;
                            Asset::AssetId meshId;
                            Asset::ContentKey meshKey;
                        };
                        MeshVisitCtx mvctx{c->store, dep.id, meshKey};
                        auto mr = c->assetProvider(
                            c->assetUser, dep.id, Asset::AssetKind::Mesh, &mvctx,
                            +[](void* mraw,
                                const Asset::CookedPayloadView& meshView) -> Core::RuntimeResult {
                                auto* mc = static_cast<MeshVisitCtx*>(mraw);
                                std::uint32_t layoutIdx = 0;
                                const bool isSec =
                                    meshView.bytes.size >= 8 &&
                                    std::memcmp(meshView.bytes.data, "JETCOOK3", 8) == 0;
                                if (isSec) {
                                    Asset::MeshSectionsView sections{};
                                    auto sr = Asset::DecodeMeshSections(meshView, sections);
                                    if (!sr)
                                        return sr;
                                    return mc->store.ClaimLayout(mc->meshId, mc->meshKey, true,
                                                                 &sections, 4u, layoutIdx);
                                }
                                return mc->store.ClaimLayout(mc->meshId, mc->meshKey, false,
                                                             nullptr, 4u, layoutIdx);
                            });
                        if (!mr)
                            return mr;
                    }
                    std::uint32_t modelIdx = 0;
                    return c->store.ClaimModel(doc, 4u, modelIdx);
                });
            if (!r)
                return r;
        }
        r = plan.ResolvePreparedModels(*store, catalog);
        if (!r)
            return r;
        r = plan.VerifyModelsResolved();
        if (!r)
            return r;
    }
    std::size_t aggregate = 0;
    r = plan.ValidateAdmission(limits, aggregate);
    if (r)
        out = plan.Requirements();
    return r;
}
}
