#include "JetMaterialFormat.h"

#include <charconv>
#include <cmath>

namespace JetEngine::HostAssetFormat {

namespace {

Core::RuntimeResult Fail(Core::RuntimeResultCode code, const char* message) {
    return Core::RuntimeResult::Failure(code, "HostAssetFormat.JetMaterial", message,
                                        Core::RuntimeResultSeverity::Recoverable);
}

[[nodiscard]] bool IsUnitFloat(float v) noexcept {
    return std::isfinite(v) && v >= 0.0f && v <= 1.0f;
}

[[nodiscard]] bool IsNonNegativeFloat(float v) noexcept {
    return std::isfinite(v) && v >= 0.0f;
}

void AppendEscapedTomlString(std::string& out, std::string_view value) {
    out.push_back('"');
    for (char c : value) {
        if (c == '\\') {
            out += "\\\\";
        } else if (c == '"') {
            out += "\\\"";
        } else {
            out.push_back(c);
        }
    }
    out.push_back('"');
}

void AppendTomlFloat(std::string& out, float value) {
    if (value == 0.0f) {
        value = 0.0f; // Normalize -0.0f to +0.0f
    }
    char buffer[32]{};
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    std::string_view text(buffer, static_cast<std::size_t>(result.ptr - buffer));
    out.append(text);
    if (text.find('.') == std::string_view::npos && text.find('e') == std::string_view::npos &&
        text.find('E') == std::string_view::npos) {
        out += ".0";
    }
}

template <std::size_t N>
void AppendTomlFloatArray(std::string& out, const std::array<float, N>& values) {
    out.push_back('[');
    for (std::size_t i = 0; i < N; ++i) {
        if (i > 0) {
            out += ", ";
        }
        AppendTomlFloat(out, values[i]);
    }
    out.push_back(']');
}

} // namespace

std::string_view ToString(JetMasterMaterial value) noexcept {
    switch (value) {
    case JetMasterMaterial::StandardPbr:
        return "StandardPbr";
    case JetMasterMaterial::Unlit:
        return "Unlit";
    }
    return {};
}

bool TryParseMasterMaterial(std::string_view text, JetMasterMaterial& outValue) noexcept {
    if (text == "StandardPbr") {
        outValue = JetMasterMaterial::StandardPbr;
        return true;
    }
    if (text == "Unlit") {
        outValue = JetMasterMaterial::Unlit;
        return true;
    }
    return false;
}

std::string_view ToString(JetAlphaMode value) noexcept {
    switch (value) {
    case JetAlphaMode::Opaque:
        return "OPAQUE";
    case JetAlphaMode::Mask:
        return "MASK";
    case JetAlphaMode::Blend:
        return "BLEND";
    }
    return {};
}

bool TryParseAlphaMode(std::string_view text, JetAlphaMode& outValue) noexcept {
    if (text == "OPAQUE") {
        outValue = JetAlphaMode::Opaque;
        return true;
    }
    if (text == "MASK") {
        outValue = JetAlphaMode::Mask;
        return true;
    }
    if (text == "BLEND") {
        outValue = JetAlphaMode::Blend;
        return true;
    }
    return false;
}

Core::RuntimeResult ValidateJetMaterial(const JetMaterialDesc& material) {
    if (!material.assetId.IsValid()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid material assetId.");
    }
    if (!IsValidImportSource(material.importSource)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid material importSource.");
    }
    if (ToString(material.masterMaterial).empty()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid masterMaterial enum value.");
    }
    if (ToString(material.alphaMode).empty()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid alphaMode enum value.");
    }
    if (!IsUnitFloat(material.alphaCutoff)) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "alphaCutoff must be finite and in [0, 1].");
    }

    const auto& p = material.parameters;
    for (float c : p.baseColorFactor) {
        if (!IsUnitFloat(c)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "baseColorFactor components must be finite and in [0, 1].");
        }
    }
    if (!IsUnitFloat(p.metallicFactor)) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "metallicFactor must be finite and in [0, 1].");
    }
    if (!IsUnitFloat(p.roughnessFactor)) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "roughnessFactor must be finite and in [0, 1].");
    }
    if (!IsNonNegativeFloat(p.normalScale)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "normalScale must be finite and >= 0.");
    }
    if (!IsUnitFloat(p.occlusionStrength)) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "occlusionStrength must be finite and in [0, 1].");
    }
    for (float c : p.emissiveFactor) {
        if (!IsUnitFloat(c)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "emissiveFactor components must be finite and in [0, 1].");
        }
    }

    const auto validateOptionalTex = [](const std::string& path) noexcept {
        return path.empty() || IsValidContentTexturePath(path);
    };
    const auto& t = material.textures;
    if (!validateOptionalTex(t.baseColorMap) || !validateOptionalTex(t.metallicRoughnessMap) ||
        !validateOptionalTex(t.normalMap) || !validateOptionalTex(t.occlusionMap) ||
        !validateOptionalTex(t.emissiveMap)) {
        return Fail(
            Core::RuntimeResultCode::DataInvalid,
            "Material texture map path must be empty or a valid Content/.../*.jettex path.");
    }

    return Core::RuntimeResult::Success();
}

Core::RuntimeResult SerializeJetMaterialToml(const JetMaterialDesc& material,
                                             std::string& outToml) {
    auto validation = ValidateJetMaterial(material);
    if (!validation) {
        return validation;
    }

    std::string toml;
    toml.reserve(512);

    toml += "format = ";
    AppendEscapedTomlString(toml, kJetMaterialFormat);
    toml += "\nversion = 1\n";

    toml += "assetId = ";
    AppendEscapedTomlString(toml, Asset::ToString(material.assetId));
    toml += "\nimportSource = ";
    AppendEscapedTomlString(toml, material.importSource);
    toml += "\nmasterMaterial = ";
    AppendEscapedTomlString(toml, ToString(material.masterMaterial));
    toml += "\nalphaMode = ";
    AppendEscapedTomlString(toml, ToString(material.alphaMode));
    toml += "\nalphaCutoff = ";
    AppendTomlFloat(toml, material.alphaCutoff);
    toml += "\ndoubleSided = ";
    toml += material.doubleSided ? "true\n" : "false\n";

    toml += "\n[parameters]\n";
    toml += "baseColorFactor = ";
    AppendTomlFloatArray(toml, material.parameters.baseColorFactor);
    toml += "\nmetallicFactor = ";
    AppendTomlFloat(toml, material.parameters.metallicFactor);
    toml += "\nroughnessFactor = ";
    AppendTomlFloat(toml, material.parameters.roughnessFactor);
    toml += "\nnormalScale = ";
    AppendTomlFloat(toml, material.parameters.normalScale);
    toml += "\nocclusionStrength = ";
    AppendTomlFloat(toml, material.parameters.occlusionStrength);
    toml += "\nemissiveFactor = ";
    AppendTomlFloatArray(toml, material.parameters.emissiveFactor);
    toml += "\n";

    toml += "\n[textures]\n";
    auto appendOptionalTex = [&](std::string_view key, const std::string& path) {
        if (!path.empty()) {
            toml.append(key);
            toml += " = ";
            AppendEscapedTomlString(toml, path);
            toml += "\n";
        }
    };
    appendOptionalTex("baseColorMap", material.textures.baseColorMap);
    appendOptionalTex("metallicRoughnessMap", material.textures.metallicRoughnessMap);
    appendOptionalTex("normalMap", material.textures.normalMap);
    appendOptionalTex("occlusionMap", material.textures.occlusionMap);
    appendOptionalTex("emissiveMap", material.textures.emissiveMap);

    outToml = std::move(toml);
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::HostAssetFormat
