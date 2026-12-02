#pragma once
#include "LevelDocument.h"
#include "MeshSections.h"
#include "PlayTypes.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
namespace JetEngine::SceneFramework::Detail {
inline bool Fields(WorldValue v, std::initializer_list<std::string_view> required,
                   std::initializer_list<std::string_view> optional = {}) noexcept {
    if (v.Kind() != WorldValueKind::Table)
        return false;
    for (auto key : required)
        if (!v.Get(key))
            return false;
    for (std::uint32_t i = 0; i < v.Size(); ++i) {
        auto k = v.Key(i);
        if (std::find(required.begin(), required.end(), k) == required.end() &&
            std::find(optional.begin(), optional.end(), k) == optional.end())
            return false;
    }
    return true;
}
inline bool Text(WorldValue v, std::string_view& text, std::size_t maximum,
                 bool empty = false) noexcept {
    return v.String(text) && (empty || !text.empty()) && text.size() <= maximum;
}
inline bool Id(WorldValue v, Asset::AssetId& id) noexcept {
    std::string_view text;
    return v.String(text) && CanonicalId(text, id);
}
inline bool Version(WorldValue v) noexcept {
    std::int64_t n = 0;
    return v.Integer(n) && n == 1;
}
inline bool Key(std::string_view text, bool type = false) noexcept {
    if (text.empty() || text.size() > (type ? 96u : 64u) || text[0] < 'a' || text[0] > 'z')
        return false;
    for (char c : text)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
              (type && ((c >= 'A' && c <= 'Z') || c == '.' || c == '-'))))
            return false;
    return true;
}
inline bool Float(WorldValue v, float& out) noexcept {
    double value;
    if (v.Kind() != WorldValueKind::Number || !v.Number(value) || !std::isfinite(value) ||
        !std::isfinite(static_cast<float>(value)) || double(static_cast<float>(value)) != value)
        return false;
    out = static_cast<float>(value);
    return true;
}
inline Core::RuntimeResult DecodePlacement(WorldValue t, Math::Transform& out,
                                           bool requireNonZeroScale = false) {
    if (!Fields(t, {"translation", "rotation", "scale"}))
        return DocumentError("Transform fields");
    float values[10]{};
    unsigned at = 0;
    for (auto key : {"translation", "rotation", "scale"}) {
        auto array = t.Get(key);
        const auto count = std::string_view(key) == "rotation" ? 4u : 3u;
        if (array.Kind() != WorldValueKind::Array || array.Size() != count)
            return DocumentError("Transform array");
        for (unsigned i = 0; i < count; ++i)
            if (!Float(array.At(i), values[at++]))
                return DocumentError("Transform finite float32");
    }
    double norm = 0;
    for (unsigned i = 3; i < 7; ++i)
        norm += double(values[i]) * values[i];
    if (std::abs(norm - 1) > 0.0001)
        return DocumentError("Transform unit quaternion");
    if (requireNonZeroScale) {
        for (unsigned i = 7; i < 10; ++i)
            if (std::abs(values[i]) <= 1e-6f)
                return DocumentError("Transform zero scale");
    }
    auto next = Math::Transform::Identity();
    next.translation = Math::Vec3(values[0], values[1], values[2]);
    next.rotation = Math::Quaternion(values[3], values[4], values[5], values[6]);
    next.scale = Math::Vec3(values[7], values[8], values[9]);
    for (int i = 0; i < 3; ++i) {
        const float ti = static_cast<float>(next.translation[i]),
                    si = static_cast<float>(next.scale[i]);
        if (!std::isfinite(ti) || !std::isfinite(si))
            return DocumentError("Transform finite vector");
    }
    out = next;
    return Core::RuntimeResult::Success();
}
inline bool AddDependency(LevelDocument& doc, Asset::AssetId id) noexcept {
    for (std::uint32_t i = 0; i < doc.dependencyCount; ++i)
        if (doc.dependencies[i] == id)
            return true;
    if (doc.dependencyCount == 64)
        return false;
    doc.dependencies[doc.dependencyCount++] = id;
    return true;
}
inline bool CustomDepth(WorldValue v, unsigned depth = 0) noexcept {
    if (depth > 8)
        return false;
    if (v.Kind() == WorldValueKind::Array || v.Kind() == WorldValueKind::Table)
        for (std::uint32_t i = 0; i < v.Size(); ++i)
            if (!CustomDepth(v.At(i), depth + 1))
                return false;
    return true;
}
inline Core::RuntimeResult CheckedPayload(const Asset::CookedPayloadView& candidate,
                                          Asset::AssetKind kind, Asset::CookedPayloadView& out) {
    if (candidate.descriptor.kind != kind)
        return DocumentError("Document envelope kind");
    Asset::CookedValidationLimits limits;
    limits.maxPayloadBytes = 1024 * 1024;
    return Asset::ValidateCookedPayload(candidate.bytes, candidate.descriptor, limits, out);
}
Core::RuntimeResult ExactDependencies(const Asset::CookedPayloadView&,
                                      const Asset::ProjectContentDesc&, const Asset::AssetId*,
                                      std::size_t, Asset::AssetKind, bool includeOpening = false);
struct SectionedMeshConfig final {
    GameFramework::PlayMeshSectionsSettings settings{};
    GameFramework::PlayMaterialOverrideBatch nodeBaseline{};
    bool visible = true;
    bool sectionsResolved = false;
};
inline bool HasCatalogKind(const Asset::ProjectContentDesc& catalog, Asset::AssetId id,
                           Asset::AssetKind kind) noexcept {
    for (const auto& file : catalog.Files())
        if (file.payload.id == id)
            return file.payload.kind == kind;
    return false;
}
inline Core::RuntimeResult
ApplyMeshSectionsToConfig(SectionedMeshConfig& cfg, const Asset::MeshSectionsView& view,
                          const Asset::ProjectContentDesc& catalog) noexcept {
    if (view.assetId != cfg.settings.mesh)
        return DocumentError("Sectioned mesh AssetId mismatch");
    if (!view.slotCount || view.slotCount > Asset::kMaxMeshSlots)
        return DocumentError("Sectioned mesh slot count");
    for (std::uint32_t s = 0; s < view.slotCount; ++s) {
        if (!Asset::TryMakeMeshSlotKey(view.slots[s].key.View(), cfg.settings.slotKeys[s]))
            return DocumentError("Sectioned mesh slot key");
        if (s > 0 && !(cfg.settings.slotKeys[s - 1] < cfg.settings.slotKeys[s]))
            return DocumentError("Sectioned mesh slot keys unsorted");
        if ((view.usedSlotMask & (1u << s)) != 0u) {
            if (!view.slots[s].defaultMaterial.IsValid() ||
                !HasCatalogKind(catalog, view.slots[s].defaultMaterial, Asset::AssetKind::Material))
                return DocumentError("Used mesh slot missing valid Material catalog default");
        }
        cfg.settings.baseMaterials[s] = view.slots[s].defaultMaterial;
    }
    for (std::uint32_t s = view.slotCount; s < Asset::kMaxMeshSlots; ++s) {
        cfg.settings.slotKeys[s] = {};
        cfg.settings.baseMaterials[s] = {};
    }
    cfg.settings.meshKey = view.contentKey;
    cfg.settings.layoutRevision = view.layoutRevision;
    cfg.settings.slotCount = view.slotCount;
    cfg.settings.usedSlotMask = view.usedSlotMask;
    cfg.settings.modelNodeMask = 0u;
    for (std::uint32_t b = 0; b < cfg.nodeBaseline.count; ++b) {
        const auto& base = cfg.nodeBaseline.entries[b];
        if (!HasCatalogKind(catalog, base.material, Asset::AssetKind::Material))
            return DocumentError("Model baseline material missing from catalog");
        std::uint32_t slotIdx = Asset::kMaxMeshSlots;
        for (std::uint32_t s = 0; s < view.slotCount; ++s)
            if (view.slots[s].key.View() == base.key.View()) {
                slotIdx = s;
                break;
            }
        if (slotIdx == Asset::kMaxMeshSlots)
            return DocumentError("Model baseline names unknown slot key");
        cfg.settings.baseMaterials[slotIdx] = base.material;
        cfg.settings.modelNodeMask |= (1u << slotIdx);
    }
    for (std::uint32_t o = 0; o < cfg.settings.overrides.count; ++o) {
        const auto& ov = cfg.settings.overrides.entries[o];
        if (!HasCatalogKind(catalog, ov.material, Asset::AssetKind::Material))
            return DocumentError("Sectioned mesh override material missing from catalog");
        bool found = false;
        for (std::uint32_t s = 0; s < view.slotCount; ++s)
            if (view.slots[s].key.View() == ov.key.View()) {
                found = true;
                break;
            }
        if (!found)
            return DocumentError("Sectioned mesh override names unknown slot key");
    }
    cfg.sectionsResolved = true;
    return Core::RuntimeResult::Success();
}
}
