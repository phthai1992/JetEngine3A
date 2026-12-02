#include "ContentCooker.h"
#include "CookedPayload.h"
#include "EnvImporter.h"
#include "GltfImporter.h"
#include "ImageImporter.h"
#include "ImportCommon.h"
#include "MeshSections.h"
#include "ProjectContent.h"
#include "Reimporter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <locale>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
using Bytes = std::vector<std::uint8_t>;
namespace A = JetEngine::Asset;
namespace fs = std::filesystem;
void U32(Bytes& b, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        b.push_back(static_cast<std::uint8_t>(v >> (i * 8)));
}
void U64(Bytes& b, std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i)
        b.push_back(static_cast<std::uint8_t>(v >> (i * 8)));
}
void Float(Bytes& b, float value) {
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
    if (!std::isfinite(value))
        throw std::runtime_error("non-finite vertex scalar");
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, 4);
    U32(b, bits);
}
template <class T> void Raw(Bytes& out, const T& bytes) {
    out.insert(out.end(), bytes.begin(), bytes.end());
}
A::ContentKey Hash(const Bytes& bytes) {
    return A::ComputeSha256({bytes.data(), bytes.size()});
}
std::string Hex(const A::ContentKey& key) {
    return A::ToString(key);
}
Bytes Read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("source file missing");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
void Write(const fs::path& path, const Bytes& bytes) {
    if (fs::exists(path) && Read(path) == bytes)
        return;
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    if (!file)
        throw std::runtime_error("output write failed");
}
void Text(const fs::path& path, const std::string& text) {
    Write(path, Bytes(text.begin(), text.end()));
}
struct Chunk {
    std::uint32_t tag, count, stride, aux;
    Bytes bytes;
};
struct Cooked {
    A::AssetId id;
    A::ContentKey key, digest;
    std::uint32_t kind;
    Bytes bytes;
    std::string path;
    std::vector<std::string> dependencies;
};
Cooked EncodeEnvelope(const char* toolTag, const char* magic, std::uint32_t version, A::AssetId id,
                      std::uint32_t kind, const std::vector<Chunk>& chunks,
                      const Bytes& dependency) {
    Bytes canonical;
    const std::string tool = toolTag;
    Raw(canonical, tool);
    Raw(canonical, id.bytes);
    U32(canonical, kind);
    for (const auto& chunk : chunks) {
        U32(canonical, chunk.tag);
        U32(canonical, chunk.count);
        U32(canonical, chunk.stride);
        U32(canonical, chunk.aux);
        U64(canonical, chunk.bytes.size());
        Raw(canonical, chunk.bytes);
    }
    Raw(canonical, dependency);
    Cooked out{id, Hash(canonical), {}, kind, {}, {}, {}};
    const std::string hdrMagic = magic;
    Raw(out.bytes, hdrMagic);
    U32(out.bytes, version);
    U32(out.bytes, 96);
    Raw(out.bytes, id.bytes);
    Raw(out.bytes, out.key.bytes);
    std::uint64_t length = 96 + 32 * chunks.size();
    for (const auto& chunk : chunks)
        length += chunk.bytes.size();
    U64(out.bytes, length);
    U64(out.bytes, 96);
    U32(out.bytes, static_cast<std::uint32_t>(chunks.size()));
    U32(out.bytes, kind);
    U64(out.bytes, 0);
    std::uint64_t offset = 96 + 32 * chunks.size();
    for (const auto& chunk : chunks) {
        U32(out.bytes, chunk.tag);
        U32(out.bytes, chunk.count);
        U64(out.bytes, offset);
        U64(out.bytes, chunk.bytes.size());
        U32(out.bytes, chunk.stride);
        U32(out.bytes, chunk.aux);
        offset += chunk.bytes.size();
    }
    for (const auto& chunk : chunks)
        Raw(out.bytes, chunk.bytes);
    out.digest = Hash(out.bytes);
    A::CookedPayloadDesc expected{id, out.key, out.digest, static_cast<A::AssetKind>(kind),
                                  out.bytes.size()};
    A::CookedPayloadView view;
    if (!A::ValidateCookedPayload({out.bytes.data(), out.bytes.size()}, expected, {}, view))
        throw std::runtime_error("generated payload failed validation");
    return out;
}
Cooked Encode(A::AssetId id, std::uint32_t kind, const std::vector<Chunk>& chunks,
              const Bytes& dependency) {
    return EncodeEnvelope("JetEngineAssetCooker/1/", "JETCOOK1", 1, id, kind, chunks, dependency);
}
struct Input {
    A::AssetId mesh, texture, material;
    std::uint32_t vertexCount = 0, indexCount = 0, width = 0, height = 0, colorSpace = 0,
                  variant = 0;
    Bytes vertices, pixels;
    std::vector<std::uint32_t> indices;
};
void Expect(std::istream& in, const char* expected) {
    std::string value;
    if (!(in >> value) || value != expected)
        throw std::runtime_error("invalid source grammar");
}
std::uint32_t Count(std::istream& in, std::uint32_t maximum) {
    std::uint64_t value = 0;
    if (!(in >> value) || !value || value > maximum)
        throw std::runtime_error("source count exceeds admission bound");
    return static_cast<std::uint32_t>(value);
}
A::AssetId Id(std::istream& in) {
    std::string text;
    A::AssetId id;
    if (!(in >> text) || !A::TryParseAssetId(text, id))
        throw std::runtime_error("invalid authored AssetId");
    return id;
}
bool ValidIdentifierKey(const std::string& key) {
    return !key.empty() && key.size() <= 64 && key[0] >= 'a' && key[0] <= 'z' &&
           std::all_of(key.begin(), key.end(), [](unsigned char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
           });
}
void ParseMeshGeometry(std::istream& in, std::uint32_t& vertexCount, std::uint32_t& indexCount,
                       Bytes& vertices, std::vector<std::uint32_t>& indices) {
    Expect(in, "vertices");
    vertexCount = Count(in, 1024 * 1024);
    if (vertexCount < 3)
        throw std::runtime_error("mesh requires at least 3 vertices");
    vertices.reserve(std::size_t(vertexCount) * 32);
    for (std::uint64_t i = 0; i < std::uint64_t(vertexCount) * 8; ++i) {
        float value = 0;
        if (!(in >> value))
            throw std::runtime_error("invalid vertex scalar");
        Float(vertices, value);
    }
    Expect(in, "indices");
    indexCount = Count(in, 3 * 1024 * 1024);
    if (indexCount % 3)
        throw std::runtime_error("indices must form triangles");
    indices.reserve(indexCount);
    for (std::uint32_t i = 0; i < indexCount; ++i) {
        std::uint64_t value = 0;
        if (!(in >> value) || value >= vertexCount)
            throw std::runtime_error("index out of bounds");
        indices.push_back(static_cast<std::uint32_t>(value));
    }
}
void PackIndices(const std::vector<std::uint32_t>& indices, std::uint32_t& indexStride,
                 Bytes& outBytes) {
    indexStride = *std::max_element(indices.begin(), indices.end()) <= 65535 ? 2U : 4U;
    outBytes.clear();
    outBytes.reserve(indices.size() * indexStride);
    for (auto value : indices) {
        if (indexStride == 2) {
            outBytes.push_back(static_cast<std::uint8_t>(value));
            outBytes.push_back(static_cast<std::uint8_t>(value >> 8));
        } else
            U32(outBytes, value);
    }
}
Input Parse(const fs::path& path) {
    std::ifstream in(path);
    in.imbue(std::locale::classic());
    if (!in)
        throw std::runtime_error("source missing");
    Input out;
    Expect(in, "JETSCENE1");
    Expect(in, "mesh");
    out.mesh = Id(in);
    Expect(in, "texture");
    out.texture = Id(in);
    Expect(in, "material");
    out.material = Id(in);
    if (out.mesh == out.texture || out.mesh == out.material || out.texture == out.material)
        throw std::runtime_error("duplicate authored AssetId");
    ParseMeshGeometry(in, out.vertexCount, out.indexCount, out.vertices, out.indices);
    Expect(in, "image");
    out.width = Count(in, 4096);
    out.height = Count(in, 4096);
    std::string color;
    in >> color;
    if (color != "srgb" && color != "linear")
        throw std::runtime_error("unknown color space");
    out.colorSpace = color == "srgb" ? 1 : 0;
    const auto pixels = std::uint64_t(out.width) * out.height * 4;
    if (pixels > 64ULL * 1024 * 1024)
        throw std::runtime_error("texture exceeds source payload bound");
    out.pixels.reserve(static_cast<std::size_t>(pixels));
    for (std::uint64_t i = 0; i < pixels; ++i) {
        unsigned value = 0;
        if (!(in >> value) || value > 255)
            throw std::runtime_error("invalid RGBA8 scalar");
        out.pixels.push_back(static_cast<std::uint8_t>(value));
    }
    Expect(in, "material_variant");
    out.variant = Count(in, 2);
    std::string extra;
    if (in >> extra)
        throw std::runtime_error("unexpected trailing source field");
    return out;
}
struct Mesh2Slot {
    std::string key;
    A::AssetId defaultMaterial{};
    bool used = false;
};
struct Mesh2SectionRaw {
    std::uint32_t firstIndex = 0, indexCount = 0;
    std::string slotKey;
};
struct Mesh2Input {
    A::AssetId mesh{};
    std::uint32_t vertexCount = 0, indexCount = 0;
    Bytes vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Mesh2Slot> slots;
    std::vector<Mesh2SectionRaw> rawSections;
};
Mesh2Input ParseMesh2(const fs::path& path) {
    std::ifstream in(path);
    in.imbue(std::locale::classic());
    if (!in)
        throw std::runtime_error("source missing");
    Mesh2Input out;
    Expect(in, "JETMESH2");
    Expect(in, "mesh");
    out.mesh = Id(in);
    ParseMeshGeometry(in, out.vertexCount, out.indexCount, out.vertices, out.indices);
    Expect(in, "slots");
    const auto slotCount = Count(in, A::kMaxMeshSlots);
    std::set<std::string> seenKeys;
    for (std::uint32_t i = 0; i < slotCount; ++i) {
        Mesh2Slot s{};
        std::string defText;
        if (!(in >> s.key >> defText) || !ValidIdentifierKey(s.key) ||
            !seenKeys.insert(s.key).second)
            throw std::runtime_error("invalid or duplicate slot key");
        if (defText != "none" && !A::TryParseAssetId(defText, s.defaultMaterial))
            throw std::runtime_error("invalid slot default material");
        if (s.defaultMaterial == out.mesh)
            throw std::runtime_error("mesh cannot default-bind itself");
        out.slots.push_back(std::move(s));
    }
    Expect(in, "sections");
    const auto secCount = Count(in, A::kMaxMeshSections);
    for (std::uint32_t i = 0; i < secCount; ++i) {
        std::uint64_t first = 0, count = 0;
        std::string slotKey;
        if (!(in >> first >> count >> slotKey) || !count || (count % 3) != 0 ||
            first > out.indexCount || count > out.indexCount - first)
            throw std::runtime_error("invalid mesh section range");
        out.rawSections.push_back({static_cast<std::uint32_t>(first),
                                   static_cast<std::uint32_t>(count), std::move(slotKey)});
    }
    std::string extra;
    if (in >> extra)
        throw std::runtime_error("unexpected trailing source field");
    std::sort(out.slots.begin(), out.slots.end(),
              [](const Mesh2Slot& a, const Mesh2Slot& b) { return a.key < b.key; });
    std::sort(out.rawSections.begin(), out.rawSections.end(),
              [](const Mesh2SectionRaw& a, const Mesh2SectionRaw& b) {
                  return a.firstIndex < b.firstIndex;
              });
    std::uint32_t cursor = 0;
    for (const auto& sec : out.rawSections) {
        if (sec.firstIndex != cursor)
            throw std::runtime_error("mesh sections must partition index buffer cleanly");
        cursor += sec.indexCount;
        auto it = std::find_if(out.slots.begin(), out.slots.end(),
                               [&](const Mesh2Slot& s) { return s.key == sec.slotKey; });
        if (it == out.slots.end() || !it->defaultMaterial.IsValid())
            throw std::runtime_error("section references unknown slot or zero default material");
        it->used = true;
    }
    if (cursor != out.indexCount)
        throw std::runtime_error("mesh sections incomplete index partition");
    return out;
}
struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    bool boolVal = false;
    std::uint64_t numVal = 0;
    std::string strVal;
    std::vector<JsonValue> arrVal;
    std::map<std::string, JsonValue> objVal;
};
struct JsonReader {
    const std::string& src;
    std::size_t pos = 0;
    void Skip() {
        while (pos < src.size() &&
               (src[pos] == ' ' || src[pos] == '\t' || src[pos] == '\r' || src[pos] == '\n'))
            ++pos;
    }
    char Peek() {
        Skip();
        if (pos >= src.size())
            throw std::runtime_error("unexpected EOF in JSON");
        return src[pos];
    }
    void Consume(char c) {
        if (Peek() != c)
            throw std::runtime_error("unexpected JSON character");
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
                char e = src[pos++];
                out.push_back(e);
            } else
                out.push_back(c);
        }
        throw std::runtime_error("unterminated JSON string");
    }
    JsonValue ReadVal() {
        char c = Peek();
        if (c == '"') {
            JsonValue v;
            v.type = JsonValue::Type::String;
            v.strVal = ReadStr();
            return v;
        }
        if (c == '{') {
            Consume('{');
            JsonValue v;
            v.type = JsonValue::Type::Object;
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
            JsonValue v;
            v.type = JsonValue::Type::Array;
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
            if (src.compare(pos, 4, "true"))
                throw std::runtime_error("invalid JSON token");
            pos += 4;
            JsonValue v;
            v.type = JsonValue::Type::Bool;
            v.boolVal = true;
            return v;
        }
        if (c == 'f') {
            if (src.compare(pos, 5, "false"))
                throw std::runtime_error("invalid JSON token");
            pos += 5;
            JsonValue v;
            v.type = JsonValue::Type::Bool;
            v.boolVal = false;
            return v;
        }
        if (c == 'n') {
            if (src.compare(pos, 4, "null"))
                throw std::runtime_error("invalid JSON token");
            pos += 4;
            return {};
        }
        if (c >= '0' && c <= '9') {
            std::uint64_t val = 0;
            while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9') {
                std::uint64_t d = static_cast<std::uint64_t>(src[pos++] - '0');
                if (val > (UINT64_MAX - d) / 10)
                    throw std::runtime_error("JSON integer overflow");
                val = val * 10 + d;
            }
            JsonValue v;
            v.type = JsonValue::Type::Number;
            v.numVal = val;
            return v;
        }
        throw std::runtime_error("unexpected JSON value");
    }
};
struct ManifestAsset {
    A::AssetId id{};
    std::uint32_t kind = 0;
    A::ContentKey key{}, digest{};
    std::string path;
    std::uint64_t byteSize = 0;
    std::vector<A::AssetId> dependencies;
};
struct ManifestShader {
    A::ContentKey key{};
    std::uint64_t layoutKey = 0;
    std::uint32_t layoutVersion = 0, variant = 0;
    std::string vertex, fragment;
};
struct ManifestMaterialPackage {
    A::ContentKey key{};
    std::string path;
    std::uint64_t byteSize = 0;
    A::ContentKey digest{};
    std::uint32_t materialVariant = 0, layoutVersion = 1;
};
struct TechnicalCatalog {
    fs::path rootDir;
    std::vector<ManifestAsset> assets;
    std::vector<ManifestShader> shaders;
    std::vector<ManifestMaterialPackage> materialPackages;
};
bool PortableRelPath(const std::string& p) {
    if (p.empty() || p[0] == '/' || p.find("//") != std::string::npos ||
        p.find("..") != std::string::npos || p.find('\\') != std::string::npos)
        return false;
    return true;
}
std::string MaterialPackagesJson(const std::vector<ManifestMaterialPackage>& packages) {
    std::string out = "[";
    for (std::size_t i = 0; i < packages.size(); ++i) {
        const auto& p = packages[i];
        if (i)
            out += ",";
        out += "{\"key\":\"" + Hex(p.key) + "\",\"path\":\"" + p.path +
               "\",\"byteSize\":" + std::to_string(p.byteSize) + ",\"digest\":\"" + Hex(p.digest) +
               "\",\"materialVariant\":" + std::to_string(p.materialVariant) +
               ",\"layoutVersion\":" + std::to_string(p.layoutVersion) + "}";
    }
    out += "]";
    return out;
}
void LoadCompiledMaterialPackage(const fs::path& materialRoot, const std::string& platform,
                                 std::uint32_t variantId, ManifestMaterialPackage& outPkg,
                                 Bytes& outBytes) {
    std::string variant;
    switch (variantId) {
    case 1:
        variant = "UnlitColor";
        break;
    case 2:
        variant = "UnlitTextured";
        break;
    case 3:
        variant = "StandardPbr";
        break;
    case 4:
        variant = "StandardPbrMasked";
        break;
    case 5:
        variant = "StandardPbrTransparent";
        break;
    default:
        throw std::runtime_error("unsupported material variant");
    }
    const std::string relPath = "Materials/" + variant + ".filamat";
    outBytes = Read(materialRoot / (variant + ".filamat"));
    if (outBytes.empty())
        throw std::runtime_error("empty compiled material package");
    const A::ContentKey digest = Hash(outBytes);
    const std::uint64_t byteSize = outBytes.size();
    const fs::path manifestPath = materialRoot / "materials-manifest.json";
    if (fs::exists(manifestPath)) {
        const Bytes mRaw = Read(manifestPath);
        const std::string mText(mRaw.begin(), mRaw.end());
        JsonReader reader{mText, 0};
        JsonValue root = reader.ReadVal();
        reader.Skip();
        if (reader.pos != mText.size() || root.type != JsonValue::Type::Object)
            throw std::runtime_error("invalid materials-manifest.json");
        auto itPlat = root.objVal.find("platform");
        if (itPlat != root.objVal.end() && itPlat->second.type == JsonValue::Type::String &&
            itPlat->second.strVal != platform) {
            throw std::runtime_error("compiled materials platform mismatch");
        }
        auto itMats = root.objVal.find("materials");
        if (itMats == root.objVal.end() || itMats->second.type != JsonValue::Type::Array)
            throw std::runtime_error("missing materials in materials-manifest.json");
        bool matched = false;
        for (const auto& item : itMats->second.arrVal) {
            if (item.type != JsonValue::Type::Object)
                continue;
            auto itName = item.objVal.find("name");
            if (itName == item.objVal.end() || itName->second.type != JsonValue::Type::String ||
                itName->second.strVal != variant)
                continue;
            auto itSize = item.objVal.find("byteSize");
            auto itSha = item.objVal.find("sha256");
            if (itSize == item.objVal.end() || itSize->second.type != JsonValue::Type::Number ||
                itSize->second.numVal != byteSize)
                throw std::runtime_error("filamat manifest byteSize mismatch");
            A::ContentKey expectedDigest{};
            if (itSha == item.objVal.end() || itSha->second.type != JsonValue::Type::String ||
                !A::TryParseContentKey(itSha->second.strVal, expectedDigest) ||
                expectedDigest != digest) {
                throw std::runtime_error("filamat manifest sha256 mismatch");
            }
            matched = true;
            break;
        }
        if (!matched)
            throw std::runtime_error("material missing from materials-manifest.json");
    }
    Bytes pkgCanonical;
    Raw(pkgCanonical, std::string("JetEngineMaterialPackage/1/"));
    Raw(pkgCanonical, platform);
    Raw(pkgCanonical, std::string("/"));
    Raw(pkgCanonical, variant);
    Raw(pkgCanonical, std::string("/"));
    Raw(pkgCanonical, digest.bytes);
    outPkg = {Hash(pkgCanonical), relPath, byteSize, digest, variantId, 1};
}
TechnicalCatalog ParseTechnicalCatalog(const fs::path& manifestPath) {
    const Bytes raw = Read(manifestPath);
    const std::string text(raw.begin(), raw.end());
    JsonReader reader{text, 0};
    JsonValue root = reader.ReadVal();
    reader.Skip();
    if (reader.pos != text.size() || root.type != JsonValue::Type::Object)
        throw std::runtime_error("invalid technical asset-manifest root");
    TechnicalCatalog cat;
    cat.rootDir = manifestPath.has_parent_path() ? manifestPath.parent_path() : fs::current_path();
    auto itAssets = root.objVal.find("Assets");
    if (itAssets == root.objVal.end() || itAssets->second.type != JsonValue::Type::Array)
        throw std::runtime_error("missing Assets in technical manifest");
    std::set<std::array<std::uint8_t, 16>> seenIds;
    for (const auto& item : itAssets->second.arrVal) {
        if (item.type != JsonValue::Type::Object)
            throw std::runtime_error("invalid Asset entry");
        const auto getStr = [&](const char* k) {
            auto it = item.objVal.find(k);
            if (it == item.objVal.end() || it->second.type != JsonValue::Type::String)
                throw std::runtime_error("missing manifest string field");
            return it->second.strVal;
        };
        const auto getNum = [&](const char* k) {
            auto it = item.objVal.find(k);
            if (it == item.objVal.end() || it->second.type != JsonValue::Type::Number)
                throw std::runtime_error("missing manifest numeric field");
            return it->second.numVal;
        };
        ManifestAsset ma{};
        if (!A::TryParseAssetId(getStr("Id"), ma.id) ||
            !A::TryParseContentKey(getStr("Key"), ma.key) ||
            !A::TryParseContentKey(getStr("Digest"), ma.digest))
            throw std::runtime_error("invalid manifest identity");
        if (!seenIds.insert(ma.id.bytes).second)
            throw std::runtime_error("duplicate manifest asset ID");
        ma.kind = static_cast<std::uint32_t>(getNum("Kind"));
        ma.byteSize = getNum("ByteSize");
        ma.path = getStr("Path");
        if (!PortableRelPath(ma.path) || !ma.kind || ma.kind > 5 || !ma.byteSize)
            throw std::runtime_error("invalid manifest asset descriptor");
        auto itDeps = item.objVal.find("Dependencies");
        if (itDeps != item.objVal.end()) {
            if (itDeps->second.type != JsonValue::Type::Array)
                throw std::runtime_error("invalid Dependencies");
            for (const auto& d : itDeps->second.arrVal) {
                A::AssetId depId{};
                if (d.type != JsonValue::Type::String || !A::TryParseAssetId(d.strVal, depId))
                    throw std::runtime_error("invalid manifest dependency ID");
                ma.dependencies.push_back(depId);
            }
        }
        cat.assets.push_back(std::move(ma));
    }
    auto itShaders = root.objVal.find("Shaders");
    if (itShaders != root.objVal.end()) {
        if (itShaders->second.type != JsonValue::Type::Array)
            throw std::runtime_error("invalid Shaders in technical manifest");
        std::set<std::array<std::uint8_t, 32>> seenShaders;
        for (const auto& item : itShaders->second.arrVal) {
            if (item.type != JsonValue::Type::Object)
                throw std::runtime_error("invalid Shader entry");
            const auto getStr = [&](const char* k) {
                auto it = item.objVal.find(k);
                if (it == item.objVal.end() || it->second.type != JsonValue::Type::String)
                    throw std::runtime_error("missing shader string field");
                return it->second.strVal;
            };
            const auto getNum = [&](const char* k) {
                auto it = item.objVal.find(k);
                if (it == item.objVal.end() || it->second.type != JsonValue::Type::Number)
                    throw std::runtime_error("missing shader numeric field");
                return it->second.numVal;
            };
            ManifestShader ms{};
            if (!A::TryParseContentKey(getStr("Key"), ms.key) ||
                !seenShaders.insert(ms.key.bytes).second)
                throw std::runtime_error("invalid/duplicate shader key");
            ms.layoutKey = getNum("LayoutKey");
            ms.layoutVersion = static_cast<std::uint32_t>(getNum("LayoutVersion"));
            ms.variant = static_cast<std::uint32_t>(getNum("Variant"));
            ms.vertex = getStr("Vertex");
            ms.fragment = getStr("Fragment");
            if (!ms.layoutKey || !ms.layoutVersion || ms.vertex.empty() || ms.fragment.empty())
                throw std::runtime_error("invalid shader metadata");
            cat.shaders.push_back(std::move(ms));
        }
    }
    auto itMatPkgs = root.objVal.find("materialPackages");
    if (itMatPkgs != root.objVal.end()) {
        if (itMatPkgs->second.type != JsonValue::Type::Array ||
            itMatPkgs->second.arrVal.size() > A::kMaxMaterialPackages)
            throw std::runtime_error("invalid materialPackages in technical manifest");
        std::set<std::array<std::uint8_t, 32>> seenPkgs;
        for (const auto& item : itMatPkgs->second.arrVal) {
            if (item.type != JsonValue::Type::Object)
                throw std::runtime_error("invalid materialPackage entry");
            const auto getStr = [&](const char* k) {
                auto it = item.objVal.find(k);
                if (it == item.objVal.end() || it->second.type != JsonValue::Type::String)
                    throw std::runtime_error("missing materialPackage string field");
                return it->second.strVal;
            };
            const auto getNum = [&](const char* k) {
                auto it = item.objVal.find(k);
                if (it == item.objVal.end() || it->second.type != JsonValue::Type::Number)
                    throw std::runtime_error("missing materialPackage numeric field");
                return it->second.numVal;
            };
            ManifestMaterialPackage mp{};
            if (!A::TryParseContentKey(getStr("key"), mp.key) ||
                !seenPkgs.insert(mp.key.bytes).second)
                throw std::runtime_error("invalid/duplicate materialPackage key");
            mp.path = getStr("path");
            mp.byteSize = getNum("byteSize");
            if (!A::TryParseContentKey(getStr("digest"), mp.digest))
                throw std::runtime_error("invalid materialPackage digest");
            mp.materialVariant = static_cast<std::uint32_t>(getNum("materialVariant"));
            mp.layoutVersion = static_cast<std::uint32_t>(getNum("layoutVersion"));
            if (!A::IsValidMaterialPackagePath(mp.path.c_str()) || !mp.byteSize ||
                !mp.materialVariant || !mp.layoutVersion)
                throw std::runtime_error("invalid materialPackage metadata");
            cat.materialPackages.push_back(std::move(mp));
        }
    }
    return cat;
}
const ManifestAsset* FindAsset(const TechnicalCatalog& cat, A::AssetId id) {
    for (const auto& a : cat.assets)
        if (a.id == id)
            return &a;
    return nullptr;
}
std::string Argument(int argc, char** argv, const char* name) {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::string(argv[i]) == name)
            return argv[i + 1];
    throw std::runtime_error(std::string("missing argument ") + name);
}
bool TryOptionalArg(int argc, char** argv, const char* name, std::string& value) {
    bool seen = false;
    for (int i = 1; i < argc; ++i)
        if (std::string(argv[i]) == name) {
            if (seen || i + 1 == argc || !argv[i + 1][0])
                throw std::runtime_error(std::string("missing/duplicate argument ") + name);
            seen = true;
            value = argv[++i];
        }
    return seen;
}
int RunImportCommand(int argc, char** argv) {
    namespace AC = JetEngine::AssetCooker;
    AC::ImportOptions opts{};
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--source" && i + 1 < argc) {
            opts.sourcePath = argv[++i];
        } else if (arg == "--dest" && i + 1 < argc) {
            opts.destContentDir = argv[++i];
        } else if (arg == "--project-root" && i + 1 < argc) {
            opts.projectRoot = argv[++i];
        } else if (arg == "--create-subfolders") {
            opts.createSubfolders = true;
        } else if (arg == "--overwrite") {
            opts.overwrite = true;
        } else {
            std::cerr << "[AssetCooker.Import] Unknown or incomplete argument: " << arg << "\n";
            return 2;
        }
    }
    if (opts.sourcePath.empty() || opts.destContentDir.empty()) {
        std::cerr
            << "[AssetCooker.Import] Usage: AssetCooker import --source <file> --dest <Content/...> [--project-root <dir>] [--create-subfolders] [--overwrite]\n";
        return 2;
    }
    if (opts.projectRoot.empty()) {
        opts.projectRoot = fs::current_path();
    }
    AC::ImportReport report{};
    JetEngine::Core::RuntimeResult result = JetEngine::Core::RuntimeResult::Success();
    if (AC::IsSupportedGltfExtension(opts.sourcePath)) {
        result = AC::ImportGltf(opts, report);
    } else if (AC::IsSupportedImageExtension(opts.sourcePath)) {
        result = AC::ImportStandaloneImage(opts, report);
    } else if (AC::IsSupportedEnvironmentExtension(opts.sourcePath)) {
        result = AC::ImportEnvironment(opts, report);
    } else {
        std::cerr << "[AssetCooker.Import] Unsupported source extension: "
                  << opts.sourcePath.extension().string() << "\n";
        return 2;
    }
    for (const auto& warn : report.warnings) {
        std::cerr << "[AssetCooker.Warning] " << warn << "\n";
    }
    if (!result) {
        std::cerr << "[AssetCooker.Import] " << result.Message() << "\n";
        return 2;
    }
    std::cout << "Imported " << report.primaryAssetPath
              << "; emitted=" << report.emittedAssets.size()
              << "; warnings=" << report.warnings.size() << "\n";
    return 0;
}
int RunReimportCommand(int argc, char** argv) {
    namespace AC = JetEngine::AssetCooker;
    AC::ReimportOptions opts{};
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--asset" && i + 1 < argc) {
            opts.assetContentPath = argv[++i];
        } else if (arg == "--project-root" && i + 1 < argc) {
            opts.projectRoot = argv[++i];
        } else if (arg == "--source" && i + 1 < argc) {
            opts.sourceOverride = argv[++i];
        } else if (arg == "--update-model") {
            opts.updateModel = true;
        } else {
            std::cerr << "[AssetCooker.Reimport] Unknown or incomplete argument: " << arg << "\n";
            return 2;
        }
    }
    if (opts.assetContentPath.empty()) {
        std::cerr
            << "[AssetCooker.Reimport] Usage: AssetCooker reimport --asset <Content/...> [--project-root <dir>] [--source <override>] [--update-model]\n";
        return 2;
    }
    if (opts.projectRoot.empty()) {
        opts.projectRoot = fs::current_path();
    }
    AC::ReimportReport report{};
    const auto result = AC::ReimportAsset(opts, report);
    for (const auto& warn : report.warnings) {
        std::cerr << "[AssetCooker.Warning] " << warn << "\n";
    }
    if (!result) {
        std::cerr << "[AssetCooker.Reimport] " << result.Message() << "\n";
        return 2;
    }
    std::cout << "Reimported " << opts.assetContentPath
              << "; updated=" << report.updatedAssets.size()
              << "; created=" << report.createdAssets.size()
              << "; warnings=" << report.warnings.size() << "\n";
    return 0;
}
int RunCookContentCommand(int argc, char** argv) {
    namespace AC = JetEngine::AssetCooker;
    AC::CookContentOptions opts{};
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--project-root" && i + 1 < argc) {
            opts.projectRoot = argv[++i];
        } else if (arg == "--platform" && i + 1 < argc) {
            opts.platform = argv[++i];
        } else if (arg == "--profile" && i + 1 < argc) {
            opts.profile = argv[++i];
        } else if (arg == "--material-root" && i + 1 < argc) {
            opts.materialRoot = argv[++i];
        } else if (arg == "--shader-root" && i + 1 < argc) {
            opts.shaderRoot = argv[++i];
        } else if (arg == "--cmgen" && i + 1 < argc) {
            opts.cmgenPath = argv[++i];
        } else if (arg == "--out" && i + 1 < argc) {
            opts.outputDir = argv[++i];
        } else {
            std::cerr << "[AssetCooker.CookContent] Unknown or incomplete argument: " << arg
                      << "\n";
            return 2;
        }
    }
    if (opts.projectRoot.empty() || opts.platform.empty() || opts.outputDir.empty() ||
        (opts.materialRoot.empty() && opts.shaderRoot.empty())) {
        std::cerr
            << "[AssetCooker.CookContent] Usage: AssetCooker cook-content --project-root <dir> --platform <Windows|Android> [--profile <Desktop|Mobile>] --material-root <dir> [--shader-root <dir>] [--cmgen <path>] --out <technicalDir>\n";
        return 2;
    }
    AC::CookContentReport report{};
    const auto result = AC::CookProjectContent(opts, report);
    if (!result) {
        std::cerr << "[AssetCooker.CookContent] " << result.Message() << "\n";
        return 2;
    }
    std::cout << "Cooked content for " << opts.platform << "; textures=" << report.cookedTextures
              << "; materials=" << report.cookedMaterials << "; meshes=" << report.cookedMeshes
              << "; environments=" << report.cookedEnvironments << "\n";
    return 0;
}
int RunGenerateDefaultEnvCommand(int argc, char** argv) {
    namespace AC = JetEngine::AssetCooker;
    fs::path outPath = fs::path("Engine") / "Content" / "Environments" / "DefaultDaylight.jetenv";
    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--out" && i + 1 < argc) {
            outPath = argv[++i];
        } else {
            std::cerr << "[AssetCooker.GenerateDefaultEnv] Unknown or incomplete argument: " << arg
                      << "\n";
            return 2;
        }
    }
    const auto result = AC::GenerateDefaultEnvironment(outPath);
    if (!result) {
        std::cerr << "[AssetCooker.GenerateDefaultEnv] " << result.Message() << "\n";
        return 2;
    }
    std::cout << "Generated default environment: " << outPath.string() << "\n";
    return 0;
}
}
int main(int argc, char** argv) {
    if (argc >= 2 && std::string_view(argv[1]) == "import") {
        return RunImportCommand(argc, argv);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "reimport") {
        return RunReimportCommand(argc, argv);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "cook-content") {
        return RunCookContentCommand(argc, argv);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "generate-default-env") {
        return RunGenerateDefaultEnvCommand(argc, argv);
    }
    try {
        const auto source = Argument(argc, argv, "--source"),
                   project = Argument(argc, argv, "--project"),
                   platform = Argument(argc, argv, "--platform");
        const fs::path output = Argument(argc, argv, "--out");
        if (platform != "Windows" && platform != "Android")
            throw std::runtime_error("unsupported target platform");
        if (project.empty() || project.size() > 64 ||
            !std::all_of(project.begin(), project.end(), [](unsigned char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                       c == '_';
            }))
            throw std::runtime_error("invalid project identifier");
        std::string assetSet;
        TryOptionalArg(argc, argv, "--asset-set", assetSet);
        if (!assetSet.empty() && !ValidIdentifierKey(assetSet))
            throw std::runtime_error("invalid asset-set key");
        std::string assetManifestPath;
        const bool hasManifest = TryOptionalArg(argc, argv, "--asset-manifest", assetManifestPath);
        const std::string outputProject = assetSet.empty() ? project : project + "/" + assetSet;
        const std::string manifestName = assetSet.empty() ? project : project + "." + assetSet;

        std::string sourceMagic;
        {
            std::ifstream probe(source);
            if (!probe || !(probe >> sourceMagic))
                throw std::runtime_error("source missing");
        }
        if (sourceMagic == "JETMESH2") {
            if (!hasManifest)
                throw std::runtime_error("JETMESH2 requires --asset-manifest");
            const auto catalog = ParseTechnicalCatalog(assetManifestPath);
            const auto m2 = ParseMesh2(source);
            if (FindAsset(catalog, m2.mesh))
                throw std::runtime_error("duplicate mesh AssetId in technical manifest");
            Bytes indices;
            std::uint32_t indexSize = 0;
            PackIndices(m2.indices, indexSize, indices);

            Bytes slotBytes;
            slotBytes.reserve(m2.slots.size() * 80);
            std::vector<A::AssetId> defaultMats;
            for (const auto& slot : m2.slots) {
                std::array<char, 64> padded{};
                std::copy(slot.key.begin(), slot.key.end(), padded.begin());
                Raw(slotBytes, padded);
                Raw(slotBytes, slot.defaultMaterial.bytes);
                if (slot.defaultMaterial.IsValid())
                    defaultMats.push_back(slot.defaultMaterial);
            }
            std::sort(defaultMats.begin(), defaultMats.end(),
                      [](A::AssetId a, A::AssetId b) { return a.bytes < b.bytes; });
            defaultMats.erase(std::unique(defaultMats.begin(), defaultMats.end()),
                              defaultMats.end());

            Bytes sectionBytes;
            sectionBytes.reserve(m2.rawSections.size() * 16);
            for (const auto& sec : m2.rawSections) {
                const auto slotIdx = static_cast<std::uint32_t>(
                    std::find_if(m2.slots.begin(), m2.slots.end(),
                                 [&](const Mesh2Slot& s) { return s.key == sec.slotKey; }) -
                    m2.slots.begin());
                U32(sectionBytes, sec.firstIndex);
                U32(sectionBytes, sec.indexCount);
                U32(sectionBytes, slotIdx);
                U32(sectionBytes, 0);
            }

            std::vector<ManifestAsset> closureAssets;
            std::set<std::array<std::uint8_t, 16>> visitedAssets;
            std::vector<ManifestShader> closureShaders;
            std::set<std::array<std::uint8_t, 32>> visitedShaders;
            std::vector<ManifestMaterialPackage> closurePackages;
            std::set<std::array<std::uint8_t, 32>> visitedPackages;
            Bytes depsBytes, keyDeps;
            depsBytes.reserve(defaultMats.size() * 48);
            keyDeps.reserve(defaultMats.size() * 32);
            std::vector<std::string> meshDepStrings;
            for (const auto& matId : defaultMats) {
                const auto* matAsset = FindAsset(catalog, matId);
                if (!matAsset ||
                    matAsset->kind != static_cast<std::uint32_t>(A::AssetKind::Material))
                    throw std::runtime_error(
                        "mesh default material missing or wrong kind in technical manifest");
                const Bytes matRaw = Read(catalog.rootDir / matAsset->path);
                if (matRaw.size() != matAsset->byteSize || Hash(matRaw) != matAsset->digest)
                    throw std::runtime_error("dependency material digest/size mismatch");
                A::CookedPayloadDesc matExpected{matAsset->id, matAsset->key, matAsset->digest,
                                                 A::AssetKind::Material, matAsset->byteSize};
                A::CookedPayloadView matView{};
                if (!A::ValidateCookedPayload({matRaw.data(), matRaw.size()}, matExpected, {},
                                              matView))
                    throw std::runtime_error("dependency material failed payload validation");
                A::CookedMaterialDesc matDesc{};
                if (!A::DecodeCookedMaterial(matView, matDesc))
                    throw std::runtime_error("dependency material failed decode");
                const A::ContentKey shaderKey = matDesc.templateKey;
                auto itShader =
                    std::find_if(catalog.shaders.begin(), catalog.shaders.end(),
                                 [&](const ManifestShader& s) { return s.key == shaderKey; });
                auto itPkg = std::find_if(
                    catalog.materialPackages.begin(), catalog.materialPackages.end(),
                    [&](const ManifestMaterialPackage& p) { return p.key == shaderKey; });
                if (itShader == catalog.shaders.end() && itPkg == catalog.materialPackages.end())
                    throw std::runtime_error(
                        "dependency material shader/package missing from technical manifest");
                if (itShader != catalog.shaders.end() &&
                    visitedShaders.insert(itShader->key.bytes).second)
                    closureShaders.push_back(*itShader);
                if (itPkg != catalog.materialPackages.end() &&
                    visitedPackages.insert(itPkg->key.bytes).second) {
                    const Bytes pkgRaw = Read(catalog.rootDir / itPkg->path);
                    if (pkgRaw.size() != itPkg->byteSize || Hash(pkgRaw) != itPkg->digest)
                        throw std::runtime_error(
                            "dependency material package digest/size mismatch");
                    Write(output / itPkg->path, pkgRaw);
                    closurePackages.push_back(*itPkg);
                }
                if (matDesc.textureMask != 0u) {
                    for (std::size_t slot = 0; slot < A::kCookedMaterialTextureSlots; ++slot) {
                        if ((matDesc.textureMask & (1u << slot)) == 0u)
                            continue;
                        const A::AssetId texId = matDesc.textures[slot];
                        if (std::find(matAsset->dependencies.begin(), matAsset->dependencies.end(),
                                      texId) == matAsset->dependencies.end())
                            throw std::runtime_error(
                                "manifest material Dependencies missing texture");
                        const auto* texAsset = FindAsset(catalog, texId);
                        if (!texAsset ||
                            texAsset->kind != static_cast<std::uint32_t>(A::AssetKind::Texture))
                            throw std::runtime_error("dependency texture missing or wrong kind");
                        if (visitedAssets.insert(texAsset->id.bytes).second) {
                            const Bytes texRaw = Read(catalog.rootDir / texAsset->path);
                            if (texRaw.size() != texAsset->byteSize ||
                                Hash(texRaw) != texAsset->digest)
                                throw std::runtime_error(
                                    "dependency texture digest/size mismatch");
                            A::CookedPayloadDesc texExpected{
                                texAsset->id, texAsset->key, texAsset->digest,
                                A::AssetKind::Texture, texAsset->byteSize};
                            A::CookedPayloadView texView{};
                            if (!A::ValidateCookedPayload({texRaw.data(), texRaw.size()},
                                                          texExpected, {}, texView))
                                throw std::runtime_error("dependency texture failed validation");
                            Write(output / texAsset->path, texRaw);
                            closureAssets.push_back(*texAsset);
                        }
                    }
                } else if (!matAsset->dependencies.empty())
                    throw std::runtime_error(
                        "manifest color material cannot declare texture dependencies");
                if (visitedAssets.insert(matAsset->id.bytes).second) {
                    Write(output / matAsset->path, matRaw);
                    closureAssets.push_back(*matAsset);
                }
                Raw(depsBytes, matAsset->id.bytes);
                Raw(depsBytes, matAsset->key.bytes);
                Raw(keyDeps, matAsset->key.bytes);
                meshDepStrings.push_back(A::ToString(matAsset->id));
            }
            auto cookedMesh = EncodeEnvelope(
                "JetMeshSectionsCook/1/", "JETCOOK3", A::kCookedEnvelopeVersion3, m2.mesh, 1,
                {{1, m2.vertexCount, 32, 0, m2.vertices},
                 {2, m2.indexCount, indexSize, 0, indices},
                 {A::kChunkTagMeshSlots, static_cast<std::uint32_t>(m2.slots.size()), 80, 0,
                  slotBytes},
                 {A::kChunkTagMeshSections, static_cast<std::uint32_t>(m2.rawSections.size()), 16,
                  0, sectionBytes},
                 {A::kChunkTagDeps, static_cast<std::uint32_t>(defaultMats.size()), 48, 0,
                  depsBytes}},
                keyDeps);
            cookedMesh.path = outputProject + "/mesh.jec";
            cookedMesh.dependencies = std::move(meshDepStrings);
            Write(output / cookedMesh.path, cookedMesh.bytes);

            ManifestAsset selfAsset{cookedMesh.id,   1,
                                    cookedMesh.key,  cookedMesh.digest,
                                    cookedMesh.path, cookedMesh.bytes.size(),
                                    defaultMats};
            closureAssets.push_back(std::move(selfAsset));
            std::sort(
                closureAssets.begin(), closureAssets.end(),
                [](const ManifestAsset& a, const ManifestAsset& b) { return a.path < b.path; });
            std::sort(closureShaders.begin(), closureShaders.end(),
                      [](const ManifestShader& a, const ManifestShader& b) {
                          return a.key.bytes < b.key.bytes;
                      });
            std::sort(closurePackages.begin(), closurePackages.end(),
                      [](const ManifestMaterialPackage& a, const ManifestMaterialPackage& b) {
                          return a.key.bytes < b.key.bytes;
                      });

            std::string index, manifest = "{\"SchemaVersion\":1,\"Profile\":\"cooker-v1-" +
                                          platform + "\",\"Assets\":[";
            for (std::size_t i = 0; i < closureAssets.size(); ++i) {
                const auto& a = closureAssets[i];
                index += a.path + " " + std::to_string(a.kind) + " " + A::ToString(a.id) + " " +
                         Hex(a.key) + " " + Hex(a.digest) + " " + std::to_string(a.byteSize) + "\n";
                if (i)
                    manifest += ",";
                manifest += "{\"Id\":\"" + A::ToString(a.id) +
                            "\",\"Kind\":" + std::to_string(a.kind) + ",\"Key\":\"" + Hex(a.key) +
                            "\",\"Digest\":\"" + Hex(a.digest) + "\",\"Path\":\"" + a.path +
                            "\",\"ByteSize\":" + std::to_string(a.byteSize) + ",\"Dependencies\":[";
                for (std::size_t d = 0; d < a.dependencies.size(); ++d) {
                    if (d)
                        manifest += ",";
                    manifest += "\"" + A::ToString(a.dependencies[d]) + "\"";
                }
                manifest += "]}";
            }
            manifest += "],\"Shaders\":[";
            for (std::size_t s = 0; s < closureShaders.size(); ++s) {
                const auto& sh = closureShaders[s];
                if (s)
                    manifest += ",";
                manifest += "{\"Key\":\"" + Hex(sh.key) +
                            "\",\"LayoutKey\":" + std::to_string(sh.layoutKey) +
                            ",\"LayoutVersion\":" + std::to_string(sh.layoutVersion) +
                            ",\"Variant\":" + std::to_string(sh.variant) + ",\"Vertex\":\"" +
                            sh.vertex + "\",\"Fragment\":\"" + sh.fragment + "\"}";
            }
            manifest += "],\"materialPackages\":" + MaterialPackagesJson(closurePackages) + "}\n";
            Text(output / (manifestName + ".index.txt"), index);
            Text(output / (manifestName + ".manifest.json"), manifest);
            std::cout << "Cooked " << project << " for " << platform
                      << "; assets=" << closureAssets.size() << "; schema=1\n";
            return 0;
        }

        std::string materialRootArg, shaderRootArg;
        const bool hasMaterialRoot = TryOptionalArg(argc, argv, "--material-root", materialRootArg);
        const bool hasShaderRoot = TryOptionalArg(argc, argv, "--shader-root", shaderRootArg);
        if (!hasMaterialRoot && !hasShaderRoot)
            throw std::runtime_error("missing argument --material-root or --shader-root");
        const auto input = Parse(source);
        Bytes indices;
        std::uint32_t indexSize = 0;
        PackIndices(input.indices, indexSize, indices);
        auto mesh = Encode(input.mesh, 1,
                           {{1, input.vertexCount, 32, 0, input.vertices},
                            {2, input.indexCount, indexSize, 0, indices}},
                           {});
        Bytes textureInfo;
        for (auto value : {input.width, input.height, 1U, 1U, input.colorSpace, 0U, 0U, 0U})
            U32(textureInfo, value);
        auto texture = Encode(
            input.texture, 2,
            {{4, 1, 32, 0, textureInfo}, {3, input.height, input.width * 4, 0, input.pixels}}, {});
        const std::string variant = input.variant == 1 ? "UnlitColor" : "UnlitTextured";
        A::ContentKey materialKey{};
        std::vector<ManifestMaterialPackage> emittedMaterialPackages;
        if (hasMaterialRoot) {
            ManifestMaterialPackage pkg{};
            Bytes filamatBytes;
            LoadCompiledMaterialPackage(fs::path(materialRootArg), platform, input.variant, pkg,
                                        filamatBytes);
            Write(output / pkg.path, filamatBytes);
            materialKey = pkg.key;
            emittedMaterialPackages.push_back(std::move(pkg));
        } else {
            const fs::path shaderRoot(shaderRootArg);
            Bytes shaderInput;
            Raw(shaderInput, std::string("JetEngineShaderABI/1/"));
            Raw(shaderInput, platform);
            for (const auto& file : {variant + ".vert.fsl", variant + ".frag.fsl",
                                     std::string("Unlit.srt.h"), std::string("shaders.list")}) {
                Raw(shaderInput, file);
                Raw(shaderInput, Read(shaderRoot / file));
            }
            materialKey = Hash(shaderInput);
        }
        Bytes materialBytes;
        U64(materialBytes, input.variant);
        U32(materialBytes, input.variant);
        U32(materialBytes, input.variant == 2 ? 1 : 0);
        Raw(materialBytes, materialKey.bytes);
        Bytes dependency;
        Raw(dependency, materialKey.bytes);
        if (input.variant == 2) {
            Raw(materialBytes, input.texture.bytes);
            Raw(dependency, texture.key.bytes);
        }
        auto material = Encode(input.material, 3, {{5, 1, 0, 0, materialBytes}}, dependency);
        if (input.variant == 2)
            material.dependencies.push_back(A::ToString(input.texture));
        std::array<Cooked, 3> assets = {std::move(mesh), std::move(texture), std::move(material)};
        const char* names[] = {"mesh", "texture", "material"};
        std::string index, manifest = "{\"SchemaVersion\":1,\"Profile\":\"cooker-v1-" + platform +
                                      "\",\"Assets\":[";
        for (std::size_t i = 0; i < assets.size(); ++i) {
            auto& asset = assets[i];
            asset.path = outputProject + "/" + names[i] + ".jec";
            Write(output / asset.path, asset.bytes);
            index += asset.path + " " + std::to_string(asset.kind) + " " + A::ToString(asset.id) +
                     " " + Hex(asset.key) + " " + Hex(asset.digest) + " " +
                     std::to_string(asset.bytes.size()) + "\n";
            if (i)
                manifest += ",";
            manifest += "{\"Id\":\"" + A::ToString(asset.id) +
                        "\",\"Kind\":" + std::to_string(asset.kind) + ",\"Key\":\"" +
                        Hex(asset.key) + "\",\"Digest\":\"" + Hex(asset.digest) + "\",\"Path\":\"" +
                        asset.path + "\",\"ByteSize\":" + std::to_string(asset.bytes.size()) +
                        ",\"Dependencies\":[";
            for (std::size_t d = 0; d < asset.dependencies.size(); ++d) {
                if (d)
                    manifest += ",";
                manifest += "\"" + asset.dependencies[d] + "\"";
            }
            manifest += "]}";
        }
        manifest += "],\"Shaders\":[";
        if (hasShaderRoot) {
            manifest += "{\"Key\":\"" + Hex(materialKey) +
                        "\",\"LayoutKey\":" + std::to_string(input.variant) +
                        ",\"LayoutVersion\":1,\"Variant\":" + std::to_string(input.variant) +
                        ",\"Vertex\":\"" + variant + ".vert\",\"Fragment\":\"" + variant +
                        ".frag\"}";
        }
        manifest +=
            "],\"materialPackages\":" + MaterialPackagesJson(emittedMaterialPackages) + "}\n";
        Text(output / (manifestName + ".index.txt"), index);
        Text(output / (manifestName + ".manifest.json"), manifest);
        std::cout << "Cooked " << project << " for " << platform << "; assets=3; schema=1\n";
        return 0;
    } catch (const std::exception& failure) {
        std::cerr << "[AssetCooker.DataInvalid] " << failure.what() << "\n";
        return 2;
    }
}
