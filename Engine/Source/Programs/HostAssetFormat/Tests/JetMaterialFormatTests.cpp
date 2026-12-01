#include "JetMaterialFormat.h"
#include "TestFramework.h"

#include <limits>

namespace {

using namespace JetEngine;
using namespace JetEngine::HostAssetFormat;

Asset::AssetId MakeMatAssetId() {
    Asset::AssetId id{};
    JET_CHECK(Asset::TryParseAssetId("01234567-89ab-cdef-0123-456789abcdef", id));
    return id;
}

JetMaterialDesc MakeValidMaterial() {
    JetMaterialDesc mat{};
    mat.assetId = MakeMatAssetId();
    mat.importSource = "Sources/Helmet.glb";
    mat.masterMaterial = JetMasterMaterial::StandardPbr;
    mat.alphaMode = JetAlphaMode::Mask;
    mat.alphaCutoff = 0.5f;
    mat.doubleSided = true;
    mat.parameters.baseColorFactor = {1.0f, 0.5f, 0.25f, 1.0f};
    mat.parameters.metallicFactor = 0.75f;
    mat.parameters.roughnessFactor = 0.5f;
    mat.parameters.normalScale = 1.0f;
    mat.parameters.occlusionStrength = 1.0f;
    mat.parameters.emissiveFactor = {-0.0f, 0.0f, 0.25f};
    mat.textures.baseColorMap = "Content/Textures/T_Helmet_BaseColor.jettex";
    mat.textures.normalMap = "Content/Textures/T_Helmet_Normal.jettex";
    return mat;
}

JET_TEST("JetMaterialFormat serializes deterministic TOML v1 and parses enums") {
    JetMasterMaterial parsedMaster = JetMasterMaterial::StandardPbr;
    JET_CHECK(TryParseMasterMaterial("StandardPbr", parsedMaster) &&
              parsedMaster == JetMasterMaterial::StandardPbr);
    JET_CHECK(TryParseMasterMaterial("Unlit", parsedMaster) &&
              parsedMaster == JetMasterMaterial::Unlit);
    JET_CHECK(!TryParseMasterMaterial("PBR", parsedMaster));

    JetAlphaMode parsedAlpha = JetAlphaMode::Opaque;
    JET_CHECK(TryParseAlphaMode("OPAQUE", parsedAlpha) && parsedAlpha == JetAlphaMode::Opaque);
    JET_CHECK(TryParseAlphaMode("MASK", parsedAlpha) && parsedAlpha == JetAlphaMode::Mask);
    JET_CHECK(TryParseAlphaMode("BLEND", parsedAlpha) && parsedAlpha == JetAlphaMode::Blend);
    JET_CHECK(!TryParseAlphaMode("opaque", parsedAlpha));

    const JetMaterialDesc mat = MakeValidMaterial();
    std::string tomlA;
    std::string tomlB;
    JET_CHECK(SerializeJetMaterialToml(mat, tomlA));
    JET_CHECK(SerializeJetMaterialToml(mat, tomlB));
    JET_CHECK(tomlA == tomlB);

    const std::string expected = "format = \"jetmat\"\n"
                                 "version = 1\n"
                                 "assetId = \"01234567-89ab-cdef-0123-456789abcdef\"\n"
                                 "importSource = \"Sources/Helmet.glb\"\n"
                                 "masterMaterial = \"StandardPbr\"\n"
                                 "alphaMode = \"MASK\"\n"
                                 "alphaCutoff = 0.5\n"
                                 "doubleSided = true\n"
                                 "\n"
                                 "[parameters]\n"
                                 "baseColorFactor = [1.0, 0.5, 0.25, 1.0]\n"
                                 "metallicFactor = 0.75\n"
                                 "roughnessFactor = 0.5\n"
                                 "normalScale = 1.0\n"
                                 "occlusionStrength = 1.0\n"
                                 "emissiveFactor = [0.0, 0.0, 0.25]\n"
                                 "\n"
                                 "[textures]\n"
                                 "baseColorMap = \"Content/Textures/T_Helmet_BaseColor.jettex\"\n"
                                 "normalMap = \"Content/Textures/T_Helmet_Normal.jettex\"\n";

    JET_CHECK(tomlA == expected);
}

JET_TEST(
    "JetMaterialFormat rejects invalid enums, ranges, and texture paths without mutating output") {
    std::string sentinel = "UNCHANGED";

    // Zero assetId
    {
        auto m = MakeValidMaterial();
        m.assetId = {};
        JET_CHECK(!SerializeJetMaterialToml(m, sentinel));
        JET_CHECK(sentinel == "UNCHANGED");
    }
    // Invalid enums
    {
        auto m = MakeValidMaterial();
        m.masterMaterial = static_cast<JetMasterMaterial>(7);
        JET_CHECK(!SerializeJetMaterialToml(m, sentinel));
        m = MakeValidMaterial();
        m.alphaMode = static_cast<JetAlphaMode>(7);
        JET_CHECK(!SerializeJetMaterialToml(m, sentinel));
    }
    // Out-of-range and non-finite floats
    {
        auto m = MakeValidMaterial();
        m.alphaCutoff = 1.5f;
        JET_CHECK(!ValidateJetMaterial(m));
        m.alphaCutoff = std::numeric_limits<float>::quiet_NaN();
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.parameters.baseColorFactor[2] = -0.1f;
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.parameters.metallicFactor = 1.1f;
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.parameters.roughnessFactor = -0.01f;
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.parameters.normalScale = -1.0f;
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.parameters.occlusionStrength = 2.0f;
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.parameters.emissiveFactor[0] = 1.5f;
        JET_CHECK(!ValidateJetMaterial(m));
    }
    // Invalid texture paths
    {
        auto m = MakeValidMaterial();
        m.textures.baseColorMap = "Content/Textures/T_Bad.png";
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.textures.metallicRoughnessMap = "Textures/T_NoPrefix.jettex";
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.textures.occlusionMap = "Content/../Escape.jettex";
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.textures.emissiveMap = "Content\\Textures\\Backslash.jettex";
        JET_CHECK(!ValidateJetMaterial(m));
    }
    {
        auto m = MakeValidMaterial();
        m.textures.normalMap = "Content/" + std::string(260, 'a') + ".jettex";
        JET_CHECK(!ValidateJetMaterial(m));
    }
    JET_CHECK(sentinel == "UNCHANGED");
}

} // namespace
