#include "WorldTypeRegistry.h"
#include "DocumentValidation.h"
#include "SceneComponent.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
#include "ViewMatrices.h"
#include <algorithm>
#include <cstring>
namespace JetEngine::SceneFramework {
JET_OBJECT_IMPL(SceneObject, GameFramework::PlayObject)
namespace {
Core::RuntimeResult Empty(WorldValue v, PlanDecodeContext&, const void*& out) {
    if (v.Kind() != WorldValueKind::Table || v.Size())
        return DocumentError("jet.scene.object data must be empty");
    out = nullptr;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult NoDependencies(WorldValue, const void*, CodecDependencies& out) {
    out = {};
    return Core::RuntimeResult::Success();
}
GameFramework::PlayCreateResult Construct(GameFramework::PlayLevel level,
                                          const GameFramework::PlaySpawnDesc& spawn, const void*) {
    return level.Create<SceneObject>(spawn);
}
Core::RuntimeResult DecodeMesh(WorldValue v, PlanDecodeContext& context, const void*& out) {
    if (!Detail::Fields(v, {}, {"mesh", "material", "visible"}))
        return DocumentError("jet.mesh fields");
    GameFramework::StaticMeshSettings settings;
    if (v.Get("mesh") || v.Get("material"))
        if (!Detail::Id(v.Get("mesh"), settings.visual.mesh) ||
            !Detail::Id(v.Get("material"), settings.visual.material))
            return DocumentError("jet.mesh requires mesh/material pair");
    if (auto visible = v.Get("visible"))
        if (!visible.Boolean(settings.visible))
            return DocumentError("jet.mesh visible");
    GameFramework::StaticMeshSettings* config = nullptr;
    auto r = context.Create(config, settings);
    if (r)
        out = config;
    return r;
}
Core::RuntimeResult MeshDependencies(WorldValue, const void* config, CodecDependencies& out) {
    out = {};
    auto& v = static_cast<const GameFramework::StaticMeshSettings*>(config)->visual;
    if (v.mesh.IsValid()) {
        out.ids[0] = v.mesh;
        out.ids[1] = v.material;
        out.count = 2;
    }
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeSectionedMesh(WorldValue v, PlanDecodeContext& context,
                                        const void*& out) {
    if (!Detail::Fields(v, {"mesh"}, {"materials", "visible"}))
        return DocumentError("jet.mesh v2 fields");
    Detail::SectionedMeshConfig settings{};
    if (!Detail::Id(v.Get("mesh"), settings.settings.mesh))
        return DocumentError("jet.mesh v2 mesh");
    if (auto visible = v.Get("visible"))
        if (!visible.Boolean(settings.visible))
            return DocumentError("jet.mesh v2 visible");
    if (auto materials = v.Get("materials")) {
        if (materials.Kind() != WorldValueKind::Table)
            return DocumentError("jet.mesh v2 materials table");
        if (materials.Size() > Asset::kMaxMeshSlots)
            return DocumentError("jet.mesh v2 materials slot cap",
                                 Core::RuntimeResultCode::CapacityExceeded);
        for (std::uint32_t i = 0; i < materials.Size(); ++i) {
            Asset::MeshSlotKey slotKey{};
            if (!Asset::TryMakeMeshSlotKey(materials.Key(i), slotKey))
                return DocumentError("jet.mesh v2 slot key");
            Asset::AssetId materialId{};
            if (!Detail::Id(materials.At(i), materialId))
                return DocumentError("jet.mesh v2 material id");
            for (std::uint32_t j = 0; j < settings.settings.overrides.count; ++j)
                if (settings.settings.overrides.entries[j].key == slotKey)
                    return DocumentError("jet.mesh v2 duplicate slot key");
            auto& entry = settings.settings.overrides.entries[settings.settings.overrides.count++];
            entry.key = slotKey;
            entry.material = materialId;
        }
        std::sort(settings.settings.overrides.entries.begin(),
                  settings.settings.overrides.entries.begin() + settings.settings.overrides.count,
                  [](const auto& a, const auto& b) { return a.key < b.key; });
    }
    Detail::SectionedMeshConfig* config = nullptr;
    auto r = context.Create(config, settings);
    if (r)
        out = config;
    return r;
}
Core::RuntimeResult SectionedMeshDependencies(WorldValue, const void* config,
                                              CodecDependencies& out) {
    out = {};
    const auto& cfg = *static_cast<const Detail::SectionedMeshConfig*>(config);
    auto push = [&](Asset::AssetId id) {
        for (std::uint32_t i = 0; i < out.count; ++i)
            if (out.ids[i] == id)
                return true;
        if (out.count >= out.ids.size())
            return false;
        out.ids[out.count++] = id;
        return true;
    };
    if (!push(cfg.settings.mesh))
        return DocumentError("jet.mesh v2 dependency cap",
                             Core::RuntimeResultCode::CapacityExceeded);
    for (std::uint32_t i = 0; i < cfg.settings.overrides.count; ++i)
        if (!push(cfg.settings.overrides.entries[i].material))
            return DocumentError("jet.mesh v2 dependency cap",
                                 Core::RuntimeResultCode::CapacityExceeded);
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeCamera(WorldValue v, PlanDecodeContext& context, const void*& out) {
    GameFramework::CameraSettings settings;
    auto projection = Math::Mat4::Identity();
    if (!Detail::Fields(v, {"verticalFovRadians", "nearPlane", "farPlane"}) ||
        !Detail::Float(v.Get("verticalFovRadians"), settings.verticalFovRadians) ||
        !Detail::Float(v.Get("nearPlane"), settings.nearPlane) ||
        !Detail::Float(v.Get("farPlane"), settings.farPlane))
        return DocumentError("jet.camera finite float32 lens");
    auto r = RenderCore::TryMakePerspective(settings.verticalFovRadians, 1, settings.nearPlane,
                                            settings.farPlane, projection);
    if (!r)
        return r;
    GameFramework::CameraSettings* config = nullptr;
    r = context.Create(config, settings);
    if (r)
        out = config;
    return r;
}
}
Core::RuntimeResult WorldTypeRegistry::RegisterBuiltinComponents() {
    using namespace GameFramework;
    auto r =
        RegisterComponent({"jet.scene", 1, &SceneComponent::StaticClass(), Empty, NoDependencies,
                           +[](ComponentBuilder& b, const ComponentSpawnDesc& d, const void*) {
                               return b.AddComponent<SceneComponent>(d);
                           }});
    if (!r)
        return r;
    r = RegisterComponent(
        {"jet.mesh", 1, &StaticMeshComponent::StaticClass(), DecodeMesh, MeshDependencies,
         +[](ComponentBuilder& b, const ComponentSpawnDesc& d, const void* c) {
             return b.AddComponent<StaticMeshComponent>(d,
                                                        *static_cast<const StaticMeshSettings*>(c));
         }});
    if (!r)
        return r;
    r = RegisterComponent({"jet.mesh", 2, &StaticMeshComponent::StaticClass(), DecodeSectionedMesh,
                           SectionedMeshDependencies,
                           +[](ComponentBuilder& b, const ComponentSpawnDesc& d, const void* c) {
                               auto& cfg = *static_cast<const Detail::SectionedMeshConfig*>(c);
                               return b.AddComponent<StaticMeshComponent>(d, cfg.settings,
                                                                          cfg.visible);
                           }});
    if (!r)
        return r;
    return RegisterComponent(
        {"jet.camera", 1, &CameraComponent::StaticClass(), DecodeCamera, NoDependencies,
         +[](ComponentBuilder& b, const ComponentSpawnDesc& d, const void* c) {
             return b.AddComponent<CameraComponent>(d, *static_cast<const CameraSettings*>(c));
         }});
}
Core::RuntimeResult WorldTypeRegistry::RegisterComponent(ComponentTypeCodec d) {
    if (!d.key || !Detail::Key(d.key, true) || !d.version || !d.type ||
        d.type == &GameFramework::PlayComponent::StaticClass() ||
        !ObjectRuntime::ClassDescendsFrom(d.type, GameFramework::PlayComponent::StaticClass()) ||
        !d.decode || !d.dependencies || !d.construct)
        return DocumentError("Invalid component codec descriptor",
                             Core::RuntimeResultCode::InvalidArgument);
    if (auto* p = FindComponent(d.key, d.version)) {
        if (p->type == d.type && p->decode == d.decode && p->dependencies == d.dependencies &&
            p->construct == d.construct)
            return Core::RuntimeResult::Success();
        return DocumentError("Conflicting component codec key/version",
                             Core::RuntimeResultCode::InvalidArgument);
    }
    if (count_ + componentCount_ == 128)
        return DocumentError("Codec registry capacity", Core::RuntimeResultCode::CapacityExceeded);
    auto& e = components_[componentCount_++];
    std::strcpy(e.key.data(), d.key);
    e.codec = d;
    e.codec.key = e.key.data();
    return Core::RuntimeResult::Success();
}
const ComponentTypeCodec* WorldTypeRegistry::FindComponent(std::string_view key,
                                                           std::uint32_t version) const noexcept {
    for (std::uint32_t i = 0; i < componentCount_; ++i)
        if (key == components_[i].key.data() && version == components_[i].codec.version)
            return &components_[i].codec;
    return nullptr;
}
Core::RuntimeResult WorldTypeRegistry::Decode(const LevelComponent& component,
                                              const LevelDocument& level,
                                              PlanDecodeContext& context,
                                              const ComponentTypeCodec*& codec,
                                              const void*& output) const {
    auto* found = FindComponent(component.type, component.dataVersion);
    if (!found) {
        bool known = false;
        for (unsigned i = 0; i < componentCount_; ++i)
            known |= component.type == components_[i].key.data();
        return DocumentError("Unknown component codec type/dataVersion",
                             known ? Core::RuntimeResultCode::Unsupported
                                   : Core::RuntimeResultCode::DataInvalid);
    }
    if (component.hasScene && !ObjectRuntime::ClassDescendsFrom(
                                  found->type, GameFramework::SceneComponent::StaticClass()))
        return DocumentError("Behavior component has scene placement");
    const void* config = nullptr;
    CodecDependencies deps;
    try {
        auto r = found->decode(component.data, context, config);
        if (!r)
            return r;
        r = found->dependencies(component.data, config, deps);
        if (!r)
            return r;
        if (deps.count > 64)
            return DocumentError("Component dependency cap",
                                 Core::RuntimeResultCode::CapacityExceeded);
        for (unsigned i = 0; i < deps.count; ++i) {
            bool declared = false;
            for (unsigned j = 0; j < level.dependencyCount; ++j)
                declared |= deps.ids[i] == level.dependencies[j];
            if (!declared || !deps.ids[i].IsValid())
                return DocumentError("Component dependency not declared by Level");
        }
    } catch (...) {
        return DocumentError("Component decode/dependencies threw");
    }
    codec = found;
    output = config;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult WorldTypeRegistry::RegisterSceneObject() {
    return Register(
        {"jet.scene.object", 1, &SceneObject::StaticClass(), Empty, NoDependencies, Construct});
}
Core::RuntimeResult WorldTypeRegistry::Register(WorldTypeCodec descriptor) {
    if (!descriptor.key || !Detail::Key(descriptor.key, true) || !descriptor.version ||
        !descriptor.type ||
        !ObjectRuntime::ClassDescendsFrom(descriptor.type,
                                          GameFramework::PlayObject::StaticClass()) ||
        !descriptor.decode || !descriptor.dependencies || !descriptor.construct)
        return DocumentError("Invalid codec descriptor", Core::RuntimeResultCode::InvalidArgument);
    if (auto* prior = Find(descriptor.key, descriptor.version)) {
        if (prior->type == descriptor.type && prior->decode == descriptor.decode &&
            prior->dependencies == descriptor.dependencies &&
            prior->construct == descriptor.construct)
            return Core::RuntimeResult::Success();
        return DocumentError("Conflicting codec key/version",
                             Core::RuntimeResultCode::InvalidArgument);
    }
    if (count_ + componentCount_ == 128)
        return DocumentError("Codec registry capacity", Core::RuntimeResultCode::CapacityExceeded);
    auto& entry = entries_[count_++];
    std::strcpy(entry.key.data(), descriptor.key);
    entry.codec = descriptor;
    entry.codec.key = entry.key.data();
    return Core::RuntimeResult::Success();
}
const WorldTypeCodec* WorldTypeRegistry::Find(std::string_view key,
                                              std::uint32_t version) const noexcept {
    for (std::uint32_t i = 0; i < count_; ++i)
        if (key == entries_[i].key.data() && version == entries_[i].codec.version)
            return &entries_[i].codec;
    return nullptr;
}
Core::RuntimeResult WorldTypeRegistry::Decode(const LevelObject& object, const LevelDocument& level,
                                              PlanDecodeContext& context,
                                              const WorldTypeCodec*& codec,
                                              const void*& output) const {
    auto* found = Find(object.type, object.dataVersion);
    if (!found) {
        bool known = false;
        for (std::uint32_t i = 0; i < count_; ++i)
            if (object.type == entries_[i].key.data())
                known = true;
        return DocumentError("Unknown codec type/dataVersion " + std::to_string(object.dataVersion),
                             known ? Core::RuntimeResultCode::Unsupported
                                   : Core::RuntimeResultCode::DataInvalid);
    }
    const void* config = nullptr;
    CodecDependencies deps;
    try {
        auto result = found->decode(object.data, context, config);
        if (!result)
            return result;
        result = found->dependencies(object.data, config, deps);
        if (!result)
            return result;
        if (deps.count > 64)
            return DocumentError("Codec dependency cap", Core::RuntimeResultCode::CapacityExceeded);
        for (std::uint32_t i = 0; i < deps.count; ++i) {
            bool declared = false;
            for (std::uint32_t j = 0; j < level.dependencyCount; ++j)
                if (deps.ids[i] == level.dependencies[j])
                    declared = true;
            if (!declared || !deps.ids[i].IsValid())
                return DocumentError("Codec dependency not declared by Level");
        }
    } catch (...) {
        return DocumentError("Codec decode/dependencies threw");
    }
    codec = found;
    output = config;
    return Core::RuntimeResult::Success();
}
}
