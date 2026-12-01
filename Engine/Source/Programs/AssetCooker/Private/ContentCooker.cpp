#include "ContentCooker.h"

#include "CookedPayload.h"
#include "ImportCommon.h"
#include "JetMaterialFormat.h"
#include "JetMeshCodec.h"
#include "JetTexCodec.h"
#include "MaterialTomlParser.h"
#include "MeshSections.h"
#include "MipmapGen.h"
#include "ProjectContent.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {

namespace {

namespace A = JetEngine::Asset;
namespace HAF = JetEngine::HostAssetFormat;
namespace fs = std::filesystem;

using Bytes = std::vector<std::uint8_t>;

void AppendU32(Bytes& b, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) {
        b.push_back(static_cast<std::uint8_t>(v >> (i * 8)));
    }
}

void AppendU64(Bytes& b, std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i) {
        b.push_back(static_cast<std::uint8_t>(v >> (i * 8)));
    }
}

void AppendFloat(Bytes& b, float value) {
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, 4);
    AppendU32(b, bits);
}

template <class T> void AppendRaw(Bytes& out, const T& bytes) {
    out.insert(out.end(), bytes.begin(), bytes.end());
}

A::ContentKey HashBytes(const Bytes& bytes) {
    return A::ComputeSha256({bytes.data(), bytes.size()});
}

struct Chunk final {
    std::uint32_t tag = 0;
    std::uint32_t count = 0;
    std::uint32_t stride = 0;
    std::uint32_t aux = 0;
    Bytes bytes;
};

struct CookedAssetRecord final {
    A::AssetId id{};
    A::ContentKey key{};
    A::ContentKey digest{};
    std::uint32_t kind = 0;
    std::string relPath;
    std::uint64_t byteSize = 0;
    std::vector<A::AssetId> dependencies;
    Bytes bytes;
};

struct CookedShaderRecord final {
    A::ContentKey key{};
    std::uint64_t layoutKey = 0;
    std::uint32_t layoutVersion = 1;
    std::uint32_t variant = 0;
    std::string vertex;
    std::string fragment;
};

struct CookedMaterialPackageRecord final {
    A::ContentKey key{};
    std::string path;
    std::uint64_t byteSize = 0;
    A::ContentKey digest{};
    std::uint32_t materialVariant = 0;
    std::uint32_t layoutVersion = 1;
};

Core::RuntimeResult EncodeEnvelope(const char* toolTag, const char* magic, std::uint32_t version,
                                   A::AssetId id, std::uint32_t kind,
                                   const std::vector<Chunk>& chunks, const Bytes& dependency,
                                   CookedAssetRecord& outRecord) {
    Bytes canonical;
    const std::string tool = toolTag;
    AppendRaw(canonical, tool);
    AppendRaw(canonical, id.bytes);
    AppendU32(canonical, kind);
    for (const auto& chunk : chunks) {
        AppendU32(canonical, chunk.tag);
        AppendU32(canonical, chunk.count);
        AppendU32(canonical, chunk.stride);
        AppendU32(canonical, chunk.aux);
        AppendU64(canonical, chunk.bytes.size());
        AppendRaw(canonical, chunk.bytes);
    }
    AppendRaw(canonical, dependency);

    CookedAssetRecord out{};
    out.id = id;
    out.key = HashBytes(canonical);
    out.kind = kind;

    const std::string hdrMagic = magic;
    AppendRaw(out.bytes, hdrMagic);
    AppendU32(out.bytes, version);
    AppendU32(out.bytes, 96);
    AppendRaw(out.bytes, id.bytes);
    AppendRaw(out.bytes, out.key.bytes);

    std::uint64_t length = 96 + 32 * chunks.size();
    for (const auto& chunk : chunks) {
        length += chunk.bytes.size();
    }
    AppendU64(out.bytes, length);
    AppendU64(out.bytes, 96);
    AppendU32(out.bytes, static_cast<std::uint32_t>(chunks.size()));
    AppendU32(out.bytes, kind);
    AppendU64(out.bytes, 0);

    std::uint64_t offset = 96 + 32 * chunks.size();
    for (const auto& chunk : chunks) {
        AppendU32(out.bytes, chunk.tag);
        AppendU32(out.bytes, chunk.count);
        AppendU64(out.bytes, offset);
        AppendU64(out.bytes, chunk.bytes.size());
        AppendU32(out.bytes, chunk.stride);
        AppendU32(out.bytes, chunk.aux);
        offset += chunk.bytes.size();
    }
    for (const auto& chunk : chunks) {
        AppendRaw(out.bytes, chunk.bytes);
    }

    out.digest = HashBytes(out.bytes);
    out.byteSize = out.bytes.size();

    const A::CookedPayloadDesc expected{out.id, out.key, out.digest,
                                        static_cast<A::AssetKind>(kind), out.byteSize};
    A::CookedPayloadView view{};
    if (const auto r =
            A::ValidateCookedPayload({out.bytes.data(), out.bytes.size()}, expected, {}, view);
        !r) {
        return Fail(r.Code(), "Generated cooked payload failed validation: " + r.Message());
    }

    outRecord = std::move(out);
    return Core::RuntimeResult::Success();
}

// Minimal JSON reader for materials-manifest.json validation.
struct JsonVal final {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    bool boolVal = false;
    std::uint64_t numVal = 0;
    std::string strVal;
    std::vector<JsonVal> arrVal;
    std::map<std::string, JsonVal> objVal;
};

struct JsonParser final {
    const std::string& src;
    std::size_t pos = 0;

    void Skip() {
        while (pos < src.size() &&
               (src[pos] == ' ' || src[pos] == '\t' || src[pos] == '\r' || src[pos] == '\n')) {
            ++pos;
        }
    }
    char Peek() {
        Skip();
        if (pos >= src.size()) {
            throw std::runtime_error("unexpected EOF in JSON");
        }
        return src[pos];
    }
    void Consume(char c) {
        if (Peek() != c) {
            throw std::runtime_error("unexpected JSON character");
        }
        ++pos;
    }
    std::string ReadStr() {
        Consume('"');
        std::string out;
        while (pos < src.size()) {
            char c = src[pos++];
            if (c == '"')
                return out;
            if (c == '\\') {
                if (pos >= src.size())
                    throw std::runtime_error("unterminated escape");
                out.push_back(src[pos++]);
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("unterminated JSON string");
    }
    JsonVal ReadVal() {
        char c = Peek();
        if (c == '"') {
            JsonVal v;
            v.type = JsonVal::Type::String;
            v.strVal = ReadStr();
            return v;
        }
        if (c == '{') {
            Consume('{');
            JsonVal v;
            v.type = JsonVal::Type::Object;
            if (Peek() == '}') {
                ++pos;
                return v;
            }
            for (;;) {
                std::string k = ReadStr();
                Consume(':');
                v.objVal[k] = ReadVal();
                if (Peek() == ',') {
                    ++pos;
                    continue;
                }
                Consume('}');
                return v;
            }
        }
        if (c == '[') {
            Consume('[');
            JsonVal v;
            v.type = JsonVal::Type::Array;
            if (Peek() == ']') {
                ++pos;
                return v;
            }
            for (;;) {
                v.arrVal.push_back(ReadVal());
                if (Peek() == ',') {
                    ++pos;
                    continue;
                }
                Consume(']');
                return v;
            }
        }
        if (c == 't') {
            if (src.compare(pos, 4, "true") != 0)
                throw std::runtime_error("invalid JSON token");
            pos += 4;
            JsonVal v;
            v.type = JsonVal::Type::Bool;
            v.boolVal = true;
            return v;
        }
        if (c == 'f') {
            if (src.compare(pos, 5, "false") != 0)
                throw std::runtime_error("invalid JSON token");
            pos += 5;
            JsonVal v;
            v.type = JsonVal::Type::Bool;
            v.boolVal = false;
            return v;
        }
        if (c == 'n') {
            if (src.compare(pos, 4, "null") != 0)
                throw std::runtime_error("invalid JSON token");
            pos += 4;
            return {};
        }
        if (c >= '0' && c <= '9') {
            std::uint64_t val = 0;
            while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9') {
                const std::uint64_t d = static_cast<std::uint64_t>(src[pos++] - '0');
                if (val > (std::numeric_limits<std::uint64_t>::max() - d) / 10) {
                    throw std::runtime_error("JSON integer overflow");
                }
                val = val * 10 + d;
            }
            JsonVal v;
            v.type = JsonVal::Type::Number;
            v.numVal = val;
            return v;
        }
        throw std::runtime_error("unexpected JSON value");
    }
};

Core::RuntimeResult LoadCompiledMaterialPackage(const fs::path& materialRoot,
                                                const std::string& platform,
                                                std::uint32_t variantId,
                                                CookedMaterialPackageRecord& outPkg,
                                                Bytes& outBytes) {
    if (variantId != 1 && variantId != 2) {
        return Fail(Core::RuntimeResultCode::InvalidArgument, "Unsupported material variant.");
    }
    const std::string variant = (variantId == 1) ? "UnlitColor" : "UnlitTextured";
    const std::string relPath = "Materials/" + variant + ".filamat";

    if (const auto r = ReadFileBytes(materialRoot / (variant + ".filamat"), outBytes); !r) {
        return Fail(r.Code(), "Missing compiled material package: " + variant + ".filamat");
    }
    if (outBytes.empty()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Empty compiled material package.");
    }

    const A::ContentKey digest = HashBytes(outBytes);
    const std::uint64_t byteSize = outBytes.size();
    const fs::path manifestPath = materialRoot / "materials-manifest.json";
    if (fs::exists(manifestPath)) {
        std::string mText;
        if (const auto r = ReadFileText(manifestPath, mText); !r) {
            return r;
        }
        try {
            JsonParser parser{mText, 0};
            const JsonVal root = parser.ReadVal();
            parser.Skip();
            if (parser.pos != mText.size() || root.type != JsonVal::Type::Object) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "Invalid materials-manifest.json.");
            }
            const auto itPlat = root.objVal.find("platform");
            if (itPlat != root.objVal.end() && itPlat->second.type == JsonVal::Type::String &&
                itPlat->second.strVal != platform) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "Compiled materials platform mismatch.");
            }
            const auto itMats = root.objVal.find("materials");
            if (itMats == root.objVal.end() || itMats->second.type != JsonVal::Type::Array) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "Missing materials array in materials-manifest.json.");
            }
            bool matched = false;
            for (const auto& item : itMats->second.arrVal) {
                if (item.type != JsonVal::Type::Object)
                    continue;
                const auto itName = item.objVal.find("name");
                if (itName == item.objVal.end() || itName->second.type != JsonVal::Type::String ||
                    itName->second.strVal != variant) {
                    continue;
                }
                const auto itSize = item.objVal.find("byteSize");
                const auto itSha = item.objVal.find("sha256");
                if (itSize == item.objVal.end() || itSize->second.type != JsonVal::Type::Number ||
                    itSize->second.numVal != byteSize) {
                    return Fail(Core::RuntimeResultCode::DataInvalid,
                                "filamat manifest byteSize mismatch.");
                }
                A::ContentKey expectedDigest{};
                if (itSha == item.objVal.end() || itSha->second.type != JsonVal::Type::String ||
                    !A::TryParseContentKey(itSha->second.strVal, expectedDigest) ||
                    expectedDigest != digest) {
                    return Fail(Core::RuntimeResultCode::DataInvalid,
                                "filamat manifest sha256 mismatch.");
                }
                matched = true;
                break;
            }
            if (!matched) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "Material missing from materials-manifest.json.");
            }
        } catch (const std::exception& ex) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        std::string("materials-manifest.json parse error: ") + ex.what());
        }
    }

    Bytes pkgCanonical;
    AppendRaw(pkgCanonical, std::string("JetEngineMaterialPackage/1/"));
    AppendRaw(pkgCanonical, platform);
    AppendRaw(pkgCanonical, std::string("/"));
    AppendRaw(pkgCanonical, variant);
    AppendRaw(pkgCanonical, std::string("/"));
    AppendRaw(pkgCanonical, digest.bytes);

    outPkg = CookedMaterialPackageRecord{
        HashBytes(pkgCanonical), relPath, byteSize, digest, variantId, 1};
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ComputeShaderMaterialKey(const fs::path& shaderRoot,
                                             const std::string& platform, std::uint32_t variantId,
                                             A::ContentKey& outKey) {
    const std::string variant = (variantId == 1) ? "UnlitColor" : "UnlitTextured";
    Bytes shaderInput;
    AppendRaw(shaderInput, std::string("JetEngineShaderABI/1/"));
    AppendRaw(shaderInput, platform);
    for (const std::string& file : {variant + ".vert.fsl", variant + ".frag.fsl",
                                    std::string("Unlit.srt.h"), std::string("shaders.list")}) {
        Bytes fileBytes;
        if (const auto r = ReadFileBytes(shaderRoot / file, fileBytes); !r) {
            return Fail(r.Code(), "Missing shader source file: " + file);
        }
        AppendRaw(shaderInput, file);
        AppendRaw(shaderInput, fileBytes);
    }
    outKey = HashBytes(shaderInput);
    return Core::RuntimeResult::Success();
}

} // namespace

Core::RuntimeResult CookProjectContent(const CookContentOptions& options,
                                       CookContentReport& outReport) {
    if (options.platform != "Windows" && options.platform != "Android") {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Unsupported target platform (expected Windows or Android).");
    }
    if (options.projectRoot.empty() || options.outputDir.empty()) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "projectRoot and outputDir are required.");
    }
    if (options.materialRoot.empty() && options.shaderRoot.empty()) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Either --material-root or --shader-root is required.");
    }

    std::error_code ec;
    const fs::path projectRoot = fs::weakly_canonical(options.projectRoot, ec);
    if (ec || !fs::is_directory(projectRoot)) {
        return Fail(Core::RuntimeResultCode::NotFound, "Project root directory does not exist.");
    }
    const fs::path contentDir = projectRoot / "Content";
    if (!fs::is_directory(contentDir)) {
        return Fail(Core::RuntimeResultCode::NotFound,
                    "Project Content/ directory does not exist.");
    }

    // 1. Discover .jettex, .jetmat, .jetmesh under Content/
    std::vector<std::string> texPaths;
    std::vector<std::string> matPaths;
    std::vector<std::string> meshPaths;
    std::set<std::string> seenFoldedPaths;

    for (const auto& entry : fs::recursive_directory_iterator(contentDir, ec)) {
        if (ec) {
            return Fail(Core::RuntimeResultCode::IoFailure,
                        "Failed to traverse Content/ directory.");
        }
        if (entry.is_symlink(ec)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Symlinks under Content/ are forbidden.");
        }
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        const std::string ext = entry.path().extension().string();
        if (ext != ".jettex" && ext != ".jetmat" && ext != ".jetmesh") {
            // Ignore .jetlevel, .jetmodel, .jetworld, raw .glb/.gltf/.png/.jpg, etc.
            continue;
        }
        const std::string relPath =
            NormalizeSlashes(entry.path().lexically_relative(projectRoot).generic_u8string());
        if (!seenFoldedPaths.insert(ToLowerAscii(relPath)).second) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Case-folding path collision under Content/: " + relPath);
        }
        if (ext == ".jettex") {
            texPaths.push_back(relPath);
        } else if (ext == ".jetmat") {
            matPaths.push_back(relPath);
        } else {
            meshPaths.push_back(relPath);
        }
    }

    std::sort(texPaths.begin(), texPaths.end());
    std::sort(matPaths.begin(), matPaths.end());
    std::sort(meshPaths.begin(), meshPaths.end());

    const std::size_t totalAssets = texPaths.size() + matPaths.size() + meshPaths.size();
    if (totalAssets > A::kMaxProjectCatalogAssets) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "Technical content catalog exceeds Asset::kMaxProjectCatalogAssets (16384).");
    }

    std::set<std::array<std::uint8_t, 16>> seenAssetIds;
    std::vector<CookedAssetRecord> cookedAssets;
    cookedAssets.reserve(totalAssets);

    // Phase 1: Cook .jettex -> JETCOOK1 Texture
    std::map<std::string, std::size_t> cookedTexByPath;
    for (const auto& relPath : texPaths) {
        Bytes rawBytes;
        if (const auto r = ReadFileBytes(projectRoot / fs::u8path(relPath), rawBytes); !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }
        HAF::JetTexData tex{};
        if (const auto r = HAF::DecodeJetTex({rawBytes.data(), rawBytes.size()}, tex); !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }
        if (!seenAssetIds.insert(tex.assetId.bytes).second) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Duplicate AssetId in " + relPath);
        }

        Bytes baseRgba8;
        if (const auto r = DecodeJetTexToRgba8(tex, baseRgba8); !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }

        std::vector<MipLevel> mips;
        if (const auto r = GenerateMipmapChain(baseRgba8, tex.width, tex.height, tex.colorSpace,
                                               tex.generateMipmaps, mips);
            !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }

        const std::uint32_t colorSpaceVal =
            (tex.colorSpace == HAF::JetTexColorSpace::Srgb) ? 1u : 0u;
        Bytes texInfo;
        for (const std::uint32_t v :
             {tex.width, tex.height, static_cast<std::uint32_t>(mips.size()),
              1u, // RGBA8
              colorSpaceVal, 0u, 0u, 0u}) {
            AppendU32(texInfo, v);
        }

        std::vector<Chunk> chunks;
        chunks.reserve(1 + mips.size());
        chunks.push_back(Chunk{4u, 1u, 32u, 0u, std::move(texInfo)});
        for (std::uint32_t level = 0; level < static_cast<std::uint32_t>(mips.size()); ++level) {
            auto& mip = mips[level];
            chunks.push_back(Chunk{3u, mip.height, mip.width * 4u, level, std::move(mip.rgba8)});
        }

        CookedAssetRecord rec{};
        if (const auto r =
                EncodeEnvelope("JetEngineAssetCooker/1/", "JETCOOK1", 1u, tex.assetId,
                               static_cast<std::uint32_t>(A::AssetKind::Texture), chunks, {}, rec);
            !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }
        rec.relPath = "Textures/" + A::ToString(rec.id) + ".jec";

        cookedTexByPath.emplace(relPath, cookedAssets.size());
        cookedAssets.push_back(std::move(rec));
    }

    // Cache loaded material packages & shader keys per variant (1 = UnlitColor, 2 = UnlitTextured)
    std::map<std::uint32_t, A::ContentKey> variantMaterialKey;
    std::map<std::uint32_t, CookedMaterialPackageRecord> emittedPackages;
    std::map<std::uint32_t, Bytes> emittedPackageBytes;
    std::map<std::uint32_t, CookedShaderRecord> emittedShaders;

    auto ensureVariantKey = [&](std::uint32_t variantId,
                                A::ContentKey& outKey) -> Core::RuntimeResult {
        const auto it = variantMaterialKey.find(variantId);
        if (it != variantMaterialKey.end()) {
            outKey = it->second;
            return Core::RuntimeResult::Success();
        }
        const std::string variantName = (variantId == 1) ? "UnlitColor" : "UnlitTextured";
        A::ContentKey key{};
        if (!options.materialRoot.empty()) {
            CookedMaterialPackageRecord pkg{};
            Bytes filamatBytes;
            if (const auto r = LoadCompiledMaterialPackage(options.materialRoot, options.platform,
                                                           variantId, pkg, filamatBytes);
                !r) {
                return r;
            }
            key = pkg.key;
            emittedPackages.emplace(variantId, std::move(pkg));
            emittedPackageBytes.emplace(variantId, std::move(filamatBytes));
        } else {
            if (const auto r =
                    ComputeShaderMaterialKey(options.shaderRoot, options.platform, variantId, key);
                !r) {
                return r;
            }
        }
        if (!options.shaderRoot.empty()) {
            emittedShaders.emplace(variantId, CookedShaderRecord{key, variantId, 1u, variantId,
                                                                 variantName + ".vert",
                                                                 variantName + ".frag"});
        }
        variantMaterialKey.emplace(variantId, key);
        outKey = key;
        return Core::RuntimeResult::Success();
    };

    // Phase 2: Cook .jetmat -> JETCOOK1 Material (projected to UnlitTextured / UnlitColor, packing only baseColorMap)
    std::map<std::string, std::size_t> cookedMatByPath;
    for (const auto& relPath : matPaths) {
        std::string tomlText;
        if (const auto r = ReadFileText(projectRoot / fs::u8path(relPath), tomlText); !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }
        HAF::JetMaterialDesc mat{};
        if (const auto r = ParseJetMaterialToml(tomlText, mat); !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }
        if (!seenAssetIds.insert(mat.assetId.bytes).second) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Duplicate AssetId in " + relPath);
        }

        // Validate that every declared texture map exists under Content/ (even though M7 only packs baseColorMap)
        for (const auto& [fieldName, texPath] :
             std::array<std::pair<const char*, const std::string*>, 5>{{
                 {"baseColorMap", &mat.textures.baseColorMap},
                 {"metallicRoughnessMap", &mat.textures.metallicRoughnessMap},
                 {"normalMap", &mat.textures.normalMap},
                 {"occlusionMap", &mat.textures.occlusionMap},
                 {"emissiveMap", &mat.textures.emissiveMap},
             }}) {
            if (!texPath->empty() && cookedTexByPath.find(*texPath) == cookedTexByPath.end()) {
                return Fail(Core::RuntimeResultCode::NotFound,
                            relPath + ": " + fieldName +
                                " texture not found in Content/: " + *texPath);
            }
        }

        const bool hasBaseColorMap = !mat.textures.baseColorMap.empty();
        const std::uint32_t variantId = hasBaseColorMap ? 2u : 1u;

        A::ContentKey materialKey{};
        if (const auto r = ensureVariantKey(variantId, materialKey); !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }

        Bytes matBytes;
        AppendU64(matBytes, variantId);
        AppendU32(matBytes, variantId);
        AppendU32(matBytes, hasBaseColorMap ? 1u : 0u);
        AppendRaw(matBytes, materialKey.bytes);

        Bytes depBytes;
        AppendRaw(depBytes, materialKey.bytes);

        std::vector<A::AssetId> deps;
        if (hasBaseColorMap) {
            const auto itTex = cookedTexByPath.find(mat.textures.baseColorMap);
            if (itTex == cookedTexByPath.end()) {
                return Fail(Core::RuntimeResultCode::NotFound,
                            relPath + ": baseColorMap texture not found in Content/: " +
                                mat.textures.baseColorMap);
            }
            const auto& texRec = cookedAssets[itTex->second];
            AppendRaw(matBytes, texRec.id.bytes);
            AppendRaw(depBytes, texRec.key.bytes);
            deps.push_back(texRec.id);
        }

        CookedAssetRecord rec{};
        if (const auto r =
                EncodeEnvelope("JetEngineAssetCooker/1/", "JETCOOK1", 1u, mat.assetId,
                               static_cast<std::uint32_t>(A::AssetKind::Material),
                               {Chunk{5u, 1u, 0u, 0u, std::move(matBytes)}}, depBytes, rec);
            !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }
        rec.relPath = "Materials/" + A::ToString(rec.id) + ".jec";
        rec.dependencies = std::move(deps);

        cookedMatByPath.emplace(relPath, cookedAssets.size());
        cookedAssets.push_back(std::move(rec));
    }

    // Phase 3: Cook .jetmesh -> JETCOOK3 Sectioned Mesh (project 48B -> 32B vertices, resolve slot defaultMaterialPath)
    for (const auto& relPath : meshPaths) {
        Bytes rawBytes;
        if (const auto r = ReadFileBytes(projectRoot / fs::u8path(relPath), rawBytes); !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }
        HAF::JetMeshData mesh{};
        if (const auto r = HAF::DecodeJetMesh({rawBytes.data(), rawBytes.size()}, mesh); !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }
        if (!seenAssetIds.insert(mesh.assetId.bytes).second) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Duplicate AssetId in " + relPath);
        }

        // Project 48B vertices (pos3 + normal3 + tangent4 + uv2) -> 32B (pos3 + normal3 + uv2)
        Bytes vertices32;
        vertices32.reserve(mesh.vertices.size() * 32u);
        for (const auto& v : mesh.vertices) {
            AppendFloat(vertices32, v.position[0]);
            AppendFloat(vertices32, v.position[1]);
            AppendFloat(vertices32, v.position[2]);
            AppendFloat(vertices32, v.normal[0]);
            AppendFloat(vertices32, v.normal[1]);
            AppendFloat(vertices32, v.normal[2]);
            AppendFloat(vertices32, v.uv[0]);
            AppendFloat(vertices32, v.uv[1]);
        }

        // Pack indices
        const std::uint32_t maxIndex = *std::max_element(mesh.indices.begin(), mesh.indices.end());
        const std::uint32_t indexStride = (maxIndex <= 65535u) ? 2u : 4u;
        Bytes indexBytes;
        indexBytes.reserve(mesh.indices.size() * indexStride);
        for (const std::uint32_t idx : mesh.indices) {
            if (indexStride == 2u) {
                indexBytes.push_back(static_cast<std::uint8_t>(idx & 0xFFu));
                indexBytes.push_back(static_cast<std::uint8_t>((idx >> 8) & 0xFFu));
            } else {
                AppendU32(indexBytes, idx);
            }
        }

        const bool cookLegacyV1 = ((mesh.flags & HAF::kJetMeshFlagLegacyCook1) != 0u) &&
                                  mesh.slots.size() == 1u && mesh.sections.size() == 1u;
        if (cookLegacyV1) {
            CookedAssetRecord rec{};
            if (const auto r =
                    EncodeEnvelope("JetEngineAssetCooker/1/", "JETCOOK1", 1u, mesh.assetId,
                                   static_cast<std::uint32_t>(A::AssetKind::Mesh),
                                   {
                                       Chunk{1u, static_cast<std::uint32_t>(mesh.vertices.size()),
                                             32u, 0u, std::move(vertices32)},
                                       Chunk{2u, static_cast<std::uint32_t>(mesh.indices.size()),
                                             indexStride, 0u, std::move(indexBytes)},
                                   },
                                   {}, rec);
                !r) {
                return Fail(r.Code(), relPath + ": " + r.Message());
            }
            rec.relPath = "Meshes/" + A::ToString(rec.id) + ".jec";
            cookedAssets.push_back(std::move(rec));
            continue;
        }

        // Resolve slot defaultMaterialPath -> AssetId + ContentKey
        Bytes slotBytes;
        slotBytes.reserve(mesh.slots.size() * 80u);
        std::vector<std::pair<A::AssetId, A::ContentKey>> defaultMats;
        defaultMats.reserve(mesh.slots.size());
        for (const auto& slot : mesh.slots) {
            const auto itMat = cookedMatByPath.find(slot.defaultMaterialPath);
            if (itMat == cookedMatByPath.end()) {
                return Fail(
                    Core::RuntimeResultCode::NotFound,
                    relPath + ": slot '" + slot.slotKey +
                        "' defaultMaterialPath not found in Content/: " + slot.defaultMaterialPath);
            }
            const auto& matRec = cookedAssets[itMat->second];
            std::array<char, 64> paddedKey{};
            std::copy(slot.slotKey.begin(), slot.slotKey.end(), paddedKey.begin());
            AppendRaw(slotBytes, paddedKey);
            AppendRaw(slotBytes, matRec.id.bytes);
            defaultMats.emplace_back(matRec.id, matRec.key);
        }

        std::sort(defaultMats.begin(), defaultMats.end(),
                  [](const auto& a, const auto& b) { return a.first.bytes < b.first.bytes; });
        defaultMats.erase(
            std::unique(defaultMats.begin(), defaultMats.end(),
                        [](const auto& a, const auto& b) { return a.first == b.first; }),
            defaultMats.end());

        Bytes sectionBytes;
        sectionBytes.reserve(mesh.sections.size() * 16u);
        for (const auto& sec : mesh.sections) {
            AppendU32(sectionBytes, sec.firstIndex);
            AppendU32(sectionBytes, sec.indexCount);
            AppendU32(sectionBytes, sec.slotIndex);
            AppendU32(sectionBytes, 0u);
        }

        Bytes depsBytes;
        Bytes keyDeps;
        depsBytes.reserve(defaultMats.size() * 48u);
        keyDeps.reserve(defaultMats.size() * 32u);
        std::vector<A::AssetId> depIds;
        depIds.reserve(defaultMats.size());
        for (const auto& [matId, matKey] : defaultMats) {
            AppendRaw(depsBytes, matId.bytes);
            AppendRaw(depsBytes, matKey.bytes);
            AppendRaw(keyDeps, matKey.bytes);
            depIds.push_back(matId);
        }

        CookedAssetRecord rec{};
        if (const auto r = EncodeEnvelope(
                "JetMeshSectionsCook/1/", "JETCOOK3", A::kCookedEnvelopeVersion3, mesh.assetId,
                static_cast<std::uint32_t>(A::AssetKind::Mesh),
                {
                    Chunk{1u, static_cast<std::uint32_t>(mesh.vertices.size()), 32u, 0u,
                          std::move(vertices32)},
                    Chunk{2u, static_cast<std::uint32_t>(mesh.indices.size()), indexStride, 0u,
                          std::move(indexBytes)},
                    Chunk{A::kChunkTagMeshSlots, static_cast<std::uint32_t>(mesh.slots.size()), 80u,
                          0u, std::move(slotBytes)},
                    Chunk{A::kChunkTagMeshSections,
                          static_cast<std::uint32_t>(mesh.sections.size()), 16u, 0u,
                          std::move(sectionBytes)},
                    Chunk{A::kChunkTagDeps, static_cast<std::uint32_t>(defaultMats.size()), 48u, 0u,
                          std::move(depsBytes)},
                },
                keyDeps, rec);
            !r) {
            return Fail(r.Code(), relPath + ": " + r.Message());
        }

        // Extra verification with DecodeMeshSections
        const A::CookedPayloadDesc expected{rec.id, rec.key, rec.digest, A::AssetKind::Mesh,
                                            rec.byteSize};
        A::CookedPayloadView view{};
        if (const auto r =
                A::ValidateCookedPayload({rec.bytes.data(), rec.bytes.size()}, expected, {}, view);
            !r) {
            return Fail(r.Code(), relPath + ": cooked mesh failed validation.");
        }
        A::MeshSectionsView secView{};
        if (const auto r = A::DecodeMeshSections(view, secView); !r) {
            return Fail(r.Code(), relPath + ": cooked mesh failed DecodeMeshSections.");
        }

        rec.relPath = "Meshes/" + A::ToString(rec.id) + ".jec";
        rec.dependencies = std::move(depIds);
        cookedAssets.push_back(std::move(rec));
    }

    // Sort outputs deterministically
    std::sort(cookedAssets.begin(), cookedAssets.end(),
              [](const CookedAssetRecord& a, const CookedAssetRecord& b) {
                  return a.relPath < b.relPath;
              });

    std::vector<CookedShaderRecord> shadersList;
    for (const auto& [_, sh] : emittedShaders) {
        shadersList.push_back(sh);
    }
    std::sort(shadersList.begin(), shadersList.end(),
              [](const CookedShaderRecord& a, const CookedShaderRecord& b) {
                  return a.key.bytes < b.key.bytes;
              });

    std::vector<CookedMaterialPackageRecord> packagesList;
    for (const auto& [_, pkg] : emittedPackages) {
        packagesList.push_back(pkg);
    }
    std::sort(packagesList.begin(), packagesList.end(),
              [](const CookedMaterialPackageRecord& a, const CookedMaterialPackageRecord& b) {
                  return a.key.bytes < b.key.bytes;
              });

    // Write cooked .jec files and Materials/*.filamat
    const fs::path outDir = options.outputDir;
    fs::create_directories(outDir, ec);
    if (ec) {
        return Fail(Core::RuntimeResultCode::IoFailure, "Failed to create cook output directory.");
    }

    for (const auto& rec : cookedAssets) {
        if (const auto r = WriteFileBytes(outDir / fs::u8path(rec.relPath), rec.bytes); !r) {
            return r;
        }
    }
    for (const auto& [variantId, pkg] : emittedPackages) {
        if (const auto r =
                WriteFileBytes(outDir / fs::u8path(pkg.path), emittedPackageBytes.at(variantId));
            !r) {
            return r;
        }
    }

    // Emit manifest.json and index.txt
    std::string indexText;
    std::string manifestText =
        "{\"SchemaVersion\":1,\"Profile\":\"cooker-v1-" + options.platform + "\",\"Assets\":[";
    for (std::size_t i = 0; i < cookedAssets.size(); ++i) {
        const auto& a = cookedAssets[i];
        indexText += a.relPath + " " + std::to_string(a.kind) + " " + A::ToString(a.id) + " " +
                     A::ToString(a.key) + " " + A::ToString(a.digest) + " " +
                     std::to_string(a.byteSize) + "\n";
        if (i != 0)
            manifestText += ",";
        manifestText += "{\"Id\":\"" + A::ToString(a.id) + "\",\"Kind\":" + std::to_string(a.kind) +
                        ",\"Key\":\"" + A::ToString(a.key) + "\",\"Digest\":\"" +
                        A::ToString(a.digest) + "\",\"Path\":\"" + a.relPath +
                        "\",\"ByteSize\":" + std::to_string(a.byteSize) + ",\"Dependencies\":[";
        for (std::size_t d = 0; d < a.dependencies.size(); ++d) {
            if (d != 0)
                manifestText += ",";
            manifestText += "\"" + A::ToString(a.dependencies[d]) + "\"";
        }
        manifestText += "]}";
    }
    manifestText += "],\"Shaders\":[";
    for (std::size_t s = 0; s < shadersList.size(); ++s) {
        const auto& sh = shadersList[s];
        if (s != 0)
            manifestText += ",";
        manifestText += "{\"Key\":\"" + A::ToString(sh.key) +
                        "\",\"LayoutKey\":" + std::to_string(sh.layoutKey) +
                        ",\"LayoutVersion\":" + std::to_string(sh.layoutVersion) +
                        ",\"Variant\":" + std::to_string(sh.variant) + ",\"Vertex\":\"" +
                        sh.vertex + "\",\"Fragment\":\"" + sh.fragment + "\"}";
    }
    manifestText += "],\"materialPackages\":[";
    for (std::size_t p = 0; p < packagesList.size(); ++p) {
        const auto& pkg = packagesList[p];
        if (p != 0)
            manifestText += ",";
        manifestText += "{\"key\":\"" + A::ToString(pkg.key) + "\",\"path\":\"" + pkg.path +
                        "\",\"byteSize\":" + std::to_string(pkg.byteSize) + ",\"digest\":\"" +
                        A::ToString(pkg.digest) +
                        "\",\"materialVariant\":" + std::to_string(pkg.materialVariant) +
                        ",\"layoutVersion\":" + std::to_string(pkg.layoutVersion) + "}";
    }
    manifestText += "]}\n";

    const fs::path manifestPath = outDir / "manifest.json";
    if (const auto r = WriteFileText(outDir / "index.txt", indexText); !r) {
        return r;
    }
    if (const auto r = WriteFileText(manifestPath, manifestText); !r) {
        return r;
    }

    outReport.cookedTextures = texPaths.size();
    outReport.cookedMaterials = matPaths.size();
    outReport.cookedMeshes = meshPaths.size();
    outReport.manifestPath = manifestPath;
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::AssetCooker
