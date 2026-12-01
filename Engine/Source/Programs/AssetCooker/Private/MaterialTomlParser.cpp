#include "MaterialTomlParser.h"

#include "ImportCommon.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cmath>
#include <set>

namespace JetEngine::AssetCooker {

namespace {

bool ReadFloatNumber(const toml::node& node, float& outValue) {
    if (const auto* f = node.as_floating_point()) {
        const double v = f->get();
        if (!std::isfinite(v)) {
            return false;
        }
        outValue = static_cast<float>(v);
        return true;
    }
    if (const auto* i = node.as_integer()) {
        outValue = static_cast<float>(i->get());
        return true;
    }
    return false;
}

template <std::size_t N>
bool ReadFloatArray(const toml::table& table, std::string_view key,
                    std::array<float, N>& outValues) {
    const auto* node = table.get(key);
    if (!node) {
        return true; // optional, keep default
    }
    const auto* arr = node->as_array();
    if (!arr || arr->size() != N) {
        return false;
    }
    std::array<float, N> parsed{};
    for (std::size_t i = 0; i < N; ++i) {
        if (!ReadFloatNumber((*arr)[i], parsed[i])) {
            return false;
        }
    }
    outValues = parsed;
    return true;
}

bool ReadOptionalFloat(const toml::table& table, std::string_view key, float& outValue) {
    const auto* node = table.get(key);
    if (!node) {
        return true;
    }
    return ReadFloatNumber(*node, outValue);
}

bool ReadOptionalString(const toml::table& table, std::string_view key, std::string& outValue) {
    const auto* node = table.get(key);
    if (!node) {
        return true;
    }
    const auto* str = node->as_string();
    if (!str) {
        return false;
    }
    outValue = str->get();
    return true;
}

} // namespace

Core::RuntimeResult ParseJetMaterialToml(std::string_view tomlText,
                                         HostAssetFormat::JetMaterialDesc& outDesc) {
    const toml::parse_result parsed = toml::parse(tomlText);
    if (!parsed) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Failed to parse .jetmat TOML.");
    }
    const toml::table& root = parsed.table();

    const auto format = root["format"].value<std::string_view>();
    if (!format || *format != HostAssetFormat::kJetMaterialFormat) {
        return Fail(Core::RuntimeResultCode::DataInvalid, ".jetmat format must be 'jetmat'.");
    }
    const auto version = root["version"].value<std::int64_t>();
    if (!version || *version != static_cast<std::int64_t>(HostAssetFormat::kJetMaterialVersion)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, ".jetmat version must be 1.");
    }

    HostAssetFormat::JetMaterialDesc desc{};
    const auto assetIdText = root["assetId"].value<std::string_view>();
    if (!assetIdText || !Asset::TryParseAssetId(*assetIdText, desc.assetId) ||
        !desc.assetId.IsValid()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, ".jetmat assetId is missing or invalid.");
    }
    if (!ReadOptionalString(root, "importSource", desc.importSource)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, ".jetmat importSource must be a string.");
    }

    const auto masterText = root["masterMaterial"].value<std::string_view>();
    if (!masterText || !HostAssetFormat::TryParseMasterMaterial(*masterText, desc.masterMaterial)) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    ".jetmat masterMaterial is missing or invalid.");
    }
    if (const auto* alphaNode = root.get("alphaMode")) {
        const auto* alphaStr = alphaNode->as_string();
        if (!alphaStr || !HostAssetFormat::TryParseAlphaMode(alphaStr->get(), desc.alphaMode)) {
            return Fail(Core::RuntimeResultCode::DataInvalid, ".jetmat alphaMode is invalid.");
        }
    }
    if (!ReadOptionalFloat(root, "alphaCutoff", desc.alphaCutoff)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, ".jetmat alphaCutoff must be a number.");
    }
    if (const auto* dsNode = root.get("doubleSided")) {
        const auto* dsBool = dsNode->as_boolean();
        if (!dsBool) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        ".jetmat doubleSided must be a boolean.");
        }
        desc.doubleSided = dsBool->get();
    }

    if (const auto* paramsNode = root.get("parameters")) {
        const auto* params = paramsNode->as_table();
        if (!params) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        ".jetmat [parameters] must be a table.");
        }
        if (!ReadFloatArray(*params, "baseColorFactor", desc.parameters.baseColorFactor) ||
            !ReadOptionalFloat(*params, "metallicFactor", desc.parameters.metallicFactor) ||
            !ReadOptionalFloat(*params, "roughnessFactor", desc.parameters.roughnessFactor) ||
            !ReadOptionalFloat(*params, "normalScale", desc.parameters.normalScale) ||
            !ReadOptionalFloat(*params, "occlusionStrength", desc.parameters.occlusionStrength) ||
            !ReadFloatArray(*params, "emissiveFactor", desc.parameters.emissiveFactor)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        ".jetmat [parameters] contains invalid value.");
        }
    }

    if (const auto* texNode = root.get("textures")) {
        const auto* textures = texNode->as_table();
        if (!textures) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        ".jetmat [textures] must be a table.");
        }
        if (!ReadOptionalString(*textures, "baseColorMap", desc.textures.baseColorMap) ||
            !ReadOptionalString(*textures, "metallicRoughnessMap",
                                desc.textures.metallicRoughnessMap) ||
            !ReadOptionalString(*textures, "normalMap", desc.textures.normalMap) ||
            !ReadOptionalString(*textures, "occlusionMap", desc.textures.occlusionMap) ||
            !ReadOptionalString(*textures, "emissiveMap", desc.textures.emissiveMap)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        ".jetmat [textures] contains non-string value.");
        }
    }

    const Core::RuntimeResult valid = HostAssetFormat::ValidateJetMaterial(desc);
    if (!valid) {
        return valid;
    }
    outDesc = std::move(desc);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ParseJetModelMeta(std::string_view tomlText, ParsedModelMeta& outMeta) {
    const toml::parse_result parsed = toml::parse(tomlText);
    if (!parsed) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Failed to parse .jetmodel TOML.");
    }
    const toml::table& root = parsed.table();

    const auto format = root["format"].value<std::string_view>();
    if (!format || *format != "jetmodel") {
        return Fail(Core::RuntimeResultCode::DataInvalid, ".jetmodel format must be 'jetmodel'.");
    }
    const auto version = root["version"].value<std::int64_t>();
    if (!version || *version != 1) {
        return Fail(Core::RuntimeResultCode::DataInvalid, ".jetmodel version must be 1.");
    }

    ParsedModelMeta meta{};
    const auto assetIdText = root["assetId"].value<std::string_view>();
    if (!assetIdText || !Asset::TryParseAssetId(*assetIdText, meta.assetId) ||
        !meta.assetId.IsValid()) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    ".jetmodel assetId is missing or invalid.");
    }
    const auto nameText = root["name"].value<std::string_view>();
    if (!nameText || nameText->empty()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, ".jetmodel name is missing.");
    }
    meta.name.assign(*nameText);

    std::set<std::string> seenMeshes;
    if (const auto* nodesNode = root.get("nodes")) {
        const auto* nodesArr = nodesNode->as_array();
        if (!nodesArr) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        ".jetmodel [[nodes]] must be an array.");
        }
        for (const auto& entry : *nodesArr) {
            const auto* tbl = entry.as_table();
            if (!tbl) {
                continue;
            }
            const auto meshPath = (*tbl)["mesh"].value<std::string_view>();
            if (meshPath && !meshPath->empty()) {
                if (seenMeshes.insert(std::string(*meshPath)).second) {
                    meta.meshPaths.emplace_back(*meshPath);
                }
            }
        }
    }

    outMeta = std::move(meta);
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::AssetCooker
