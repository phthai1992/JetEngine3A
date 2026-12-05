#include "GltfImportUtils.h"
#include "HostAssetPaths.h"
#include "cgltf.h"
#include "mikktspace.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace JetEngine::AssetCooker::Detail {
namespace fs = std::filesystem;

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

} // namespace JetEngine::AssetCooker::Detail
