#include "GltfImporter.h"

#include "HostAssetPaths.h"
#include "ImageImporter.h"

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include "mikktspace.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace JetEngine::AssetCooker {

namespace fs = std::filesystem;

namespace {

inline constexpr std::uint32_t kMaxModelNodesLimit = 63;
inline constexpr std::uint32_t kMaxModelDirectDepsLimit = 64;

struct Vec3 final {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

Vec3 Sub(Vec3 a, Vec3 b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 Add(Vec3 a, Vec3 b) noexcept {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec3 Scale(Vec3 a, float s) noexcept {
    return {a.x * s, a.y * s, a.z * s};
}
float Dot(Vec3 a, Vec3 b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3 Cross(Vec3 a, Vec3 b) noexcept {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}
float LengthSq(Vec3 a) noexcept {
    return Dot(a, a);
}
float Length(Vec3 a) noexcept {
    return std::sqrt(LengthSq(a));
}

Vec3 NormalizeOr(Vec3 a, Vec3 fallback) noexcept {
    const float lenSq = LengthSq(a);
    if (!std::isfinite(lenSq) || lenSq <= 1e-20f) {
        return fallback;
    }
    const float inv = 1.0f / std::sqrt(lenSq);
    return {a.x * inv, a.y * inv, a.z * inv};
}

std::array<float, 4> OrthogonalTangent(Vec3 n) noexcept {
    const Vec3 up = (std::fabs(n.y) < 0.999f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 t = NormalizeOr(Cross(up, n), Vec3{1.0f, 0.0f, 0.0f});
    return {t.x, t.y, t.z, 1.0f};
}

bool IsFinite3(const float v[3]) noexcept {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

bool IsFinite2(const float v[2]) noexcept {
    return std::isfinite(v[0]) && std::isfinite(v[1]);
}

bool IsFinite4(const float v[4]) noexcept {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) && std::isfinite(v[3]);
}

bool IsDataUri(std::string_view uri) noexcept {
    return uri.size() >= 5 && ToLowerAscii(uri.substr(0, 5)) == "data:";
}

bool IsUnsafeOrRemoteUri(std::string_view uri) {
    if (uri.empty()) {
        return true;
    }
    if (IsDataUri(uri)) {
        return false;
    }
    if (uri.find("://") != std::string_view::npos) {
        return true;
    }
    const std::string lower = ToLowerAscii(uri);
    if (lower.rfind("http:", 0) == 0 || lower.rfind("https:", 0) == 0 ||
        lower.rfind("ftp:", 0) == 0 || lower.rfind("file:", 0) == 0) {
        return true;
    }
    if (uri.front() == '/' || uri.front() == '\\') {
        return true;
    }
    if (uri.size() >= 2 && std::isalpha(static_cast<unsigned char>(uri[0])) && uri[1] == ':') {
        return true;
    }
    // Check path segments for '..'
    std::string normalized = NormalizeSlashes(uri);
    std::size_t pos = 0;
    while (pos < normalized.size()) {
        const std::size_t slash = normalized.find('/', pos);
        const std::string_view seg = (slash == std::string::npos)
                                         ? std::string_view(normalized).substr(pos)
                                         : std::string_view(normalized).substr(pos, slash - pos);
        if (seg == "..") {
            return true;
        }
        if (slash == std::string::npos) {
            break;
        }
        pos = slash + 1;
    }
    return false;
}

Core::RuntimeResult ResolveSafeExternalUri(const fs::path& sourceDir, std::string_view uri,
                                           fs::path& outResolved) {
    if (IsUnsafeOrRemoteUri(uri) || IsDataUri(uri)) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Rejected external glTF URI (remote or escaping source directory): " +
                        std::string(uri));
    }
    std::error_code ec;
    const fs::path canonDir = fs::weakly_canonical(sourceDir, ec);
    if (ec) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed to canonicalize glTF source directory.");
    }
    const fs::path candidate = fs::weakly_canonical(canonDir / fs::path(NormalizeSlashes(uri)), ec);
    if (ec) {
        return Fail(Core::RuntimeResultCode::IoFailure,
                    "Failed to canonicalize glTF external URI path.");
    }
    const std::string dirStr = NormalizeSlashes(canonDir.generic_string());
    const std::string candStr = NormalizeSlashes(candidate.generic_string());
    const std::string prefix = (!dirStr.empty() && dirStr.back() == '/') ? dirStr : (dirStr + "/");
    if (candStr.size() <= prefix.size() ||
        ToLowerAscii(candStr.substr(0, prefix.size())) != ToLowerAscii(prefix)) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "glTF external URI escapes source directory: " + std::string(uri));
    }
    outResolved = candidate;
    return Core::RuntimeResult::Success();
}

bool DecodeBase64(std::string_view input, std::vector<std::uint8_t>& outBytes) {
    static constexpr std::int8_t kTable[128] = {
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 62,
        -1, -1, -1, 63, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, -1, -1, -1, -2, -1, -1, -1, 0,
        1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22,
        23, 24, 25, -1, -1, -1, -1, -1, -1, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38,
        39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, -1, -1, -1, -1, -1,
    };
    outBytes.clear();
    outBytes.reserve((input.size() * 3) / 4);
    std::uint32_t accum = 0;
    int bits = 0;
    for (char ch : input) {
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            continue;
        }
        const auto uch = static_cast<unsigned char>(ch);
        if (uch >= 128) {
            return false;
        }
        const std::int8_t val = kTable[uch];
        if (val == -2) { // '=' padding
            break;
        }
        if (val < 0) {
            return false;
        }
        accum = (accum << 6) | static_cast<std::uint32_t>(val);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            outBytes.push_back(static_cast<std::uint8_t>((accum >> bits) & 0xFFu));
        }
    }
    return true;
}

Core::RuntimeResult ValidateAllExternalUris(const cgltf_data* data, const fs::path& sourceDir) {
    for (cgltf_size i = 0; i < data->buffers_count; ++i) {
        const char* uri = data->buffers[i].uri;
        if (uri && !IsDataUri(uri)) {
            fs::path resolved;
            if (const auto r = ResolveSafeExternalUri(sourceDir, uri, resolved); !r) {
                return r;
            }
        }
    }
    for (cgltf_size i = 0; i < data->images_count; ++i) {
        const char* uri = data->images[i].uri;
        if (uri && !IsDataUri(uri)) {
            fs::path resolved;
            if (const auto r = ResolveSafeExternalUri(sourceDir, uri, resolved); !r) {
                return r;
            }
        }
    }
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CheckUnsupportedExtensions(const cgltf_data* data) {
    auto isHardRejected = [](const char* ext) -> bool {
        if (!ext) {
            return false;
        }
        return std::strcmp(ext, "KHR_draco_mesh_compression") == 0 ||
               std::strcmp(ext, "KHR_texture_basisu") == 0 ||
               std::strcmp(ext, "EXT_meshopt_compression") == 0;
    };
    for (cgltf_size i = 0; i < data->extensions_required_count; ++i) {
        if (isHardRejected(data->extensions_required[i])) {
            return Fail(Core::RuntimeResultCode::Unsupported,
                        std::string("Unsupported glTF extension: ") + data->extensions_required[i]);
        }
    }
    for (cgltf_size i = 0; i < data->extensions_used_count; ++i) {
        if (isHardRejected(data->extensions_used[i])) {
            return Fail(Core::RuntimeResultCode::Unsupported,
                        std::string("Unsupported glTF extension: ") + data->extensions_used[i]);
        }
    }
    for (cgltf_size m = 0; m < data->meshes_count; ++m) {
        const cgltf_mesh& mesh = data->meshes[m];
        for (cgltf_size p = 0; p < mesh.primitives_count; ++p) {
            if (mesh.primitives[p].has_draco_mesh_compression) {
                return Fail(Core::RuntimeResultCode::Unsupported,
                            "Unsupported glTF extension: KHR_draco_mesh_compression");
            }
        }
    }
    for (cgltf_size t = 0; t < data->textures_count; ++t) {
        if (data->textures[t].has_basisu) {
            return Fail(Core::RuntimeResultCode::Unsupported,
                        "Unsupported glTF extension: KHR_texture_basisu");
        }
    }
    for (cgltf_size bv = 0; bv < data->buffer_views_count; ++bv) {
        if (data->buffer_views[bv].has_meshopt_compression) {
            return Fail(Core::RuntimeResultCode::Unsupported,
                        "Unsupported glTF extension: EXT_meshopt_compression");
        }
    }
    return Core::RuntimeResult::Success();
}

HostAssetFormat::JetTexFilterMode MapFilterMode(const cgltf_sampler* sampler) noexcept {
    if (!sampler) {
        return HostAssetFormat::JetTexFilterMode::LinearMipmapLinear;
    }
    switch (sampler->min_filter) {
    case 9728:
        return HostAssetFormat::JetTexFilterMode::Nearest;
    case 9729:
        return HostAssetFormat::JetTexFilterMode::Linear;
    case 9984:
        return HostAssetFormat::JetTexFilterMode::NearestMipmapNearest;
    case 9985:
        return HostAssetFormat::JetTexFilterMode::LinearMipmapNearest;
    case 9986:
        return HostAssetFormat::JetTexFilterMode::NearestMipmapLinear;
    case 9987:
        return HostAssetFormat::JetTexFilterMode::LinearMipmapLinear;
    default:
        break;
    }
    if (sampler->mag_filter == 9728) {
        return HostAssetFormat::JetTexFilterMode::Nearest;
    }
    return HostAssetFormat::JetTexFilterMode::LinearMipmapLinear;
}

HostAssetFormat::JetTexWrapMode MapWrapMode(cgltf_int wrap) noexcept {
    switch (wrap) {
    case 33071:
        return HostAssetFormat::JetTexWrapMode::ClampToEdge;
    case 33648:
        return HostAssetFormat::JetTexWrapMode::MirroredRepeat;
    case 10497:
    default:
        return HostAssetFormat::JetTexWrapMode::Repeat;
    }
}

Core::RuntimeResult ReadGltfImageBytes(const cgltf_image& image, const fs::path& sourceDir,
                                       std::vector<std::uint8_t>& outBytes) {
    if (image.buffer_view && image.buffer_view->buffer && image.buffer_view->buffer->data) {
        const auto* base = static_cast<const std::uint8_t*>(image.buffer_view->buffer->data);
        const std::size_t bufSize = static_cast<std::size_t>(image.buffer_view->buffer->size);
        const std::size_t offset = static_cast<std::size_t>(image.buffer_view->offset);
        const std::size_t size = static_cast<std::size_t>(image.buffer_view->size);
        if (offset > bufSize || size > bufSize - offset) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "glTF image bufferView exceeds buffer bounds.");
        }
        outBytes.assign(base + offset, base + offset + size);
        return Core::RuntimeResult::Success();
    }
    if (image.uri) {
        const std::string_view uri(image.uri);
        if (IsDataUri(uri)) {
            const std::size_t comma = uri.find(',');
            if (comma == std::string_view::npos) {
                return Fail(Core::RuntimeResultCode::DataInvalid, "Malformed glTF image data URI.");
            }
            const std::string_view header = uri.substr(0, comma);
            if (ToLowerAscii(header).find(";base64") == std::string::npos) {
                return Fail(Core::RuntimeResultCode::Unsupported,
                            "Only base64 glTF image data URIs are supported.");
            }
            if (!DecodeBase64(uri.substr(comma + 1), outBytes) || outBytes.empty()) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "Failed to decode base64 glTF image data URI.");
            }
            return Core::RuntimeResult::Success();
        }
        fs::path resolved;
        if (const auto r = ResolveSafeExternalUri(sourceDir, uri, resolved); !r) {
            return r;
        }
        return ReadFileBytes(resolved, outBytes);
    }
    return Fail(Core::RuntimeResultCode::DataInvalid, "glTF image has neither bufferView nor URI.");
}

struct MikkContext final {
    std::vector<HostAssetFormat::JetMeshVertex>* vertices = nullptr;
    std::vector<std::uint32_t>* indices = nullptr;
    std::vector<std::array<float, 4>> cornerTangents;
    std::vector<bool> cornerValid;
};

int MikkGetNumFaces(const SMikkTSpaceContext* ctx) {
    const auto* c = static_cast<const MikkContext*>(ctx->m_pUserData);
    return static_cast<int>(c->indices->size() / 3);
}

int MikkGetNumVerticesOfFace(const SMikkTSpaceContext*, int) {
    return 3;
}

void MikkGetPosition(const SMikkTSpaceContext* ctx, float fvPosOut[], int iFace, int iVert) {
    const auto* c = static_cast<const MikkContext*>(ctx->m_pUserData);
    const std::uint32_t idx =
        (*c->indices)[static_cast<std::size_t>(iFace) * 3 + static_cast<std::size_t>(iVert)];
    const auto& p = (*c->vertices)[idx].position;
    fvPosOut[0] = p[0];
    fvPosOut[1] = p[1];
    fvPosOut[2] = p[2];
}

void MikkGetNormal(const SMikkTSpaceContext* ctx, float fvNormOut[], int iFace, int iVert) {
    const auto* c = static_cast<const MikkContext*>(ctx->m_pUserData);
    const std::uint32_t idx =
        (*c->indices)[static_cast<std::size_t>(iFace) * 3 + static_cast<std::size_t>(iVert)];
    const auto& n = (*c->vertices)[idx].normal;
    fvNormOut[0] = n[0];
    fvNormOut[1] = n[1];
    fvNormOut[2] = n[2];
}

void MikkGetTexCoord(const SMikkTSpaceContext* ctx, float fvTexcOut[], int iFace, int iVert) {
    const auto* c = static_cast<const MikkContext*>(ctx->m_pUserData);
    const std::uint32_t idx =
        (*c->indices)[static_cast<std::size_t>(iFace) * 3 + static_cast<std::size_t>(iVert)];
    const auto& uv = (*c->vertices)[idx].uv;
    fvTexcOut[0] = uv[0];
    fvTexcOut[1] = uv[1];
}

void MikkSetTSpaceBasic(const SMikkTSpaceContext* ctx, const float fvTangent[], float fSign,
                        int iFace, int iVert) {
    auto* c = static_cast<MikkContext*>(ctx->m_pUserData);
    const std::size_t corner =
        static_cast<std::size_t>(iFace) * 3 + static_cast<std::size_t>(iVert);
    const float lenSq =
        fvTangent[0] * fvTangent[0] + fvTangent[1] * fvTangent[1] + fvTangent[2] * fvTangent[2];
    if (std::isfinite(lenSq) && lenSq > 1e-12f && std::isfinite(fSign)) {
        const float inv = 1.0f / std::sqrt(lenSq);
        c->cornerTangents[corner] = {fvTangent[0] * inv, fvTangent[1] * inv, fvTangent[2] * inv,
                                     (fSign < 0.0f) ? -1.0f : 1.0f};
        c->cornerValid[corner] = true;
    }
}

void ComputeMikkTangents(std::vector<HostAssetFormat::JetMeshVertex>& vertices,
                         std::vector<std::uint32_t>& indices) {
    if (indices.size() < 3 || vertices.empty()) {
        return;
    }
    MikkContext mikk{};
    mikk.vertices = &vertices;
    mikk.indices = &indices;
    mikk.cornerTangents.resize(indices.size(), {1.0f, 0.0f, 0.0f, 1.0f});
    mikk.cornerValid.resize(indices.size(), false);

    SMikkTSpaceInterface iface{};
    iface.m_getNumFaces = MikkGetNumFaces;
    iface.m_getNumVerticesOfFace = MikkGetNumVerticesOfFace;
    iface.m_getPosition = MikkGetPosition;
    iface.m_getNormal = MikkGetNormal;
    iface.m_getTexCoord = MikkGetTexCoord;
    iface.m_setTSpaceBasic = MikkSetTSpaceBasic;

    SMikkTSpaceContext ctx{};
    ctx.m_pInterface = &iface;
    ctx.m_pUserData = &mikk;
    genTangSpaceDefault(&ctx);

    // Assign tangents back to vertices, splitting a vertex only if a UV seam yields a different tangent.
    std::vector<bool> assigned(vertices.size(), false);
    for (std::size_t corner = 0; corner < indices.size(); ++corner) {
        const std::uint32_t vIdx = indices[corner];
        std::array<float, 4> t{};
        if (mikk.cornerValid[corner]) {
            t = mikk.cornerTangents[corner];
        } else {
            const auto& n = vertices[vIdx].normal;
            t = OrthogonalTangent({n[0], n[1], n[2]});
        }

        if (!assigned[vIdx]) {
            vertices[vIdx].tangent = t;
            assigned[vIdx] = true;
        } else {
            const auto& existing = vertices[vIdx].tangent;
            const float dotT = existing[0] * t[0] + existing[1] * t[1] + existing[2] * t[2];
            if (dotT < 0.999f || existing[3] != t[3]) {
                HostAssetFormat::JetMeshVertex splitVert = vertices[vIdx];
                splitVert.tangent = t;
                const auto newIdx = static_cast<std::uint32_t>(vertices.size());
                vertices.push_back(splitVert);
                assigned.push_back(true);
                indices[corner] = newIdx;
            }
        }
    }
}

void DecomposeMatrixToTrs(const float m[16], std::array<float, 3>& outT, std::array<float, 4>& outR,
                          std::array<float, 3>& outS) {
    outT = {m[12], m[13], m[14]};
    Vec3 c0{m[0], m[1], m[2]};
    Vec3 c1{m[4], m[5], m[6]};
    Vec3 c2{m[8], m[9], m[10]};
    float sx = Length(c0);
    float sy = Length(c1);
    float sz = Length(c2);
    const float det = Dot(c0, Cross(c1, c2));
    if (det < 0.0f) {
        sx = -sx;
    }
    outS = {sx, sy, sz};
    if (!std::isfinite(sx) || !std::isfinite(sy) || !std::isfinite(sz) || std::fabs(sx) < 1e-8f ||
        std::fabs(sy) < 1e-8f || std::fabs(sz) < 1e-8f) {
        outR = {0.0f, 0.0f, 0.0f, 1.0f};
        return;
    }

    const Vec3 r0 = Scale(c0, 1.0f / sx);
    const Vec3 r1 = Scale(c1, 1.0f / sy);
    const Vec3 r2 = Scale(c2, 1.0f / sz);

    // Column-major 3x3 rotation matrix: R(row, col)
    const float m00 = r0.x, m01 = r1.x, m02 = r2.x;
    const float m10 = r0.y, m11 = r1.y, m12 = r2.y;
    const float m20 = r0.z, m21 = r1.z, m22 = r2.z;
    const float trace = m00 + m11 + m22;
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    if (trace > 0.0f) {
        const float s = std::sqrt(std::max(0.0f, trace + 1.0f)) * 2.0f;
        qw = 0.25f * s;
        qx = (m21 - m12) / s;
        qy = (m02 - m20) / s;
        qz = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(std::max(0.0f, 1.0f + m00 - m11 - m22)) * 2.0f;
        qw = (m21 - m12) / s;
        qx = 0.25f * s;
        qy = (m01 + m10) / s;
        qz = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(std::max(0.0f, 1.0f + m11 - m00 - m22)) * 2.0f;
        qw = (m02 - m20) / s;
        qx = (m01 + m10) / s;
        qy = 0.25f * s;
        qz = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(std::max(0.0f, 1.0f + m22 - m00 - m11)) * 2.0f;
        qw = (m10 - m01) / s;
        qx = (m02 + m20) / s;
        qy = (m12 + m21) / s;
        qz = 0.25f * s;
    }
    const float qLen = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
    if (qLen > 1e-12f && std::isfinite(qLen)) {
        outR = {qx / qLen, qy / qLen, qz / qLen, qw / qLen};
    } else {
        outR = {0.0f, 0.0f, 0.0f, 1.0f};
    }
}

struct GltfExtractionState final {
    const cgltf_data* data = nullptr;
    fs::path sourceDir;
    std::string stem;
    std::vector<std::string>* warnings = nullptr;
    std::set<std::string> emittedWarnings;

    std::map<std::pair<cgltf_size, HostAssetFormat::JetTexColorSpace>, int> textureMap;
    std::map<int, int> materialMap; // gltf material index (-1 for default) -> scene.materials index
    ExtractedGltfScene* scene = nullptr;

    void WarnOnce(const std::string& msg) {
        if (emittedWarnings.insert(msg).second) {
            warnings->push_back(msg);
        }
    }

    Core::RuntimeResult RegisterTexture(const cgltf_texture_view& view,
                                        HostAssetFormat::JetTexColorSpace colorSpace,
                                        int& outTexIdx) {
        outTexIdx = -1;
        if (!view.texture || !view.texture->image) {
            return Core::RuntimeResult::Success();
        }
        // Engine shaders currently sample TEXCOORD_0 (uv0) only; binding a texture authored for
        // TEXCOORD_1+ onto uv0 produces corrupted shading (e.g. AO atlas mapped onto tiled fabric).
        const cgltf_int effectiveTexCoord =
            (view.has_transform && view.transform.has_texcoord) ? view.transform.texcoord
                                                                : view.texcoord;
        if (effectiveTexCoord != 0) {
            WarnOnce("Skipping texture slot referencing unsupported TEXCOORD_1+ set.");
            return Core::RuntimeResult::Success();
        }
        const cgltf_size imgIdx = static_cast<cgltf_size>(view.texture->image - data->images);
        const auto key = std::make_pair(imgIdx, colorSpace);
        auto it = textureMap.find(key);
        if (it != textureMap.end()) {
            outTexIdx = it->second;
            return Core::RuntimeResult::Success();
        }

        ExtractedTexture tex{};
        if (const auto r = ReadGltfImageBytes(*view.texture->image, sourceDir, tex.imageBytes);
            !r) {
            return r;
        }
        std::uint32_t w = 0, h = 0;
        HostAssetFormat::JetTexSourceEncoding enc = HostAssetFormat::JetTexSourceEncoding::Png;
        if (const auto r = ProbeAndValidateImageBytes(tex.imageBytes, w, h, enc); !r) {
            return r;
        }

        const std::size_t texOrdinal = scene->textures.size();
        const std::string fallback = stem + "_" + std::to_string(texOrdinal);
        std::string rawName;
        if (view.texture->name && view.texture->name[0] != '\0') {
            rawName = view.texture->name;
        } else if (view.texture->image->name && view.texture->image->name[0] != '\0') {
            rawName = view.texture->image->name;
        } else if (view.texture->image->uri && !IsDataUri(view.texture->image->uri)) {
            rawName = fs::path(view.texture->image->uri).stem().string();
        }
        tex.suggestedName = SanitizeAsciiName(rawName, fallback, 48);
        tex.colorSpace = colorSpace;
        tex.filterMode = MapFilterMode(view.texture->sampler);
        tex.wrapS = view.texture->sampler ? MapWrapMode(view.texture->sampler->wrap_s)
                                          : HostAssetFormat::JetTexWrapMode::Repeat;
        tex.wrapT = view.texture->sampler ? MapWrapMode(view.texture->sampler->wrap_t)
                                          : HostAssetFormat::JetTexWrapMode::Repeat;

        outTexIdx = static_cast<int>(scene->textures.size());
        scene->textures.push_back(std::move(tex));
        textureMap.emplace(key, outTexIdx);
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult RegisterMaterial(const cgltf_material* gltfMat, int& outMatIdx) {
        const int gltfIdx = gltfMat ? static_cast<int>(gltfMat - data->materials) : -1;
        auto it = materialMap.find(gltfIdx);
        if (it != materialMap.end()) {
            outMatIdx = it->second;
            return Core::RuntimeResult::Success();
        }

        ExtractedMaterial mat{};
        if (!gltfMat) {
            mat.isDefaultFallback = true;
            mat.suggestedName = stem + "_Default";
            mat.slotKey = "default";
            mat.masterMaterial = HostAssetFormat::JetMasterMaterial::StandardPbr;
        } else {
            const std::string fallback = stem + "_" + std::to_string(gltfIdx);
            const std::string rawName = (gltfMat->name && gltfMat->name[0] != '\0')
                                            ? std::string(gltfMat->name)
                                            : std::string{};
            mat.suggestedName = SanitizeAsciiName(rawName, fallback, 48);
            mat.slotKey = SanitizeAsciiName(rawName, "slot_" + std::to_string(gltfIdx),
                                            HostAssetFormat::kMaxJetMeshSlotKeyBytes);

            mat.masterMaterial = gltfMat->unlit ? HostAssetFormat::JetMasterMaterial::Unlit
                                                : HostAssetFormat::JetMasterMaterial::StandardPbr;

            switch (gltfMat->alpha_mode) {
            case cgltf_alpha_mode_mask:
                mat.alphaMode = HostAssetFormat::JetAlphaMode::Mask;
                break;
            case cgltf_alpha_mode_blend:
                mat.alphaMode = HostAssetFormat::JetAlphaMode::Blend;
                break;
            case cgltf_alpha_mode_opaque:
            default:
                mat.alphaMode = HostAssetFormat::JetAlphaMode::Opaque;
                break;
            }
            mat.alphaCutoff = std::clamp(gltfMat->alpha_cutoff, 0.0f, 1.0f);
            mat.doubleSided = gltfMat->double_sided != 0;

            if (gltfMat->has_pbr_metallic_roughness) {
                const auto& pbr = gltfMat->pbr_metallic_roughness;
                for (int i = 0; i < 4; ++i) {
                    mat.parameters.baseColorFactor[i] =
                        std::isfinite(pbr.base_color_factor[i])
                            ? std::clamp(pbr.base_color_factor[i], 0.0f, 1.0f)
                            : 1.0f;
                }
                mat.parameters.metallicFactor = std::clamp(pbr.metallic_factor, 0.0f, 1.0f);
                mat.parameters.roughnessFactor = std::clamp(pbr.roughness_factor, 0.0f, 1.0f);
                if (const auto r = RegisterTexture(pbr.base_color_texture,
                                                   HostAssetFormat::JetTexColorSpace::Srgb,
                                                   mat.baseColorTexIndex);
                    !r) {
                    return r;
                }
                if (const auto r = RegisterTexture(pbr.metallic_roughness_texture,
                                                   HostAssetFormat::JetTexColorSpace::Linear,
                                                   mat.metallicRoughnessTexIndex);
                    !r) {
                    return r;
                }
            }
            if (gltfMat->normal_texture.texture) {
                mat.parameters.normalScale = std::isfinite(gltfMat->normal_texture.scale)
                                                 ? std::max(0.0f, gltfMat->normal_texture.scale)
                                                 : 1.0f;
                if (const auto r = RegisterTexture(gltfMat->normal_texture,
                                                   HostAssetFormat::JetTexColorSpace::Linear,
                                                   mat.normalTexIndex);
                    !r) {
                    return r;
                }
            }
            if (gltfMat->occlusion_texture.texture) {
                mat.parameters.occlusionStrength =
                    std::clamp(gltfMat->occlusion_texture.scale, 0.0f, 1.0f);
                if (const auto r = RegisterTexture(gltfMat->occlusion_texture,
                                                   HostAssetFormat::JetTexColorSpace::Linear,
                                                   mat.occlusionTexIndex);
                    !r) {
                    return r;
                }
            }
            for (int i = 0; i < 3; ++i) {
                mat.parameters.emissiveFactor[i] =
                    std::isfinite(gltfMat->emissive_factor[i])
                        ? std::clamp(gltfMat->emissive_factor[i], 0.0f, 1.0f)
                        : 0.0f;
            }
            if (gltfMat->emissive_texture.texture) {
                if (const auto r = RegisterTexture(gltfMat->emissive_texture,
                                                   HostAssetFormat::JetTexColorSpace::Srgb,
                                                   mat.emissiveTexIndex);
                    !r) {
                    return r;
                }
            }
        }

        outMatIdx = static_cast<int>(scene->materials.size());
        scene->materials.push_back(std::move(mat));
        materialMap.emplace(gltfIdx, outMatIdx);
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult ExtractMesh(const cgltf_mesh& gltfMesh, std::uint32_t gltfMeshIndex,
                                    const float* bakeMatrix, // nullptr if unbaked
                                    std::uint32_t outputSourceMeshIndex, ExtractedMesh& outMesh) {
        struct PrimitiveBucket final {
            int materialIndex = -1;
            std::string slotKey;
            std::vector<HostAssetFormat::JetMeshVertex> vertices;
            std::vector<std::uint32_t> indices;
        };

        std::map<int, PrimitiveBucket> bucketsByMat;
        bool hasAnyTrianglePrimitive = false;

        // Precompute baking transform info if baking
        float bakeDet = 1.0f;
        Vec3 invTransCol0{1.0f, 0.0f, 0.0f};
        Vec3 invTransCol1{0.0f, 1.0f, 0.0f};
        Vec3 invTransCol2{0.0f, 0.0f, 1.0f};
        if (bakeMatrix) {
            const Vec3 c0{bakeMatrix[0], bakeMatrix[1], bakeMatrix[2]};
            const Vec3 c1{bakeMatrix[4], bakeMatrix[5], bakeMatrix[6]};
            const Vec3 c2{bakeMatrix[8], bakeMatrix[9], bakeMatrix[10]};
            bakeDet = Dot(c0, Cross(c1, c2));
            if (!std::isfinite(bakeDet) || std::fabs(bakeDet) < 1e-12f) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "Singular parent transform matrix cannot be baked into mesh.");
            }
            const float invDet = 1.0f / bakeDet;
            invTransCol0 = Scale(Cross(c1, c2), invDet);
            invTransCol1 = Scale(Cross(c2, c0), invDet);
            invTransCol2 = Scale(Cross(c0, c1), invDet);
        }

        for (cgltf_size p = 0; p < gltfMesh.primitives_count; ++p) {
            const cgltf_primitive& prim = gltfMesh.primitives[p];
            if (prim.targets_count > 0) {
                WarnOnce("Ignoring glTF morph targets.");
            }
            if (prim.type == cgltf_primitive_type_points ||
                prim.type == cgltf_primitive_type_lines ||
                prim.type == cgltf_primitive_type_line_loop ||
                prim.type == cgltf_primitive_type_line_strip) {
                WarnOnce("Ignoring non-triangle primitive (POINTS/LINES).");
                continue;
            }
            if (prim.type != cgltf_primitive_type_triangles &&
                prim.type != cgltf_primitive_type_triangle_strip &&
                prim.type != cgltf_primitive_type_triangle_fan) {
                WarnOnce("Ignoring unsupported primitive topology.");
                continue;
            }

            const cgltf_accessor* posAcc = nullptr;
            const cgltf_accessor* normAcc = nullptr;
            const cgltf_accessor* uv0Acc = nullptr;
            const cgltf_accessor* tangAcc = nullptr;
            for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                const cgltf_attribute& attr = prim.attributes[a];
                if (attr.type == cgltf_attribute_type_position) {
                    posAcc = attr.data;
                } else if (attr.type == cgltf_attribute_type_normal) {
                    normAcc = attr.data;
                } else if (attr.type == cgltf_attribute_type_texcoord) {
                    if (attr.index == 0) {
                        uv0Acc = attr.data;
                    } else {
                        WarnOnce("Ignoring TEXCOORD_1+ attributes.");
                    }
                } else if (attr.type == cgltf_attribute_type_tangent) {
                    tangAcc = attr.data;
                } else if (attr.type == cgltf_attribute_type_color) {
                    WarnOnce("Ignoring COLOR_0 attributes.");
                }
            }
            if (!posAcc || posAcc->count == 0) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "glTF mesh primitive is missing POSITION attribute.");
            }
            if (posAcc->count > HostAssetFormat::kMaxJetMeshVertices) {
                return Fail(Core::RuntimeResultCode::CapacityExceeded,
                            "glTF primitive vertex count exceeds maximum mesh vertex limit.");
            }
            const std::size_t vCount = static_cast<std::size_t>(posAcc->count);

            std::vector<std::uint32_t> rawIndices;
            if (prim.indices) {
                if (prim.indices->count > HostAssetFormat::kMaxJetMeshIndices) {
                    return Fail(Core::RuntimeResultCode::CapacityExceeded,
                                "glTF primitive index count exceeds maximum mesh index limit.");
                }
                rawIndices.resize(static_cast<std::size_t>(prim.indices->count));
                for (cgltf_size i = 0; i < prim.indices->count; ++i) {
                    const cgltf_size idx = cgltf_accessor_read_index(prim.indices, i);
                    if (idx >= posAcc->count) {
                        return Fail(Core::RuntimeResultCode::DataInvalid,
                                    "glTF primitive index out of bounds.");
                    }
                    rawIndices[static_cast<std::size_t>(i)] = static_cast<std::uint32_t>(idx);
                }
            } else {
                rawIndices.resize(vCount);
                for (std::size_t i = 0; i < vCount; ++i) {
                    rawIndices[i] = static_cast<std::uint32_t>(i);
                }
            }

            std::vector<std::uint32_t> triIndices;
            if (prim.type == cgltf_primitive_type_triangles) {
                const std::size_t triCount = rawIndices.size() / 3;
                triIndices.reserve(triCount * 3);
                for (std::size_t i = 0; i < triCount * 3; ++i) {
                    triIndices.push_back(rawIndices[i]);
                }
            } else if (prim.type == cgltf_primitive_type_triangle_strip) {
                if (rawIndices.size() >= 3) {
                    if ((rawIndices.size() - 2) * 3 > HostAssetFormat::kMaxJetMeshIndices) {
                        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                                    "Expanded triangle strip exceeds maximum mesh index limit.");
                    }
                    triIndices.reserve((rawIndices.size() - 2) * 3);
                    for (std::size_t i = 0; i + 2 < rawIndices.size(); ++i) {
                        const std::uint32_t a = rawIndices[i];
                        const std::uint32_t b =
                            (i % 2 == 0) ? rawIndices[i + 1] : rawIndices[i + 2];
                        const std::uint32_t c =
                            (i % 2 == 0) ? rawIndices[i + 2] : rawIndices[i + 1];
                        if (a == b || b == c || c == a) {
                            continue;
                        }
                        triIndices.push_back(a);
                        triIndices.push_back(b);
                        triIndices.push_back(c);
                    }
                }
            } else if (prim.type == cgltf_primitive_type_triangle_fan) {
                if (rawIndices.size() >= 3) {
                    if ((rawIndices.size() - 2) * 3 > HostAssetFormat::kMaxJetMeshIndices) {
                        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                                    "Expanded triangle fan exceeds maximum mesh index limit.");
                    }
                    triIndices.reserve((rawIndices.size() - 2) * 3);
                    for (std::size_t i = 1; i + 1 < rawIndices.size(); ++i) {
                        const std::uint32_t a = rawIndices[0];
                        const std::uint32_t b = rawIndices[i];
                        const std::uint32_t c = rawIndices[i + 1];
                        if (a == b || b == c || c == a) {
                            continue;
                        }
                        triIndices.push_back(a);
                        triIndices.push_back(b);
                        triIndices.push_back(c);
                    }
                }
            }

            if (triIndices.size() < 3) {
                continue;
            }
            if (triIndices.size() > HostAssetFormat::kMaxJetMeshIndices) {
                return Fail(
                    Core::RuntimeResultCode::CapacityExceeded,
                    "glTF primitive triangle index count exceeds maximum mesh index limit.");
            }
            hasAnyTrianglePrimitive = true;

            std::vector<HostAssetFormat::JetMeshVertex> verts(vCount);
            for (std::size_t i = 0; i < vCount; ++i) {
                float pos[3] = {0.0f, 0.0f, 0.0f};
                if (!cgltf_accessor_read_float(posAcc, i, pos, 3) || !IsFinite3(pos)) {
                    return Fail(Core::RuntimeResultCode::DataInvalid,
                                "glTF POSITION attribute contains non-finite value.");
                }
                verts[i].position = {pos[0], pos[1], pos[2]};

                if (normAcc && i < static_cast<std::size_t>(normAcc->count)) {
                    float nrm[3] = {0.0f, 1.0f, 0.0f};
                    if (!cgltf_accessor_read_float(normAcc, i, nrm, 3) || !IsFinite3(nrm)) {
                        return Fail(Core::RuntimeResultCode::DataInvalid,
                                    "glTF NORMAL attribute contains non-finite value.");
                    }
                    const Vec3 nn = NormalizeOr({nrm[0], nrm[1], nrm[2]}, {0.0f, 1.0f, 0.0f});
                    verts[i].normal = {nn.x, nn.y, nn.z};
                }

                if (uv0Acc && i < static_cast<std::size_t>(uv0Acc->count)) {
                    float uv[2] = {0.0f, 0.0f};
                    if (!cgltf_accessor_read_float(uv0Acc, i, uv, 2) || !IsFinite2(uv)) {
                        return Fail(Core::RuntimeResultCode::DataInvalid,
                                    "glTF TEXCOORD_0 attribute contains non-finite value.");
                    }
                    verts[i].uv = {uv[0], uv[1]};
                } else {
                    verts[i].uv = {0.0f, 0.0f};
                }

                if (tangAcc && i < static_cast<std::size_t>(tangAcc->count)) {
                    float tan[4] = {1.0f, 0.0f, 0.0f, 1.0f};
                    if (!cgltf_accessor_read_float(tangAcc, i, tan, 4) || !IsFinite4(tan)) {
                        return Fail(Core::RuntimeResultCode::DataInvalid,
                                    "glTF TANGENT attribute contains non-finite value.");
                    }
                    const Vec3 tt = NormalizeOr({tan[0], tan[1], tan[2]}, {1.0f, 0.0f, 0.0f});
                    verts[i].tangent = {tt.x, tt.y, tt.z, (tan[3] < 0.0f) ? -1.0f : 1.0f};
                }
            }

            // Synthesize NORMAL if missing (in local space before baking, or after baking)
            if (!normAcc) {
                std::vector<Vec3> accum(vCount, {0.0f, 0.0f, 0.0f});
                for (std::size_t t = 0; t + 2 < triIndices.size(); t += 3) {
                    const std::uint32_t i0 = triIndices[t];
                    const std::uint32_t i1 = triIndices[t + 1];
                    const std::uint32_t i2 = triIndices[t + 2];
                    const Vec3 p0{verts[i0].position[0], verts[i0].position[1],
                                  verts[i0].position[2]};
                    const Vec3 p1{verts[i1].position[0], verts[i1].position[1],
                                  verts[i1].position[2]};
                    const Vec3 p2{verts[i2].position[0], verts[i2].position[1],
                                  verts[i2].position[2]};
                    const Vec3 fn = Cross(Sub(p1, p0), Sub(p2, p0));
                    accum[i0] = Add(accum[i0], fn);
                    accum[i1] = Add(accum[i1], fn);
                    accum[i2] = Add(accum[i2], fn);
                }
                for (std::size_t i = 0; i < vCount; ++i) {
                    const Vec3 nn = NormalizeOr(accum[i], {0.0f, 1.0f, 0.0f});
                    verts[i].normal = {nn.x, nn.y, nn.z};
                }
            }

            // Bake parent world transform into vertices if single-mesh mode
            if (bakeMatrix) {
                for (auto& v : verts) {
                    const float x = v.position[0], y = v.position[1], z = v.position[2];
                    v.position[0] =
                        bakeMatrix[0] * x + bakeMatrix[4] * y + bakeMatrix[8] * z + bakeMatrix[12];
                    v.position[1] =
                        bakeMatrix[1] * x + bakeMatrix[5] * y + bakeMatrix[9] * z + bakeMatrix[13];
                    v.position[2] =
                        bakeMatrix[2] * x + bakeMatrix[6] * y + bakeMatrix[10] * z + bakeMatrix[14];

                    const Vec3 n{v.normal[0], v.normal[1], v.normal[2]};
                    const Vec3 nt = Add(Add(Scale(invTransCol0, n.x), Scale(invTransCol1, n.y)),
                                        Scale(invTransCol2, n.z));
                    const Vec3 nn = NormalizeOr(nt, {0.0f, 1.0f, 0.0f});
                    v.normal = {nn.x, nn.y, nn.z};
                }
                if (bakeDet < 0.0f) {
                    for (std::size_t t = 0; t + 2 < triIndices.size(); t += 3) {
                        std::swap(triIndices[t + 1], triIndices[t + 2]);
                    }
                }
            }

            // Compute TANGENT via MikkTSpace (when missing or after baking)
            const bool needTangents = (!tangAcc) || (bakeMatrix != nullptr);
            if (needTangents) {
                if (uv0Acc) {
                    ComputeMikkTangents(verts, triIndices);
                } else {
                    for (auto& v : verts) {
                        v.tangent = OrthogonalTangent({v.normal[0], v.normal[1], v.normal[2]});
                    }
                }
            }

            int matIdx = -1;
            if (const auto r = RegisterMaterial(prim.material, matIdx); !r) {
                return r;
            }
            auto& bucket = bucketsByMat[matIdx];
            if (bucket.materialIndex == -1) {
                bucket.materialIndex = matIdx;
                bucket.slotKey = scene->materials[static_cast<std::size_t>(matIdx)].slotKey;
            }

            if (verts.size() > HostAssetFormat::kMaxJetMeshVertices - bucket.vertices.size() ||
                triIndices.size() > HostAssetFormat::kMaxJetMeshIndices - bucket.indices.size()) {
                return Fail(Core::RuntimeResultCode::CapacityExceeded,
                            "glTF mesh exceeds vertex or index count limit.");
            }
            const auto baseVertex = static_cast<std::uint32_t>(bucket.vertices.size());
            bucket.vertices.insert(bucket.vertices.end(), verts.begin(), verts.end());
            bucket.indices.reserve(bucket.indices.size() + triIndices.size());
            for (const std::uint32_t idx : triIndices) {
                bucket.indices.push_back(baseVertex + idx);
            }
        }

        if (!hasAnyTrianglePrimitive || bucketsByMat.empty()) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "glTF mesh contains no valid triangle primitives.");
        }
        if (bucketsByMat.size() > HostAssetFormat::kMaxJetMeshSlots) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded,
                        "glTF mesh exceeds maximum 32 material slots/sections per .jetmesh.");
        }

        // Deduplicate slot keys and sort strictly ascending by slotKey
        std::vector<PrimitiveBucket*> sortedBuckets;
        sortedBuckets.reserve(bucketsByMat.size());
        std::set<std::string> usedSlotKeys;
        for (auto& kv : bucketsByMat) {
            std::string candidate = kv.second.slotKey;
            if (!HostAssetFormat::IsValidJetMeshSlotKey(candidate)) {
                candidate = "slot_" + std::to_string(kv.second.materialIndex);
            }
            if (!usedSlotKeys.insert(candidate).second) {
                for (int suffix = 1;; ++suffix) {
                    std::string alt = candidate.substr(0, 56) + "_" + std::to_string(suffix);
                    if (usedSlotKeys.insert(alt).second) {
                        candidate = std::move(alt);
                        break;
                    }
                }
            }
            kv.second.slotKey = std::move(candidate);
            sortedBuckets.push_back(&kv.second);
        }
        std::sort(sortedBuckets.begin(), sortedBuckets.end(),
                  [](const PrimitiveBucket* a, const PrimitiveBucket* b) {
                      return a->slotKey < b->slotKey;
                  });

        ExtractedMesh mesh{};
        mesh.sourceMeshIndex = outputSourceMeshIndex;
        const std::string meshFallback = stem + "_Mesh" + std::to_string(gltfMeshIndex);
        const std::string rawMeshName = (gltfMesh.name && gltfMesh.name[0] != '\0')
                                            ? std::string(gltfMesh.name)
                                            : std::string{};
        mesh.suggestedName = SanitizeAsciiName(rawMeshName, meshFallback, 48);

        mesh.boundsMin = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                          std::numeric_limits<float>::max()};
        mesh.boundsMax = {std::numeric_limits<float>::lowest(),
                          std::numeric_limits<float>::lowest(),
                          std::numeric_limits<float>::lowest()};

        for (std::size_t s = 0; s < sortedBuckets.size(); ++s) {
            const PrimitiveBucket& bucket = *sortedBuckets[s];
            const auto baseVertex = static_cast<std::uint32_t>(mesh.vertices.size());
            const auto firstIndex = static_cast<std::uint32_t>(mesh.indices.size());

            mesh.slots.push_back({bucket.slotKey, bucket.materialIndex});
            HostAssetFormat::JetMeshSection section{};
            section.firstIndex = firstIndex;
            section.indexCount = static_cast<std::uint32_t>(bucket.indices.size());
            section.slotIndex = static_cast<std::uint32_t>(s);
            section.reserved = 0;
            mesh.sections.push_back(section);

            for (const auto& v : bucket.vertices) {
                for (int c = 0; c < 3; ++c) {
                    mesh.boundsMin[c] = std::min(mesh.boundsMin[c], v.position[c]);
                    mesh.boundsMax[c] = std::max(mesh.boundsMax[c], v.position[c]);
                }
                mesh.vertices.push_back(v);
            }
            for (const std::uint32_t idx : bucket.indices) {
                mesh.indices.push_back(baseVertex + idx);
            }
        }

        if (mesh.vertices.size() > HostAssetFormat::kMaxJetMeshVertices ||
            mesh.indices.size() > HostAssetFormat::kMaxJetMeshIndices) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded,
                        "glTF mesh exceeds vertex or index count limit.");
        }
        mesh.indexStride = (mesh.vertices.size() <= 65535u) ? 2u : 4u;

        outMesh = std::move(mesh);
        return Core::RuntimeResult::Success();
    }
};

struct CgltfGuard final {
    std::vector<std::uint8_t> fileBytes;
    cgltf_data* data = nullptr;
    ~CgltfGuard() {
        if (data) {
            cgltf_free(data);
        }
    }
};

Core::RuntimeResult LoadAndValidateCgltf(const fs::path& sourcePath, CgltfGuard& outGuard,
                                         std::vector<std::string>& outWarnings) {
    if (!IsSupportedGltfExtension(sourcePath)) {
        return Fail(Core::RuntimeResultCode::Unsupported,
                    "Unsupported glTF extension (expected .glb or .gltf).");
    }
    if (const auto r = ReadFileBytes(sourcePath, outGuard.fileBytes); !r) {
        return r;
    }

    cgltf_options opts{};
    cgltf_data* data = nullptr;
    const cgltf_result parseRes =
        cgltf_parse(&opts, outGuard.fileBytes.data(), outGuard.fileBytes.size(), &data);
    if (parseRes != cgltf_result_success || !data) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Failed to parse glTF/GLB file.");
    }
    outGuard.data = data;

    if (const auto r = CheckUnsupportedExtensions(data); !r) {
        return r;
    }

    const fs::path sourceDir =
        sourcePath.has_parent_path() ? sourcePath.parent_path() : fs::current_path();
    if (const auto r = ValidateAllExternalUris(data, sourceDir); !r) {
        return r;
    }

    const std::string pathStr = sourcePath.string();
    const cgltf_result bufRes = cgltf_load_buffers(&opts, data, pathStr.c_str());
    if (bufRes != cgltf_result_success) {
        return Fail(Core::RuntimeResultCode::IoFailure, "Failed to load glTF buffers.");
    }

    const cgltf_result valRes = cgltf_validate(data);
    if (valRes != cgltf_result_success) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "glTF validation failed.");
    }

    if (data->skins_count > 0) {
        outWarnings.push_back("Ignoring glTF skins.");
    }
    if (data->animations_count > 0) {
        outWarnings.push_back("Ignoring glTF animations.");
    }
    if (data->cameras_count > 0) {
        outWarnings.push_back("Ignoring glTF cameras.");
    }
    bool hasLights = data->lights_count > 0;
    if (!hasLights) {
        for (cgltf_size i = 0; i < data->extensions_used_count; ++i) {
            if (data->extensions_used[i] &&
                std::strcmp(data->extensions_used[i], "KHR_lights_punctual") == 0) {
                hasLights = true;
                break;
            }
        }
    }
    if (hasLights) {
        outWarnings.push_back("Ignoring KHR_lights_punctual.");
    }

    return Core::RuntimeResult::Success();
}

bool NodeHasMeshInSubtree(const cgltf_node* node) {
    if (!node) {
        return false;
    }
    if (node->mesh) {
        return true;
    }
    for (cgltf_size i = 0; i < node->children_count; ++i) {
        if (NodeHasMeshInSubtree(node->children[i])) {
            return true;
        }
    }
    return false;
}

void CollectActiveRoots(const cgltf_data* data, std::vector<const cgltf_node*>& outRoots) {
    const cgltf_scene* scene =
        data->scene ? data->scene : (data->scenes_count > 0 ? &data->scenes[0] : nullptr);
    if (scene && scene->nodes_count > 0) {
        for (cgltf_size i = 0; i < scene->nodes_count; ++i) {
            if (scene->nodes[i]) {
                outRoots.push_back(scene->nodes[i]);
            }
        }
    } else {
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            if (!data->nodes[i].parent) {
                outRoots.push_back(&data->nodes[i]);
            }
        }
    }
}

void CollectMeshNodes(const cgltf_node* node, std::vector<const cgltf_node*>& outMeshNodes) {
    if (!node) {
        return;
    }
    if (node->mesh) {
        outMeshNodes.push_back(node);
    }
    for (cgltf_size i = 0; i < node->children_count; ++i) {
        CollectMeshNodes(node->children[i], outMeshNodes);
    }
}

} // namespace

bool IsSupportedGltfExtension(const fs::path& path) {
    const std::string ext = ToLowerAscii(path.extension().string());
    return ext == ".glb" || ext == ".gltf";
}

Core::RuntimeResult ExtractGltfScene(const fs::path& sourcePath, ExtractedGltfScene& outScene,
                                     std::vector<std::string>& outWarnings) {
    CgltfGuard guard{};
    if (const auto r = LoadAndValidateCgltf(sourcePath, guard, outWarnings); !r) {
        return r;
    }
    const cgltf_data* data = guard.data;

    ExtractedGltfScene scene{};
    scene.stem = SanitizeAsciiName(sourcePath.stem().string(), "Asset", 48);

    std::vector<const cgltf_node*> roots;
    CollectActiveRoots(data, roots);

    std::vector<const cgltf_node*> meshNodes;
    for (const cgltf_node* root : roots) {
        CollectMeshNodes(root, meshNodes);
    }
    if (meshNodes.empty()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "glTF scene contains no mesh nodes.");
    }

    GltfExtractionState state{};
    state.data = data;
    state.sourceDir = sourcePath.has_parent_path() ? sourcePath.parent_path() : fs::current_path();
    state.stem = scene.stem;
    state.warnings = &outWarnings;
    state.scene = &scene;

    if (meshNodes.size() == 1) {
        scene.isSingleMesh = true;
        const cgltf_node* onlyNode = meshNodes[0];
        float worldMat[16]{};
        cgltf_node_transform_world(onlyNode, worldMat);

        const auto gltfMeshIdx = static_cast<std::uint32_t>(onlyNode->mesh - data->meshes);
        ExtractedMesh mesh{};
        if (const auto r = state.ExtractMesh(*onlyNode->mesh, gltfMeshIdx, worldMat,
                                             HostAssetFormat::kSingleMeshBakedSourceIndex, mesh);
            !r) {
            return r;
        }
        scene.meshes.push_back(std::move(mesh));
        outScene = std::move(scene);
        return Core::RuntimeResult::Success();
    }

    // Multi-node or instanced mesh mode
    scene.isSingleMesh = false;
    std::map<cgltf_size, int> gltfMeshToExtracted;
    std::set<std::string> usedNodeKeys;

    auto allocateNodeKey = [&](const cgltf_node* node, std::size_t ordinal) -> std::string {
        const std::string raw =
            (node->name && node->name[0] != '\0') ? std::string(node->name) : std::string{};
        std::string key;
        key.reserve(std::min<std::size_t>(raw.size() + 2u, 56u));
        for (const char ch : raw) {
            if (key.size() >= 56u) {
                break;
            }
            if (ch >= 'a' && ch <= 'z') {
                key.push_back(ch);
            } else if (ch >= 'A' && ch <= 'Z') {
                key.push_back(static_cast<char>(ch - 'A' + 'a'));
            } else if (ch >= '0' && ch <= '9') {
                key.push_back(ch);
            } else {
                if (!key.empty() && key.back() != '_') {
                    key.push_back('_');
                }
            }
        }
        while (!key.empty() && key.back() == '_') {
            key.pop_back();
        }
        if (key.empty()) {
            key = "node_" + std::to_string(ordinal);
        } else if (key[0] < 'a' || key[0] > 'z') {
            key = ("n_" + key).substr(0, 56u);
        }
        if (usedNodeKeys.insert(key).second) {
            return key;
        }
        for (int suffix = 1;; ++suffix) {
            std::string alt = key.substr(0, 50) + "_" + std::to_string(suffix);
            if (usedNodeKeys.insert(alt).second) {
                return alt;
            }
        }
    };

    std::function<Core::RuntimeResult(const cgltf_node*, const std::string&)> visitNode =
        [&](const cgltf_node* node, const std::string& parentKey) -> Core::RuntimeResult {
        if (!NodeHasMeshInSubtree(node)) {
            return Core::RuntimeResult::Success();
        }
        if (scene.modelNodes.size() >= kMaxModelNodesLimit) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded,
                        "glTF model exceeds maximum 63 nodes per .jetmodel.");
        }

        ExtractedModelNode outNode{};
        outNode.key = allocateNodeKey(node, scene.modelNodes.size());
        outNode.parentKey = parentKey;
        outNode.isMesh = (node->mesh != nullptr);

        if (node->has_matrix) {
            DecomposeMatrixToTrs(node->matrix, outNode.translation, outNode.rotation,
                                 outNode.scale);
        } else {
            if (node->has_translation) {
                outNode.translation = {node->translation[0], node->translation[1],
                                       node->translation[2]};
            }
            if (node->has_rotation) {
                const float qx = node->rotation[0], qy = node->rotation[1], qz = node->rotation[2],
                            qw = node->rotation[3];
                const float len = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
                if (len > 1e-12f && std::isfinite(len)) {
                    outNode.rotation = {qx / len, qy / len, qz / len, qw / len};
                }
            }
            if (node->has_scale) {
                outNode.scale = {node->scale[0], node->scale[1], node->scale[2]};
            }
        }
        for (int c = 0; c < 3; ++c) {
            if (!std::isfinite(outNode.scale[c]) || std::fabs(outNode.scale[c]) < 1e-8f) {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "glTF node has zero or non-finite scale.");
            }
        }

        if (node->mesh) {
            const cgltf_size gltfMeshIdx = static_cast<cgltf_size>(node->mesh - data->meshes);
            auto it = gltfMeshToExtracted.find(gltfMeshIdx);
            if (it == gltfMeshToExtracted.end()) {
                ExtractedMesh mesh{};
                if (const auto r =
                        state.ExtractMesh(*node->mesh, static_cast<std::uint32_t>(gltfMeshIdx),
                                          nullptr, static_cast<std::uint32_t>(gltfMeshIdx), mesh);
                    !r) {
                    return r;
                }
                const int extractedIdx = static_cast<int>(scene.meshes.size());
                scene.meshes.push_back(std::move(mesh));
                gltfMeshToExtracted.emplace(gltfMeshIdx, extractedIdx);
                outNode.extractedMeshIndex = extractedIdx;
            } else {
                outNode.extractedMeshIndex = it->second;
            }
        }

        const std::string myKey = outNode.key;
        scene.modelNodes.push_back(std::move(outNode));

        for (cgltf_size i = 0; i < node->children_count; ++i) {
            if (const auto r = visitNode(node->children[i], myKey); !r) {
                return r;
            }
        }
        return Core::RuntimeResult::Success();
    };

    for (const cgltf_node* root : roots) {
        if (const auto r = visitNode(root, "@root"); !r) {
            return r;
        }
    }

    // Enforce <= 64 unique direct dependencies per .jetmodel (unique meshes + unique materials referenced)
    const std::size_t uniqueDirectDeps = scene.meshes.size() + scene.materials.size();
    if (uniqueDirectDeps > kMaxModelDirectDepsLimit) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "glTF model exceeds maximum 64 unique direct dependencies per .jetmodel.");
    }

    outScene = std::move(scene);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult ExtractGltfSingleMeshByIndex(const fs::path& sourcePath,
                                                 std::uint32_t sourceMeshIndex,
                                                 ExtractedGltfScene& outScene,
                                                 ExtractedMesh& outMesh,
                                                 std::vector<std::string>& outWarnings) {
    if (sourceMeshIndex == HostAssetFormat::kSingleMeshBakedSourceIndex) {
        if (const auto r = ExtractGltfScene(sourcePath, outScene, outWarnings); !r) {
            return r;
        }
        if (!outScene.isSingleMesh || outScene.meshes.empty()) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Source glTF is no longer a single-mesh scene for baked reimport.");
        }
        outMesh = outScene.meshes[0];
        return Core::RuntimeResult::Success();
    }

    CgltfGuard guard{};
    if (const auto r = LoadAndValidateCgltf(sourcePath, guard, outWarnings); !r) {
        return r;
    }
    const cgltf_data* data = guard.data;
    if (sourceMeshIndex >= data->meshes_count) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "sourceMeshIndex is out of range for source glTF.");
    }

    ExtractedGltfScene scene{};
    scene.stem = SanitizeAsciiName(sourcePath.stem().string(), "Asset", 48);
    scene.isSingleMesh = false;

    GltfExtractionState state{};
    state.data = data;
    state.sourceDir = sourcePath.has_parent_path() ? sourcePath.parent_path() : fs::current_path();
    state.stem = scene.stem;
    state.warnings = &outWarnings;
    state.scene = &scene;

    if (const auto r = state.ExtractMesh(data->meshes[sourceMeshIndex], sourceMeshIndex, nullptr,
                                         sourceMeshIndex, outMesh);
        !r) {
        return r;
    }
    outScene = std::move(scene);
    return Core::RuntimeResult::Success();
}

std::string SerializeJetModelToml(const Asset::AssetId& modelId, std::string_view modelName,
                                  const std::vector<ExtractedModelNode>& nodes,
                                  const std::vector<std::string>& meshContentPaths) {
    std::ostringstream out;
    out << "format = 'jetmodel'\n";
    out << "version = 1\n";
    out << "assetId = " << FormatTomlString(Asset::ToString(modelId)) << "\n";
    out << "name = " << FormatTomlString(modelName) << "\n";

    for (const auto& node : nodes) {
        out << "\n[[nodes]]\n";
        out << "key = " << FormatTomlString(node.key) << "\n";
        out << "kind = " << (node.isMesh ? "'mesh'" : "'scene'") << "\n";
        out << "parent = " << FormatTomlString(node.parentKey) << "\n";
        if (node.isMesh) {
            out << "mesh = "
                << FormatTomlString(
                       meshContentPaths[static_cast<std::size_t>(node.extractedMeshIndex)])
                << "\n";
            out << "visible = true\n";
        }
        out << "[nodes.transform]\n";
        out << "translation = [ " << FormatTomlFloat(node.translation[0]) << ", "
            << FormatTomlFloat(node.translation[1]) << ", " << FormatTomlFloat(node.translation[2])
            << " ]\n";
        out << "rotation = [ " << FormatTomlFloat(node.rotation[0]) << ", "
            << FormatTomlFloat(node.rotation[1]) << ", " << FormatTomlFloat(node.rotation[2])
            << ", " << FormatTomlFloat(node.rotation[3]) << " ]\n";
        out << "scale = [ " << FormatTomlFloat(node.scale[0]) << ", "
            << FormatTomlFloat(node.scale[1]) << ", " << FormatTomlFloat(node.scale[2]) << " ]\n";
    }
    return out.str();
}

Core::RuntimeResult ImportGltf(const ImportOptions& options, ImportReport& outReport) {
    std::string destContentDir;
    if (const auto r = NormalizeContentDir(options.destContentDir, destContentDir); !r) {
        return r;
    }
    std::string importSource;
    if (const auto r =
            MakeImportSourceString(options.sourcePath, options.projectRoot, importSource);
        !r) {
        return r;
    }

    ExtractedGltfScene scene{};
    if (const auto r = ExtractGltfScene(options.sourcePath, scene, outReport.warnings); !r) {
        return r;
    }

    const std::string meshDir =
        options.createSubfolders ? JoinContentPath(destContentDir, "Meshes") : destContentDir;
    const std::string matDir =
        options.createSubfolders ? JoinContentPath(destContentDir, "Materials") : destContentDir;
    const std::string texDir =
        options.createSubfolders ? JoinContentPath(destContentDir, "Textures") : destContentDir;
    const auto toFullPath = [&](const std::string& contentPath) -> fs::path {
        return options.projectRoot.empty() ? fs::path(contentPath)
                                           : (options.projectRoot / contentPath);
    };

    // Allocate unique output filenames for textures, materials, meshes, and optional model
    std::set<std::string> plannedPaths;
    auto allocateUniquePath = [&](const std::string& dir, const std::string& baseName,
                                  const std::string& ext) -> std::string {
        std::string candidate = JoinContentPath(dir, baseName + ext);
        if (plannedPaths.insert(ToLowerAscii(candidate)).second) {
            return candidate;
        }
        for (int suffix = 1;; ++suffix) {
            std::string alt = JoinContentPath(dir, baseName + "_" + std::to_string(suffix) + ext);
            if (plannedPaths.insert(ToLowerAscii(alt)).second) {
                return alt;
            }
        }
    };

    std::vector<std::string> texPaths(scene.textures.size());
    for (std::size_t i = 0; i < scene.textures.size(); ++i) {
        const std::string base = "T_" + scene.textures[i].suggestedName;
        texPaths[i] = allocateUniquePath(texDir, base, ".jettex");
        if (!HostAssetFormat::IsValidContentTexturePath(texPaths[i])) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Generated .jettex path is invalid: " + texPaths[i]);
        }
    }

    std::vector<std::string> matPaths(scene.materials.size());
    for (std::size_t i = 0; i < scene.materials.size(); ++i) {
        const std::string base = "M_" + scene.materials[i].suggestedName;
        matPaths[i] = allocateUniquePath(matDir, base, ".jetmat");
        if (!HostAssetFormat::IsValidContentMaterialPath(matPaths[i])) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Generated .jetmat path is invalid: " + matPaths[i]);
        }
    }

    std::vector<std::string> meshPaths(scene.meshes.size());
    if (scene.isSingleMesh) {
        meshPaths[0] = allocateUniquePath(meshDir, scene.stem, ".jetmesh");
    } else {
        for (std::size_t i = 0; i < scene.meshes.size(); ++i) {
            const std::string base = scene.stem + "_" + scene.meshes[i].suggestedName;
            meshPaths[i] = allocateUniquePath(meshDir, base, ".jetmesh");
        }
    }
    for (const auto& mp : meshPaths) {
        if (!HostAssetFormat::IsValidContentAssetPath(mp, ".jetmesh")) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Generated .jetmesh path is invalid: " + mp);
        }
    }

    std::string modelPath;
    if (!scene.isSingleMesh) {
        modelPath = allocateUniquePath(destContentDir, scene.stem, ".jetmodel");
        if (!HostAssetFormat::IsValidContentAssetPath(modelPath, ".jetmodel")) {
            return Fail(Core::RuntimeResultCode::InvalidArgument,
                        "Generated .jetmodel path is invalid: " + modelPath);
        }
    }

    // Pre-flight collision checks before encoding or writing any files
    for (const auto& p : texPaths) {
        if (const auto r = CheckOutputCollision(toFullPath(p), p, options.overwrite); !r)
            return r;
    }
    for (const auto& p : matPaths) {
        if (const auto r = CheckOutputCollision(toFullPath(p), p, options.overwrite); !r)
            return r;
    }
    for (const auto& p : meshPaths) {
        if (const auto r = CheckOutputCollision(toFullPath(p), p, options.overwrite); !r)
            return r;
    }
    if (!modelPath.empty()) {
        if (const auto r =
                CheckOutputCollision(toFullPath(modelPath), modelPath, options.overwrite);
            !r)
            return r;
    }

    // Encode and validate all outputs in memory before writing any file to disk
    struct StagedBinary {
        std::string contentPath;
        std::vector<std::uint8_t> bytes;
    };
    struct StagedText {
        std::string contentPath;
        std::string text;
    };
    std::vector<StagedBinary> stagedTex;
    stagedTex.reserve(scene.textures.size());
    for (std::size_t i = 0; i < scene.textures.size(); ++i) {
        const auto& srcTex = scene.textures[i];
        BuildJetTexParams params{};
        params.colorSpace = srcTex.colorSpace;
        params.generateMipmaps = true;
        params.filterMode = srcTex.filterMode;
        params.wrapS = srcTex.wrapS;
        params.wrapT = srcTex.wrapT;
        params.importSource = importSource;

        HostAssetFormat::JetTexData texData{};
        std::vector<std::uint8_t> encoded;
        if (const auto r = BuildJetTexFromImageBytes(srcTex.imageBytes, params, texData, encoded);
            !r) {
            return r;
        }
        stagedTex.push_back({texPaths[i], std::move(encoded)});
    }

    std::vector<StagedText> stagedMats;
    stagedMats.reserve(scene.materials.size());
    for (std::size_t i = 0; i < scene.materials.size(); ++i) {
        const auto& srcMat = scene.materials[i];
        HostAssetFormat::JetMaterialDesc mat{};
        mat.assetId = GenerateAssetId();
        mat.importSource = importSource;
        mat.masterMaterial = srcMat.masterMaterial;
        mat.alphaMode = srcMat.alphaMode;
        mat.alphaCutoff = srcMat.alphaCutoff;
        mat.doubleSided = srcMat.doubleSided;
        mat.parameters = srcMat.parameters;
        if (srcMat.baseColorTexIndex >= 0)
            mat.textures.baseColorMap =
                texPaths[static_cast<std::size_t>(srcMat.baseColorTexIndex)];
        if (srcMat.metallicRoughnessTexIndex >= 0)
            mat.textures.metallicRoughnessMap =
                texPaths[static_cast<std::size_t>(srcMat.metallicRoughnessTexIndex)];
        if (srcMat.normalTexIndex >= 0)
            mat.textures.normalMap = texPaths[static_cast<std::size_t>(srcMat.normalTexIndex)];
        if (srcMat.occlusionTexIndex >= 0)
            mat.textures.occlusionMap =
                texPaths[static_cast<std::size_t>(srcMat.occlusionTexIndex)];
        if (srcMat.emissiveTexIndex >= 0)
            mat.textures.emissiveMap = texPaths[static_cast<std::size_t>(srcMat.emissiveTexIndex)];

        std::string tomlText;
        if (const auto r = HostAssetFormat::SerializeJetMaterialToml(mat, tomlText); !r) {
            return r;
        }
        stagedMats.push_back({matPaths[i], std::move(tomlText)});
    }

    std::vector<StagedBinary> stagedMeshes;
    stagedMeshes.reserve(scene.meshes.size());
    for (std::size_t i = 0; i < scene.meshes.size(); ++i) {
        const auto& srcMesh = scene.meshes[i];
        HostAssetFormat::JetMeshData mesh{};
        mesh.assetId = GenerateAssetId();
        mesh.flags = 0;
        mesh.sourceMeshIndex = srcMesh.sourceMeshIndex;
        mesh.boundsMin = srcMesh.boundsMin;
        mesh.boundsMax = srcMesh.boundsMax;
        mesh.indexStride = srcMesh.indexStride;
        mesh.importSource = importSource;
        mesh.slots.reserve(srcMesh.slots.size());
        for (const auto& slot : srcMesh.slots) {
            mesh.slots.push_back(
                {slot.slotKey, matPaths[static_cast<std::size_t>(slot.materialIndex)]});
        }
        mesh.sections = srcMesh.sections;
        mesh.vertices = srcMesh.vertices;
        mesh.indices = srcMesh.indices;

        std::vector<std::uint8_t> encoded;
        if (const auto r = HostAssetFormat::EncodeJetMesh(mesh, encoded); !r) {
            return r;
        }
        stagedMeshes.push_back({meshPaths[i], std::move(encoded)});
    }

    std::string stagedModelToml;
    if (!modelPath.empty()) {
        const Asset::AssetId modelId = GenerateAssetId();
        stagedModelToml = SerializeJetModelToml(modelId, scene.stem, scene.modelNodes, meshPaths);
    }

    // Write all validated outputs to disk
    for (const auto& item : stagedTex) {
        if (const auto r = WriteFileBytes(toFullPath(item.contentPath), item.bytes); !r) {
            return r;
        }
        outReport.emittedAssets.push_back(item.contentPath);
    }
    for (const auto& item : stagedMats) {
        if (const auto r = WriteFileText(toFullPath(item.contentPath), item.text); !r) {
            return r;
        }
        outReport.emittedAssets.push_back(item.contentPath);
    }
    for (const auto& item : stagedMeshes) {
        if (const auto r = WriteFileBytes(toFullPath(item.contentPath), item.bytes); !r) {
            return r;
        }
        outReport.emittedAssets.push_back(item.contentPath);
    }
    if (!modelPath.empty()) {
        if (const auto r = WriteFileText(toFullPath(modelPath), stagedModelToml); !r) {
            return r;
        }
        outReport.emittedAssets.push_back(modelPath);
        outReport.primaryAssetPath = modelPath;
    } else {
        outReport.primaryAssetPath = meshPaths[0];
    }

    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::AssetCooker
