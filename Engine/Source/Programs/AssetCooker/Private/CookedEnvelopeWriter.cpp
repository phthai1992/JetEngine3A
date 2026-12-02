#include "CookedEnvelopeWriter.h"

#include "CookedPayload.h"
#include "ImportCommon.h"

#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {

namespace {

namespace A = JetEngine::Asset;
namespace fs = std::filesystem;

// The header's AppendRaw template is intended for trivially-copyable fixed-size types
// (e.g. std::array). These overloads preserve the original byte-exact semantics for
// strings and byte buffers.
void AppendRaw(Bytes& out, const std::string& s) {
    out.insert(out.end(), s.begin(), s.end());
}

void AppendRaw(Bytes& out, const std::vector<std::uint8_t>& v) {
    out.insert(out.end(), v.begin(), v.end());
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

} // namespace

Asset::ContentKey HashBytes(const Bytes& bytes) noexcept {
    return A::ComputeSha256({bytes.data(), bytes.size()});
}

Core::RuntimeResult EncodeEnvelope(const char* toolTag, const char* magic, std::uint32_t version,
                                   Asset::AssetId id, Asset::AssetTypeId typeId,
                                   const std::vector<CookedChunkInput>& chunks,
                                   const Bytes& dependency,
                                   const Asset::AssetPayloadRegistry& registry,
                                   CookedAssetRecord& outRecord) {
    if (!typeId.IsValid()) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "EncodeEnvelope requires a valid AssetTypeId.");
    }
    Asset::AssetKind builtInKind = Asset::AssetKind::Mesh;
    const bool isBuiltIn = Asset::FromAssetTypeId(typeId, builtInKind);
    const std::uint32_t wireKind =
        isBuiltIn ? static_cast<std::uint32_t>(builtInKind) : typeId.value;

    Bytes canonical;
    const std::string tool = toolTag;
    AppendRaw(canonical, tool);
    AppendRaw(canonical, id.bytes);
    AppendU32(canonical, wireKind);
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
    out.kind = wireKind;
    out.typeId = typeId;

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
    AppendU32(out.bytes, wireKind);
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

    A::CookedPayloadDesc expected{out.id, out.key, out.digest, builtInKind, out.byteSize};
    expected.typeId = typeId;
    A::CookedPayloadView view{};
    if (const auto r = A::ValidateCookedPayload({out.bytes.data(), out.bytes.size()}, expected, {},
                                                registry, view);
        !r) {
        return Fail(r.Code(), "Generated cooked payload failed validation: " + r.Message());
    }

    outRecord = std::move(out);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult EncodeEnvelope(const char* toolTag, const char* magic, std::uint32_t version,
                                   Asset::AssetId id, std::uint32_t kind,
                                   const std::vector<CookedChunkInput>& chunks,
                                   const Bytes& dependency,
                                   CookedAssetRecord& outRecord) {
    return EncodeEnvelope(toolTag, magic, version, id,
                          Asset::ToAssetTypeId(static_cast<Asset::AssetKind>(kind)), chunks,
                          dependency, Asset::DefaultAssetPayloadRegistry(), outRecord);
}

const char* VariantNameForId(std::uint32_t variantId) noexcept {
    switch (variantId) {
    case 1u:
        return "UnlitColor";
    case 2u:
        return "UnlitTextured";
    case 3u:
        return "StandardPbr";
    case 4u:
        return "StandardPbrMasked";
    case 5u:
        return "StandardPbrTransparent";
    default:
        return {};
    }
}

Core::RuntimeResult LoadCompiledMaterialPackage(const std::filesystem::path& materialRoot,
                                                const std::string& platform,
                                                std::uint32_t variantId,
                                                CookedMaterialPackageRecord& outPkg,
                                                Bytes& outBytes) {
    const std::string variant = VariantNameForId(variantId);
    if (variant.empty()) {
        return Fail(Core::RuntimeResultCode::InvalidArgument, "Unsupported material variant.");
    }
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

Core::RuntimeResult ComputeShaderMaterialKey(const std::filesystem::path& shaderRoot,
                                             const std::string& platform, std::uint32_t variantId,
                                             Asset::ContentKey& outKey) {
    const std::string variantName = VariantNameForId(variantId);
    if (variantName.empty()) {
        return Fail(Core::RuntimeResultCode::InvalidArgument, "Unsupported material variant.");
    }
    const std::string shaderStem = (variantId == 1u) ? "UnlitColor" : "UnlitTextured";
    Bytes shaderInput;
    AppendRaw(shaderInput, std::string("JetEngineShaderABI/1/"));
    AppendRaw(shaderInput, platform);
    if (variantId >= 3u) {
        AppendRaw(shaderInput, variantName);
    }
    for (const std::string& file : {shaderStem + ".vert.fsl", shaderStem + ".frag.fsl",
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

} // namespace JetEngine::AssetCooker
