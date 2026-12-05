#include "AssetCookerRegistry.h"
#include "ContentCooker.h"
#include "CookedEnvelopeWriter.h"
#include "CookedPayload.h"
#include "EnvCooker.h"
#include "EnvImporter.h"
#include "GltfImporter.h"
#include "ImageImporter.h"
#include "ImportCommon.h"
#include "JetEnvCodec.h"
#include "JetMaterialFormat.h"
#include "JetMeshCodec.h"
#include "JetTexCodec.h"
#include "MaterialTomlParser.h"
#include "MeshSections.h"
#include "MipmapGen.h"
#include "Reimporter.h"
#include "TestFramework.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace AC = JetEngine::AssetCooker;
namespace HAF = JetEngine::HostAssetFormat;
namespace A = JetEngine::Asset;

struct TempDir final {
    fs::path path;
    TempDir() {
        std::random_device rng;
        std::ostringstream oss;
        oss << "JetEngine_AssetCookerTests_" << std::hex << rng() << "_" << rng();
        path = fs::temp_directory_path() / oss.str();
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

// Valid 1x1 red PNG (68 bytes)
std::vector<std::uint8_t> Make1x1Png() {
    return {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48,
            0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x02, 0x00, 0x00,
            0x00, 0x90, 0x77, 0x53, 0xDE, 0x00, 0x00, 0x00, 0x0C, 0x49, 0x44, 0x41, 0x54, 0x08,
            0xD7, 0x63, 0xF8, 0xCF, 0xC0, 0x00, 0x00, 0x03, 0x01, 0x01, 0x00, 0x18, 0xDD, 0x8D,
            0xB0, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
}

// Valid 2x2 PNG (75 bytes)
std::vector<std::uint8_t> Make2x2Png() {
    return {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49,
            0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x02,
            0x00, 0x00, 0x00, 0xFD, 0xD4, 0x9A, 0x73, 0x00, 0x00, 0x00, 0x13, 0x49, 0x44,
            0x41, 0x54, 0x78, 0x9C, 0x63, 0xF8, 0xCF, 0xC0, 0xF0, 0x9F, 0x01, 0x8C, 0xFF,
            0x33, 0x30, 0x00, 0x00, 0x1F, 0xEE, 0x03, 0xFD, 0x35, 0x1B, 0x00, 0x33, 0x00,
            0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
}

// Valid 1x1 baseline JPEG (634 bytes)
std::vector<std::uint8_t> Make1x1Jpeg() {
    return {
        0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 0x4A, 0x46, 0x49, 0x46, 0x00, 0x01, 0x01, 0x01, 0x00,
        0x60, 0x00, 0x60, 0x00, 0x00, 0xFF, 0xDB, 0x00, 0x43, 0x00, 0x03, 0x02, 0x02, 0x03, 0x02,
        0x02, 0x03, 0x03, 0x03, 0x03, 0x04, 0x03, 0x03, 0x04, 0x05, 0x08, 0x05, 0x05, 0x04, 0x04,
        0x05, 0x0A, 0x07, 0x07, 0x06, 0x08, 0x0C, 0x0A, 0x0C, 0x0C, 0x0B, 0x0A, 0x0B, 0x0B, 0x0D,
        0x0E, 0x12, 0x10, 0x0D, 0x0E, 0x11, 0x0E, 0x0B, 0x0B, 0x10, 0x16, 0x10, 0x11, 0x13, 0x14,
        0x15, 0x15, 0x15, 0x0C, 0x0F, 0x17, 0x18, 0x16, 0x14, 0x18, 0x12, 0x14, 0x15, 0x14, 0xFF,
        0xDB, 0x00, 0x43, 0x01, 0x03, 0x04, 0x04, 0x05, 0x04, 0x05, 0x09, 0x05, 0x05, 0x09, 0x14,
        0x0D, 0x0B, 0x0D, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
        0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
        0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
        0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0xFF, 0xC0, 0x00, 0x11, 0x08, 0x00, 0x01,
        0x00, 0x01, 0x03, 0x01, 0x22, 0x00, 0x02, 0x11, 0x01, 0x03, 0x11, 0x01, 0xFF, 0xC4, 0x00,
        0x1F, 0x00, 0x00, 0x01, 0x05, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B,
        0xFF, 0xC4, 0x00, 0xB5, 0x10, 0x00, 0x02, 0x01, 0x03, 0x03, 0x02, 0x04, 0x03, 0x05, 0x05,
        0x04, 0x04, 0x00, 0x00, 0x01, 0x7D, 0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21,
        0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xA1, 0x08,
        0x23, 0x42, 0xB1, 0xC1, 0x15, 0x52, 0xD1, 0xF0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0A,
        0x16, 0x17, 0x18, 0x19, 0x1A, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x34, 0x35, 0x36, 0x37,
        0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x53, 0x54, 0x55, 0x56,
        0x57, 0x58, 0x59, 0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x73, 0x74, 0x75,
        0x76, 0x77, 0x78, 0x79, 0x7A, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x92, 0x93,
        0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9,
        0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6,
        0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xE1, 0xE2,
        0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7,
        0xF8, 0xF9, 0xFA, 0xFF, 0xC4, 0x00, 0x1F, 0x01, 0x00, 0x03, 0x01, 0x01, 0x01, 0x01, 0x01,
        0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05,
        0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0xFF, 0xC4, 0x00, 0xB5, 0x11, 0x00, 0x02, 0x01, 0x02,
        0x04, 0x04, 0x03, 0x04, 0x07, 0x05, 0x04, 0x04, 0x00, 0x01, 0x02, 0x77, 0x00, 0x01, 0x02,
        0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22,
        0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xA1, 0xB1, 0xC1, 0x09, 0x23, 0x33, 0x52, 0xF0, 0x15,
        0x62, 0x72, 0xD1, 0x0A, 0x16, 0x24, 0x34, 0xE1, 0x25, 0xF1, 0x17, 0x18, 0x19, 0x1A, 0x26,
        0x27, 0x28, 0x29, 0x2A, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47,
        0x48, 0x49, 0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x63, 0x64, 0x65, 0x66,
        0x67, 0x68, 0x69, 0x6A, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x82, 0x83, 0x84,
        0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A,
        0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7,
        0xB8, 0xB9, 0xBA, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4,
        0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA,
        0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA, 0xFF, 0xDA, 0x00, 0x0C, 0x03, 0x01,
        0x00, 0x02, 0x11, 0x03, 0x11, 0x00, 0x3F, 0x00, 0xF9, 0xD2, 0x8A, 0x28, 0xAF, 0xC3, 0x0F,
        0xF5, 0x4C, 0xFF, 0xD9};
}

// PNG header claiming 16385x1 (for >16384px hard-reject test)
std::vector<std::uint8_t> MakeOversizedPngHeader() {
    auto png = Make1x1Png();
    // IHDR width is big-endian u32 at offset 16
    png[16] = 0x00;
    png[17] = 0x00;
    png[18] = 0x40;
    png[19] = 0x01; // 16385
    return png;
}

void AppendU32LE(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

template <typename T>
std::size_t AppendAligned(std::vector<std::uint8_t>& bin, const std::vector<T>& data) {
    while (bin.size() % 4 != 0)
        bin.push_back(0);
    const std::size_t offset = bin.size();
    const std::size_t byteLen = data.size() * sizeof(T);
    bin.resize(offset + byteLen);
    if (byteLen > 0) {
        std::memcpy(bin.data() + offset, data.data(), byteLen);
    }
    return offset;
}

std::vector<std::uint8_t> PackGlb(const std::string& jsonIn,
                                  const std::vector<std::uint8_t>& binIn) {
    std::string json = jsonIn;
    while (json.size() % 4 != 0)
        json.push_back(' ');
    std::vector<std::uint8_t> bin = binIn;
    while (bin.size() % 4 != 0)
        bin.push_back(0);

    const std::uint32_t totalLen =
        static_cast<std::uint32_t>(12 + 8 + json.size() + (bin.empty() ? 0 : (8 + bin.size())));
    std::vector<std::uint8_t> glb;
    glb.reserve(totalLen);
    AppendU32LE(glb, 0x46546C67u); // "glTF"
    AppendU32LE(glb, 2u);
    AppendU32LE(glb, totalLen);
    AppendU32LE(glb, static_cast<std::uint32_t>(json.size()));
    AppendU32LE(glb, 0x4E4F534Au); // "JSON"
    glb.insert(glb.end(), json.begin(), json.end());
    if (!bin.empty()) {
        AppendU32LE(glb, static_cast<std::uint32_t>(bin.size()));
        AppendU32LE(glb, 0x004E4942u); // "BIN\0"
        glb.insert(glb.end(), bin.begin(), bin.end());
    }
    return glb;
}

bool HasWarningContaining(const std::vector<std::string>& warnings, std::string_view needle) {
    for (const auto& w : warnings) {
        if (w.find(needle) != std::string::npos)
            return true;
    }
    return false;
}

// Helper to build a simple triangle binary buffer: positions (3 vec3), normals (3 vec3), uvs (3 vec2), indices (3 u16)
struct SimpleTriBuffer final {
    std::vector<std::uint8_t> bin;
    std::size_t posOff = 0, posLen = 0;
    std::size_t normOff = 0, normLen = 0;
    std::size_t uvOff = 0, uvLen = 0;
    std::size_t idxOff = 0, idxLen = 0;
};

SimpleTriBuffer BuildSimpleTriBuffer(float zOffset = 0.0f) {
    SimpleTriBuffer b{};
    const std::vector<float> pos = {
        0.0f, 0.0f, zOffset, 1.0f, 0.0f, zOffset, 0.0f, 1.0f, zOffset,
    };
    const std::vector<float> nrm = {
        0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
    };
    const std::vector<float> uv = {
        0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
    };
    const std::vector<std::uint16_t> idx = {0, 1, 2};
    b.posOff = AppendAligned(b.bin, pos);
    b.posLen = pos.size() * sizeof(float);
    b.normOff = AppendAligned(b.bin, nrm);
    b.normLen = nrm.size() * sizeof(float);
    b.uvOff = AppendAligned(b.bin, uv);
    b.uvLen = uv.size() * sizeof(float);
    b.idxOff = AppendAligned(b.bin, idx);
    b.idxLen = idx.size() * sizeof(std::uint16_t);
    return b;
}

} // namespace

JET_TEST(
    "T01 Single-mesh GLB with linear parent chain and negative scale bakes transform and flips winding") {
    TempDir tmp;
    auto tri = BuildSimpleTriBuffer();
    const auto png = Make1x1Png();
    const std::size_t imgOff = AppendAligned(tri.bin, png);

    std::ostringstream js;
    js << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)"
       << R"("nodes":[{"name":"Root","translation":[10,0,0],"scale":[-2,1,1],"children":[1]},{"name":"Child","mesh":0}],)"
       << R"("meshes":[{"name":"Tri","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],)"
       << R"("materials":[{"name":"Brick","pbrMetallicRoughness":{"baseColorTexture":{"index":0},"metallicFactor":0.2,"roughnessFactor":0.8}}],)"
       << R"("textures":[{"source":0}],"images":[{"name":"BrickAlbedo","bufferView":4,"mimeType":"image/png"}],)"
       << R"("buffers":[{"byteLength":)" << tri.bin.size() << R"(}],)"
       << R"("bufferViews":[)"
       << R"({"buffer":0,"byteOffset":)" << tri.posOff << R"(,"byteLength":)" << tri.posLen
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.normOff << R"(,"byteLength":)" << tri.normLen
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.uvOff << R"(,"byteLength":)" << tri.uvLen << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.idxOff << R"(,"byteLength":)" << tri.idxLen
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << imgOff << R"(,"byteLength":)" << png.size() << R"(}],)"
       << R"("accessors":[)"
       << R"({"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
       << R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},)"
       << R"({"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},)"
       << R"({"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}]})";

    const fs::path glbPath = tmp.path / "Raw/Wall.glb";
    JET_CHECK(AC::WriteFileBytes(glbPath, PackGlb(js.str(), tri.bin)));

    AC::ImportOptions opts{};
    opts.sourcePath = glbPath;
    opts.destContentDir = "Content/Meshes";
    opts.projectRoot = tmp.path;
    AC::ImportReport report{};
    JET_CHECK(AC::ImportGltf(opts, report));

    JET_CHECK(report.primaryAssetPath == "Content/Meshes/Wall.jetmesh");
    JET_CHECK(!fs::exists(tmp.path / "Content/Meshes/Wall.jetmodel"));
    JET_CHECK(fs::exists(tmp.path / "Content/Meshes/Wall.jetmesh"));
    JET_CHECK(fs::exists(tmp.path / "Content/Meshes/M_Brick.jetmat"));
    JET_CHECK(fs::exists(tmp.path / "Content/Meshes/T_BrickAlbedo.jettex"));

    std::vector<std::uint8_t> meshBytes;
    JET_CHECK(AC::ReadFileBytes(tmp.path / "Content/Meshes/Wall.jetmesh", meshBytes));
    HAF::JetMeshData mesh{};
    JET_CHECK(HAF::DecodeJetMesh({meshBytes.data(), meshBytes.size()}, mesh));
    JET_CHECK(mesh.sourceMeshIndex == HAF::kSingleMeshBakedSourceIndex);
    JET_CHECK(mesh.vertices.size() == 3);
    JET_CHECK(mesh.indices.size() == 3);

    // Original (1,0,0) -> scale(-2,1,1) + translate(10,0,0) = (8,0,0)
    // Original (0,0,0) -> (10,0,0); Original (0,1,0) -> (10,1,0)
    JET_CHECK(std::fabs(mesh.vertices[0].position[0] - 10.0f) < 1e-4f);
    JET_CHECK(std::fabs(mesh.vertices[1].position[0] - 8.0f) < 1e-4f);
    JET_CHECK(std::fabs(mesh.vertices[2].position[1] - 1.0f) < 1e-4f);

    // Negative determinant flipped index winding: (0, 2, 1)
    JET_CHECK(mesh.indices[0] == 0 && mesh.indices[1] == 2 && mesh.indices[2] == 1);

    // Geometric face normal of flipped triangle matches baked normal (0, 0, +1)
    const auto& p0 = mesh.vertices[mesh.indices[0]].position;
    const auto& p1 = mesh.vertices[mesh.indices[1]].position;
    const auto& p2 = mesh.vertices[mesh.indices[2]].position;
    const float e1x = p1[0] - p0[0], e1y = p1[1] - p0[1];
    const float e2x = p2[0] - p0[0], e2y = p2[1] - p0[1];
    const float nz = e1x * e2y - e1y * e2x;
    JET_CHECK(nz > 0.0f);
    JET_CHECK(mesh.vertices[0].normal[2] > 0.99f);
}

JET_TEST(
    "T02 Multi-node GLB emits .jetmodel, .jetmesh with sourceMeshIndex, .jetmat, and sRGB/Linear .jettex") {
    TempDir tmp;
    auto tri = BuildSimpleTriBuffer();
    const auto png = Make1x1Png();
    const std::size_t img0Off = AppendAligned(tri.bin, png);
    const std::size_t img1Off = AppendAligned(tri.bin, png);
    const std::size_t img2Off = AppendAligned(tri.bin, png);

    std::ostringstream js;
    js << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)"
       << R"("nodes":[{"name":"Pivot","children":[1,2]},{"name":"Body","mesh":0,"translation":[0,1,0]},{"name":"Cap","mesh":1,"translation":[0,2,0]}],)"
       << R"("meshes":[)"
       << R"({"name":"BodyMesh","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]},)"
       << R"({"name":"CapMesh","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],)"
       << R"("materials":[{"name":"Metal","pbrMetallicRoughness":{"baseColorTexture":{"index":0},"metallicRoughnessTexture":{"index":1}},"normalTexture":{"index":2}}],)"
       << R"("textures":[{"source":0},{"source":1},{"source":2}],)"
       << R"("images":[{"name":"Albedo","bufferView":4,"mimeType":"image/png"},{"name":"RoughMetal","bufferView":5,"mimeType":"image/png"},{"name":"Normal","bufferView":6,"mimeType":"image/png"}],)"
       << R"("buffers":[{"byteLength":)" << tri.bin.size() << R"(}],)"
       << R"("bufferViews":[)"
       << R"({"buffer":0,"byteOffset":)" << tri.posOff << R"(,"byteLength":)" << tri.posLen
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.normOff << R"(,"byteLength":)" << tri.normLen
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.uvOff << R"(,"byteLength":)" << tri.uvLen << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.idxOff << R"(,"byteLength":)" << tri.idxLen
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << img0Off << R"(,"byteLength":)" << png.size() << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << img1Off << R"(,"byteLength":)" << png.size() << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << img2Off << R"(,"byteLength":)" << png.size() << R"(}],)"
       << R"("accessors":[)"
       << R"({"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
       << R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},)"
       << R"({"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},)"
       << R"({"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}]})";

    const fs::path glbPath = tmp.path / "Raw/Prop.glb";
    JET_CHECK(AC::WriteFileBytes(glbPath, PackGlb(js.str(), tri.bin)));

    AC::ImportOptions opts{};
    opts.sourcePath = glbPath;
    opts.destContentDir = "Content/Models";
    opts.projectRoot = tmp.path;
    opts.createSubfolders = true;
    AC::ImportReport report{};
    JET_CHECK(AC::ImportGltf(opts, report));

    JET_CHECK(report.primaryAssetPath == "Content/Models/Prop.jetmodel");
    JET_CHECK(fs::exists(tmp.path / "Content/Models/Prop.jetmodel"));
    JET_CHECK(fs::exists(tmp.path / "Content/Models/Meshes/Prop_BodyMesh.jetmesh"));
    JET_CHECK(fs::exists(tmp.path / "Content/Models/Meshes/Prop_CapMesh.jetmesh"));
    JET_CHECK(fs::exists(tmp.path / "Content/Models/Materials/M_Metal.jetmat"));
    JET_CHECK(fs::exists(tmp.path / "Content/Models/Textures/T_Albedo.jettex"));
    JET_CHECK(fs::exists(tmp.path / "Content/Models/Textures/T_RoughMetal.jettex"));
    JET_CHECK(fs::exists(tmp.path / "Content/Models/Textures/T_Normal.jettex"));

    // Verify sRGB vs Linear colorSpace
    auto checkTexCS = [&](const char* rel, HAF::JetTexColorSpace expected) {
        std::vector<std::uint8_t> bytes;
        JET_CHECK(AC::ReadFileBytes(tmp.path / rel, bytes));
        HAF::JetTexData tex{};
        JET_CHECK(HAF::DecodeJetTex({bytes.data(), bytes.size()}, tex));
        JET_CHECK(tex.colorSpace == expected);
    };
    checkTexCS("Content/Models/Textures/T_Albedo.jettex", HAF::JetTexColorSpace::Srgb);
    checkTexCS("Content/Models/Textures/T_RoughMetal.jettex", HAF::JetTexColorSpace::Linear);
    checkTexCS("Content/Models/Textures/T_Normal.jettex", HAF::JetTexColorSpace::Linear);

    // Verify sourceMeshIndex on multi-node meshes
    std::vector<std::uint8_t> m0Bytes, m1Bytes;
    JET_CHECK(AC::ReadFileBytes(tmp.path / "Content/Models/Meshes/Prop_BodyMesh.jetmesh", m0Bytes));
    JET_CHECK(AC::ReadFileBytes(tmp.path / "Content/Models/Meshes/Prop_CapMesh.jetmesh", m1Bytes));
    HAF::JetMeshData m0{}, m1{};
    JET_CHECK(HAF::DecodeJetMesh({m0Bytes.data(), m0Bytes.size()}, m0));
    JET_CHECK(HAF::DecodeJetMesh({m1Bytes.data(), m1Bytes.size()}, m1));
    JET_CHECK(m0.sourceMeshIndex == 0);
    JET_CHECK(m1.sourceMeshIndex == 1);

    // Verify .jetmodel parses cleanly and references both meshes
    std::string modelText;
    JET_CHECK(AC::ReadFileText(tmp.path / "Content/Models/Prop.jetmodel", modelText));
    AC::ParsedModelMeta meta{};
    JET_CHECK(AC::ParseJetModelMeta(modelText, meta));
    JET_CHECK(meta.assetId.IsValid());
    JET_CHECK(meta.name == "Prop");
    JET_CHECK(meta.meshPaths.size() == 2);
}

JET_TEST("T03 Standalone PNG and JPEG import and >16384px hard-reject") {
    TempDir tmp;
    const fs::path pngPath = tmp.path / "Raw/Brick.png";
    const fs::path jpgPath = tmp.path / "Raw/Wood.jpg";
    const fs::path hugePath = tmp.path / "Raw/Huge.png";
    JET_CHECK(AC::WriteFileBytes(pngPath, Make1x1Png()));
    JET_CHECK(AC::WriteFileBytes(jpgPath, Make1x1Jpeg()));
    JET_CHECK(AC::WriteFileBytes(hugePath, MakeOversizedPngHeader()));

    AC::ImportOptions opts{};
    opts.projectRoot = tmp.path;
    opts.destContentDir = "Content/Textures";

    opts.sourcePath = pngPath;
    AC::ImportReport rPng{};
    JET_CHECK(AC::ImportStandaloneImage(opts, rPng));
    JET_CHECK(rPng.primaryAssetPath == "Content/Textures/Brick.jettex");
    std::vector<std::uint8_t> bPng;
    JET_CHECK(AC::ReadFileBytes(tmp.path / rPng.primaryAssetPath, bPng));
    HAF::JetTexData tPng{};
    JET_CHECK(HAF::DecodeJetTex({bPng.data(), bPng.size()}, tPng));
    JET_CHECK(tPng.width == 1 && tPng.height == 1);
    JET_CHECK(tPng.sourceEncoding == HAF::JetTexSourceEncoding::Png);
    JET_CHECK(tPng.colorSpace == HAF::JetTexColorSpace::Srgb);

    opts.sourcePath = jpgPath;
    AC::ImportReport rJpg{};
    JET_CHECK(AC::ImportStandaloneImage(opts, rJpg));
    JET_CHECK(rJpg.primaryAssetPath == "Content/Textures/Wood.jettex");
    std::vector<std::uint8_t> bJpg;
    JET_CHECK(AC::ReadFileBytes(tmp.path / rJpg.primaryAssetPath, bJpg));
    HAF::JetTexData tJpg{};
    JET_CHECK(HAF::DecodeJetTex({bJpg.data(), bJpg.size()}, tJpg));
    JET_CHECK(tJpg.width == 1 && tJpg.height == 1);
    JET_CHECK(tJpg.sourceEncoding == HAF::JetTexSourceEncoding::Jpeg);

    // >16384px hard-reject
    opts.sourcePath = hugePath;
    AC::ImportReport rHuge{};
    JET_CHECK(!AC::ImportStandaloneImage(opts, rHuge));
}

JET_TEST(
    "T04 Missing normal/UV, MikkTSpace tangent synthesis, non-indexed, STRIP/FAN, default material, and KHR_materials_unlit") {
    TempDir tmp;

    // 4a: Non-indexed POSITION+UV0 (missing NORMAL & TANGENT) + material-less primitive -> MikkTSpace + M_<Stem>_Default.jetmat
    {
        std::vector<std::uint8_t> bin;
        const std::vector<float> pos = {0, 0, 0, 1, 0, 0, 0, 1, 0};
        const std::vector<float> uv = {0, 0, 1, 0, 0, 1};
        const std::size_t pOff = AppendAligned(bin, pos);
        const std::size_t uOff = AppendAligned(bin, uv);
        std::ostringstream js;
        js << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
           << R"("meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1}}]}],)"
           << R"("buffers":[{"byteLength":)" << bin.size() << R"(}],)"
           << R"("bufferViews":[{"buffer":0,"byteOffset":)" << pOff << R"(,"byteLength":)"
           << pos.size() * 4 << R"(},)"
           << R"({"buffer":0,"byteOffset":)" << uOff << R"(,"byteLength":)" << uv.size() * 4
           << R"(}],)"
           << R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
           << R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"}]})";
        const fs::path p = tmp.path / "Raw/NoNorm.glb";
        JET_CHECK(AC::WriteFileBytes(p, PackGlb(js.str(), bin)));

        AC::ImportOptions opts{p, "Content/Synth", tmp.path, false, false};
        AC::ImportReport rep{};
        JET_CHECK(AC::ImportGltf(opts, rep));
        JET_CHECK(fs::exists(tmp.path / "Content/Synth/M_NoNorm_Default.jetmat"));

        std::vector<std::uint8_t> mb;
        JET_CHECK(AC::ReadFileBytes(tmp.path / "Content/Synth/NoNorm.jetmesh", mb));
        HAF::JetMeshData mesh{};
        JET_CHECK(HAF::DecodeJetMesh({mb.data(), mb.size()}, mesh));
        JET_CHECK(mesh.indices.size() == 3 && mesh.indices[0] == 0 && mesh.indices[1] == 1 &&
                  mesh.indices[2] == 2);
        JET_CHECK(mesh.vertices[0].normal[2] > 0.99f);
        const auto& t = mesh.vertices[0].tangent;
        const float tLen = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        JET_CHECK(std::fabs(tLen - 1.0f) < 1e-3f);
        JET_CHECK(t[3] == 1.0f || t[3] == -1.0f);
    }

    // 4b: TRIANGLE_STRIP (mode=5) & TRIANGLE_FAN (mode=6) + KHR_materials_unlit + no UV0
    {
        std::vector<std::uint8_t> bin;
        const std::vector<float> pos = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0};
        const std::size_t pOff = AppendAligned(bin, pos);
        std::ostringstream js;
        js << R"({"asset":{"version":"2.0"},"extensionsUsed":["KHR_materials_unlit"],"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
           << R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"mode":5,"material":0}]}],)"
           << R"("materials":[{"name":"Glow","extensions":{"KHR_materials_unlit":{}}}],)"
           << R"("buffers":[{"byteLength":)" << bin.size() << R"(}],)"
           << R"("bufferViews":[{"buffer":0,"byteOffset":)" << pOff << R"(,"byteLength":)"
           << pos.size() * 4 << R"(}],)"
           << R"("accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}]})";
        const fs::path p = tmp.path / "Raw/Strip.glb";
        JET_CHECK(AC::WriteFileBytes(p, PackGlb(js.str(), bin)));

        AC::ImportOptions opts{p, "Content/Strip", tmp.path, false, false};
        AC::ImportReport rep{};
        JET_CHECK(AC::ImportGltf(opts, rep));

        std::vector<std::uint8_t> mb;
        JET_CHECK(AC::ReadFileBytes(tmp.path / "Content/Strip/Strip.jetmesh", mb));
        HAF::JetMeshData mesh{};
        JET_CHECK(HAF::DecodeJetMesh({mb.data(), mb.size()}, mesh));
        JET_CHECK(mesh.indices.size() == 6); // 2 triangles
        JET_CHECK(mesh.vertices[0].uv[0] == 0.0f && mesh.vertices[0].uv[1] == 0.0f);
        const auto& t = mesh.vertices[0].tangent;
        JET_CHECK(std::fabs(t[0] * t[0] + t[1] * t[1] + t[2] * t[2] - 1.0f) < 1e-3f);

        std::string matText;
        JET_CHECK(AC::ReadFileText(tmp.path / "Content/Strip/M_Glow.jetmat", matText));
        HAF::JetMaterialDesc mat{};
        JET_CHECK(AC::ParseJetMaterialToml(matText, mat));
        JET_CHECK(mat.masterMaterial == HAF::JetMasterMaterial::Unlit);
    }

    // 4c: TRIANGLE_FAN (mode=6)
    {
        std::vector<std::uint8_t> bin;
        const std::vector<float> pos = {0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0};
        const std::size_t pOff = AppendAligned(bin, pos);
        std::ostringstream js;
        js << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
           << R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"mode":6}]}],)"
           << R"("buffers":[{"byteLength":)" << bin.size() << R"(}],)"
           << R"("bufferViews":[{"buffer":0,"byteOffset":)" << pOff << R"(,"byteLength":)"
           << pos.size() * 4 << R"(}],)"
           << R"("accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}]})";
        const fs::path p = tmp.path / "Raw/Fan.glb";
        JET_CHECK(AC::WriteFileBytes(p, PackGlb(js.str(), bin)));

        AC::ImportOptions opts{p, "Content/Fan", tmp.path, false, false};
        AC::ImportReport rep{};
        JET_CHECK(AC::ImportGltf(opts, rep));

        std::vector<std::uint8_t> mb;
        JET_CHECK(AC::ReadFileBytes(tmp.path / "Content/Fan/Fan.jetmesh", mb));
        HAF::JetMeshData mesh{};
        JET_CHECK(HAF::DecodeJetMesh({mb.data(), mb.size()}, mesh));
        JET_CHECK(mesh.indices.size() == 6);
    }
}

JET_TEST(
    "T05 Collision guard rejects duplicate import without --overwrite and succeeds with --overwrite") {
    TempDir tmp;
    const fs::path pngPath = tmp.path / "Raw/Tile.png";
    JET_CHECK(AC::WriteFileBytes(pngPath, Make1x1Png()));

    AC::ImportOptions opts{pngPath, "Content/Tex", tmp.path, false, false};
    AC::ImportReport r1{};
    JET_CHECK(AC::ImportStandaloneImage(opts, r1));

    AC::ImportReport r2{};
    const auto failRes = AC::ImportStandaloneImage(opts, r2);
    JET_CHECK(!failRes);
    JET_CHECK(failRes.Code() == JetEngine::Core::RuntimeResultCode::InvalidArgument);

    opts.overwrite = true;
    AC::ImportReport r3{};
    JET_CHECK(AC::ImportStandaloneImage(opts, r3));
}

JET_TEST(
    "T06 Reimport preserves assetId, .jetmat edits, .jetmesh slot bindings, .jettex settings, and .jetmodel unless --update-model") {
    TempDir tmp;

    // 6a: .jettex reimport preserves assetId, colorSpace, generateMipmaps, wrapS
    {
        const fs::path srcPng = tmp.path / "Raw/Icon.png";
        JET_CHECK(AC::WriteFileBytes(srcPng, Make1x1Png()));
        AC::ImportOptions iOpts{srcPng, "Content/ReimpTex", tmp.path, false, false};
        AC::ImportReport iRep{};
        JET_CHECK(AC::ImportStandaloneImage(iOpts, iRep));

        std::vector<std::uint8_t> origBytes;
        JET_CHECK(AC::ReadFileBytes(tmp.path / iRep.primaryAssetPath, origBytes));
        HAF::JetTexData orig{};
        JET_CHECK(HAF::DecodeJetTex({origBytes.data(), origBytes.size()}, orig));

        // Customize .jettex settings
        orig.colorSpace = HAF::JetTexColorSpace::Linear;
        orig.generateMipmaps = false;
        orig.wrapS = HAF::JetTexWrapMode::ClampToEdge;
        std::vector<std::uint8_t> editedBytes;
        JET_CHECK(HAF::EncodeJetTex(orig, editedBytes));
        JET_CHECK(AC::WriteFileBytes(tmp.path / iRep.primaryAssetPath, editedBytes));

        // Update source PNG to 2x2
        JET_CHECK(AC::WriteFileBytes(srcPng, Make2x2Png()));

        AC::ReimportOptions rOpts{iRep.primaryAssetPath, tmp.path, {}, false};
        AC::ReimportReport rRep{};
        JET_CHECK(AC::ReimportAsset(rOpts, rRep));

        std::vector<std::uint8_t> afterBytes;
        JET_CHECK(AC::ReadFileBytes(tmp.path / iRep.primaryAssetPath, afterBytes));
        HAF::JetTexData after{};
        JET_CHECK(HAF::DecodeJetTex({afterBytes.data(), afterBytes.size()}, after));
        JET_CHECK(after.assetId == orig.assetId);
        JET_CHECK(after.width == 2 && after.height == 2);
        JET_CHECK(after.colorSpace == HAF::JetTexColorSpace::Linear);
        JET_CHECK(!after.generateMipmaps);
        JET_CHECK(after.wrapS == HAF::JetTexWrapMode::ClampToEdge);
    }

    // 6b: Multi-node .glb reimport (both individual .jetmesh via sourceMeshIndex and .jetmodel with/without --update-model)
    {
        auto triV1 = BuildSimpleTriBuffer(0.0f);
        std::ostringstream jsV1;
        jsV1
            << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0,1]}],)"
            << R"("nodes":[{"name":"A","mesh":0},{"name":"B","mesh":1}],)"
            << R"("meshes":[)"
            << R"({"name":"MeshA","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]},)"
            << R"({"name":"MeshB","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],)"
            << R"("materials":[{"name":"BaseMat","pbrMetallicRoughness":{"metallicFactor":0.5,"roughnessFactor":0.5}}],)"
            << R"("buffers":[{"byteLength":)" << triV1.bin.size() << R"(}],)"
            << R"("bufferViews":[)"
            << R"({"buffer":0,"byteOffset":)" << triV1.posOff << R"(,"byteLength":)" << triV1.posLen
            << R"(},)"
            << R"({"buffer":0,"byteOffset":)" << triV1.normOff << R"(,"byteLength":)"
            << triV1.normLen << R"(},)"
            << R"({"buffer":0,"byteOffset":)" << triV1.uvOff << R"(,"byteLength":)" << triV1.uvLen
            << R"(},)"
            << R"({"buffer":0,"byteOffset":)" << triV1.idxOff << R"(,"byteLength":)" << triV1.idxLen
            << R"(}],)"
            << R"("accessors":[)"
            << R"({"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
            << R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},)"
            << R"({"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},)"
            << R"({"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}]})";

        const fs::path glbPath = tmp.path / "Raw/Assembly.glb";
        JET_CHECK(AC::WriteFileBytes(glbPath, PackGlb(jsV1.str(), triV1.bin)));

        AC::ImportOptions iOpts{glbPath, "Content/Asm", tmp.path, false, false};
        AC::ImportReport iRep{};
        JET_CHECK(AC::ImportGltf(iOpts, iRep));

        // Capture original IDs
        std::vector<std::uint8_t> meshABytes;
        JET_CHECK(AC::ReadFileBytes(tmp.path / "Content/Asm/Assembly_MeshA.jetmesh", meshABytes));
        HAF::JetMeshData meshAOrig{};
        JET_CHECK(HAF::DecodeJetMesh({meshABytes.data(), meshABytes.size()}, meshAOrig));

        std::string modelOrigText;
        JET_CHECK(AC::ReadFileText(tmp.path / "Content/Asm/Assembly.jetmodel", modelOrigText));
        AC::ParsedModelMeta modelOrigMeta{};
        JET_CHECK(AC::ParseJetModelMeta(modelOrigText, modelOrigMeta));

        // Edit M_BaseMat.jetmat (change metallicFactor to 0.9)
        std::string matText;
        JET_CHECK(AC::ReadFileText(tmp.path / "Content/Asm/M_BaseMat.jetmat", matText));
        HAF::JetMaterialDesc matDesc{};
        JET_CHECK(AC::ParseJetMaterialToml(matText, matDesc));
        matDesc.parameters.metallicFactor = 0.9f;
        std::string editedMatToml;
        JET_CHECK(HAF::SerializeJetMaterialToml(matDesc, editedMatToml));
        JET_CHECK(AC::WriteFileText(tmp.path / "Content/Asm/M_BaseMat.jetmat", editedMatToml));

        // Update GLB: move vertices to z=5.0, add a second primitive with new material "AccentMat" on MeshA, and add a 3rd node
        auto triV2 = BuildSimpleTriBuffer(5.0f);
        std::ostringstream jsV2;
        jsV2
            << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0,1,2]}],)"
            << R"("nodes":[{"name":"A","mesh":0},{"name":"B","mesh":1},{"name":"C","mesh":1,"translation":[2,0,0]}],)"
            << R"("meshes":[)"
            << R"({"name":"MeshA","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0},{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":1}]},)"
            << R"({"name":"MeshB","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],)"
            << R"("materials":[{"name":"BaseMat","pbrMetallicRoughness":{"metallicFactor":0.1}},{"name":"AccentMat","pbrMetallicRoughness":{"metallicFactor":0.8}}],)"
            << R"("buffers":[{"byteLength":)" << triV2.bin.size() << R"(}],)"
            << R"("bufferViews":[)"
            << R"({"buffer":0,"byteOffset":)" << triV2.posOff << R"(,"byteLength":)" << triV2.posLen
            << R"(},)"
            << R"({"buffer":0,"byteOffset":)" << triV2.normOff << R"(,"byteLength":)"
            << triV2.normLen << R"(},)"
            << R"({"buffer":0,"byteOffset":)" << triV2.uvOff << R"(,"byteLength":)" << triV2.uvLen
            << R"(},)"
            << R"({"buffer":0,"byteOffset":)" << triV2.idxOff << R"(,"byteLength":)" << triV2.idxLen
            << R"(}],)"
            << R"("accessors":[)"
            << R"({"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,5],"max":[1,1,5]},)"
            << R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},)"
            << R"({"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},)"
            << R"({"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}]})";
        JET_CHECK(AC::WriteFileBytes(glbPath, PackGlb(jsV2.str(), triV2.bin)));

        // Reimport individual multi-node .jetmesh via sourceMeshIndex
        AC::ReimportOptions rMeshOpts{"Content/Asm/Assembly_MeshA.jetmesh", tmp.path, {}, false};
        AC::ReimportReport rMeshRep{};
        JET_CHECK(AC::ReimportAsset(rMeshOpts, rMeshRep));

        std::vector<std::uint8_t> meshAAfterBytes;
        JET_CHECK(
            AC::ReadFileBytes(tmp.path / "Content/Asm/Assembly_MeshA.jetmesh", meshAAfterBytes));
        HAF::JetMeshData meshAAfter{};
        JET_CHECK(HAF::DecodeJetMesh({meshAAfterBytes.data(), meshAAfterBytes.size()}, meshAAfter));
        JET_CHECK(meshAAfter.assetId == meshAOrig.assetId);
        JET_CHECK(meshAAfter.sourceMeshIndex == 0);
        JET_CHECK(std::fabs(meshAAfter.vertices[0].position[2] - 5.0f) < 1e-4f);
        JET_CHECK(meshAAfter.slots.size() == 2); // AccentMat + BaseMat
        JET_CHECK(fs::exists(tmp.path / "Content/Asm/M_AccentMat.jetmat"));

        // Verify edited M_BaseMat.jetmat was preserved untouched
        std::string matAfterText;
        JET_CHECK(AC::ReadFileText(tmp.path / "Content/Asm/M_BaseMat.jetmat", matAfterText));
        HAF::JetMaterialDesc matAfter{};
        JET_CHECK(AC::ParseJetMaterialToml(matAfterText, matAfter));
        JET_CHECK(std::fabs(matAfter.parameters.metallicFactor - 0.9f) < 1e-4f);

        // Reimport .jetmodel WITHOUT --update-model: .jetmodel text stays untouched
        AC::ReimportOptions rModelNoUpdate{"Content/Asm/Assembly.jetmodel", tmp.path, {}, false};
        AC::ReimportReport rModelRep1{};
        JET_CHECK(AC::ReimportAsset(rModelNoUpdate, rModelRep1));
        std::string modelAfterNoUpdate;
        JET_CHECK(AC::ReadFileText(tmp.path / "Content/Asm/Assembly.jetmodel", modelAfterNoUpdate));
        JET_CHECK(modelAfterNoUpdate == modelOrigText);

        // Reimport .jetmodel WITH --update-model: regenerates with 3rd node "C" (normalized to key 'c') and preserves assetId
        AC::ReimportOptions rModelUpdate{"Content/Asm/Assembly.jetmodel", tmp.path, {}, true};
        AC::ReimportReport rModelRep2{};
        JET_CHECK(AC::ReimportAsset(rModelUpdate, rModelRep2));
        std::string modelAfterUpdate;
        JET_CHECK(AC::ReadFileText(tmp.path / "Content/Asm/Assembly.jetmodel", modelAfterUpdate));
        JET_CHECK(modelAfterUpdate.find("key = 'c'") != std::string::npos);
        AC::ParsedModelMeta modelAfterMeta{};
        JET_CHECK(AC::ParseJetModelMeta(modelAfterUpdate, modelAfterMeta));
        JET_CHECK(modelAfterMeta.assetId == modelOrigMeta.assetId);
    }
}

JET_TEST("T07 Warn and ignore unsupported optional features; reject empty points-only mesh") {
    TempDir tmp;
    auto tri = BuildSimpleTriBuffer();
    // Append COLOR_0 (3 vec4) and TEXCOORD_1 (3 vec2) and morph target delta (3 vec3)
    const std::vector<float> col(12, 1.0f);
    const std::vector<float> uv1(6, 0.5f);
    const std::vector<float> delta(9, 0.0f);
    const std::size_t colOff = AppendAligned(tri.bin, col);
    const std::size_t uv1Off = AppendAligned(tri.bin, uv1);
    const std::size_t delOff = AppendAligned(tri.bin, delta);

    std::ostringstream js;
    js << R"({"asset":{"version":"2.0"},"extensionsUsed":["KHR_lights_punctual"],"scene":0,"scenes":[{"nodes":[0,1]}],)"
       << R"("nodes":[{"mesh":0},{"camera":0}],)"
       << R"("cameras":[{"type":"perspective","perspective":{"yfov":0.7,"znear":0.1}}],)"
       << R"("skins":[{"joints":[0]}],)"
       << R"("animations":[{"channels":[],"samplers":[]}],)"
       << R"("meshes":[{"primitives":[)"
       << R"({"attributes":{"POSITION":0},"mode":0,"targets":[{"POSITION":6}]},)"
       << R"({"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2,"TEXCOORD_1":5,"COLOR_0":4},"indices":3,"targets":[{"POSITION":6}]}]}],)"
       << R"("buffers":[{"byteLength":)" << tri.bin.size() << R"(}],)"
       << R"("bufferViews":[)"
       << R"({"buffer":0,"byteOffset":)" << tri.posOff << R"(,"byteLength":)" << tri.posLen
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.normOff << R"(,"byteLength":)" << tri.normLen
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.uvOff << R"(,"byteLength":)" << tri.uvLen << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.idxOff << R"(,"byteLength":)" << tri.idxLen
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << colOff << R"(,"byteLength":)" << col.size() * 4
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << uv1Off << R"(,"byteLength":)" << uv1.size() * 4
       << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << delOff << R"(,"byteLength":)" << delta.size() * 4
       << R"(}],)"
       << R"("accessors":[)"
       << R"({"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
       << R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},)"
       << R"({"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},)"
       << R"({"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"},)"
       << R"({"bufferView":4,"componentType":5126,"count":3,"type":"VEC4"},)"
       << R"({"bufferView":5,"componentType":5126,"count":3,"type":"VEC2"},)"
       << R"({"bufferView":6,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[0,0,0]}]})";

    const fs::path glbPath = tmp.path / "Raw/WarnAll.glb";
    JET_CHECK(AC::WriteFileBytes(glbPath, PackGlb(js.str(), tri.bin)));
    AC::ImportOptions opts{glbPath, "Content/Warn", tmp.path, false, false};
    AC::ImportReport rep{};
    JET_CHECK(AC::ImportGltf(opts, rep));
    JET_CHECK(HasWarningContaining(rep.warnings, "skins"));
    JET_CHECK(HasWarningContaining(rep.warnings, "animations"));
    JET_CHECK(HasWarningContaining(rep.warnings, "cameras"));
    JET_CHECK(HasWarningContaining(rep.warnings, "KHR_lights_punctual"));
    JET_CHECK(HasWarningContaining(rep.warnings, "morph targets"));
    JET_CHECK(HasWarningContaining(rep.warnings, "POINTS/LINES"));
    JET_CHECK(HasWarningContaining(rep.warnings, "TEXCOORD_1"));
    JET_CHECK(HasWarningContaining(rep.warnings, "COLOR_0"));

    // Mesh with ONLY POINTS primitive -> hard error
    std::ostringstream jsPts;
    jsPts
        << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
        << R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"mode":0}]}],)"
        << R"("buffers":[{"byteLength":)" << tri.posLen << R"(}],)"
        << R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":)" << tri.posLen << R"(}],)"
        << R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}]})";
    const fs::path ptsPath = tmp.path / "Raw/PointsOnly.glb";
    JET_CHECK(AC::WriteFileBytes(
        ptsPath,
        PackGlb(jsPts.str(),
                std::vector<std::uint8_t>(
                    tri.bin.begin(), tri.bin.begin() + static_cast<std::ptrdiff_t>(tri.posLen)))));
    AC::ImportOptions optsPts{ptsPath, "Content/Pts", tmp.path, false, false};
    AC::ImportReport repPts{};
    JET_CHECK(!AC::ImportGltf(optsPts, repPts));
}

JET_TEST(
    "T08 Hard-reject Draco/BasisU/Meshopt, path traversal & remote URIs, >32 slots, >63 nodes, >64 direct deps") {
    TempDir tmp;
    auto tri = BuildSimpleTriBuffer();

    // 8a: Unsupported extensions
    for (const char* ext :
         {"KHR_draco_mesh_compression", "KHR_texture_basisu", "EXT_meshopt_compression"}) {
        std::ostringstream js;
        js << R"({"asset":{"version":"2.0"},"extensionsUsed":[")" << ext
           << R"("],"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
           << R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],)"
           << R"("buffers":[{"byteLength":)" << tri.bin.size() << R"(}],)"
           << R"("bufferViews":[{"buffer":0,"byteOffset":)" << tri.posOff << R"(,"byteLength":)"
           << tri.posLen << R"(},)"
           << R"({"buffer":0,"byteOffset":)" << tri.idxOff << R"(,"byteLength":)" << tri.idxLen
           << R"(}],)"
           << R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
           << R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}]})";
        const fs::path p = tmp.path / (std::string("Raw/Ext_") + ext + ".glb");
        JET_CHECK(AC::WriteFileBytes(p, PackGlb(js.str(), tri.bin)));
        AC::ImportOptions opts{p, "Content/Ext", tmp.path, false, true};
        AC::ImportReport rep{};
        const auto res = AC::ImportGltf(opts, rep);
        JET_CHECK(!res);
        JET_CHECK(res.Code() == JetEngine::Core::RuntimeResultCode::Unsupported);
    }

    // 8b: External URI with '..' traversal and remote https:// URL
    for (const char* badUri : {"../secret.bin", "https://example.com/model.bin"}) {
        std::ostringstream js;
        js << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
           << R"("meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],)"
           << R"("buffers":[{"uri":")" << badUri << R"(","byteLength":36}],)"
           << R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],)"
           << R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}]})";
        const fs::path p = tmp.path / "Raw/BadUri.gltf";
        JET_CHECK(AC::WriteFileText(p, js.str()));
        AC::ImportOptions opts{p, "Content/Uri", tmp.path, false, true};
        AC::ImportReport rep{};
        JET_CHECK(!AC::ImportGltf(opts, rep));
    }

    // 8c: >32 material slots per .jetmesh (33 materials)
    {
        std::ostringstream js;
        js << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"meshes":[{"primitives":[)";
        for (int i = 0; i < 33; ++i) {
            if (i)
                js << ",";
            js << R"({"attributes":{"POSITION":0},"indices":1,"material":)" << i << "}";
        }
        js << R"(]}],"materials":[)";
        for (int i = 0; i < 33; ++i) {
            if (i)
                js << ",";
            js << R"({"name":"Mat)" << i << R"("})";
        }
        js << R"(],"buffers":[{"byteLength":)" << tri.bin.size() << R"(}],)"
           << R"("bufferViews":[{"buffer":0,"byteOffset":)" << tri.posOff << R"(,"byteLength":)"
           << tri.posLen << R"(},)"
           << R"({"buffer":0,"byteOffset":)" << tri.idxOff << R"(,"byteLength":)" << tri.idxLen
           << R"(}],)"
           << R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
           << R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}]})";
        const fs::path p = tmp.path / "Raw/TooManySlots.glb";
        JET_CHECK(AC::WriteFileBytes(p, PackGlb(js.str(), tri.bin)));
        AC::ImportOptions opts{p, "Content/Slots", tmp.path, false, true};
        AC::ImportReport rep{};
        JET_CHECK(!AC::ImportGltf(opts, rep));
    }

    // 8d: >63 nodes per .jetmodel (64 mesh nodes)
    {
        std::ostringstream js;
        js << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[)";
        for (int i = 0; i < 64; ++i) {
            if (i)
                js << ",";
            js << i;
        }
        js << R"(]}],"nodes":[)";
        for (int i = 0; i < 64; ++i) {
            if (i)
                js << ",";
            js << R"({"name":"N)" << i << R"(","mesh":0})";
        }
        js << R"(],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],)"
           << R"("buffers":[{"byteLength":)" << tri.bin.size() << R"(}],)"
           << R"("bufferViews":[{"buffer":0,"byteOffset":)" << tri.posOff << R"(,"byteLength":)"
           << tri.posLen << R"(},)"
           << R"({"buffer":0,"byteOffset":)" << tri.idxOff << R"(,"byteLength":)" << tri.idxLen
           << R"(}],)"
           << R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
           << R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}]})";
        const fs::path p = tmp.path / "Raw/TooManyNodes.glb";
        JET_CHECK(AC::WriteFileBytes(p, PackGlb(js.str(), tri.bin)));
        AC::ImportOptions opts{p, "Content/Nodes", tmp.path, false, true};
        AC::ImportReport rep{};
        JET_CHECK(!AC::ImportGltf(opts, rep));
    }

    // 8e: >64 unique direct dependencies per .jetmodel (3 meshes * 22 unique materials = 69 direct deps)
    {
        std::ostringstream js;
        js << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0,1,2]}],)"
           << R"("nodes":[{"name":"N0","mesh":0},{"name":"N1","mesh":1},{"name":"N2","mesh":2}],)"
           << R"("meshes":[)";
        for (int m = 0; m < 3; ++m) {
            if (m)
                js << ",";
            js << R"({"name":"M)" << m << R"(","primitives":[)";
            for (int k = 0; k < 22; ++k) {
                if (k)
                    js << ",";
                js << R"({"attributes":{"POSITION":0},"indices":1,"material":)" << (m * 22 + k)
                   << "}";
            }
            js << "]}";
        }
        js << R"(],"materials":[)";
        for (int i = 0; i < 66; ++i) {
            if (i)
                js << ",";
            js << R"({"name":"DMat)" << i << R"("})";
        }
        js << R"(],"buffers":[{"byteLength":)" << tri.bin.size() << R"(}],)"
           << R"("bufferViews":[{"buffer":0,"byteOffset":)" << tri.posOff << R"(,"byteLength":)"
           << tri.posLen << R"(},)"
           << R"({"buffer":0,"byteOffset":)" << tri.idxOff << R"(,"byteLength":)" << tri.idxLen
           << R"(}],)"
           << R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
           << R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}]})";
        const fs::path p = tmp.path / "Raw/TooManyDeps.glb";
        JET_CHECK(AC::WriteFileBytes(p, PackGlb(js.str(), tri.bin)));
        AC::ImportOptions opts{p, "Content/Deps", tmp.path, false, true};
        AC::ImportReport rep{};
        JET_CHECK(!AC::ImportGltf(opts, rep));
    }
}

// ============================================================================
// 9. Slice 3: MipmapGen (sRGB-aware vs Linear, generateMipmaps=0/1)
// ============================================================================
JET_TEST(
    "AssetCooker MipmapGen produces sRGB-aware box filter chain and respects generateMipmaps flag") {
    // 2x2 checkerboard: two black (0,0,0,255) and two white (255,255,255,255).
    // In linear space, average is 0.5 -> linear byte ~128.
    // In sRGB space, linear average is 0.5 -> sRGB byte ~188 (significantly brighter than 128!).
    const std::vector<std::uint8_t> checker = {0,   0,   0,   255, 255, 255, 255, 255,
                                               255, 255, 255, 255, 0,   0,   0,   255};

    std::vector<AC::MipLevel> srgbMips;
    JET_CHECK(AC::GenerateMipmapChain(checker, 2, 2, HAF::JetTexColorSpace::Srgb, true, srgbMips));
    JET_CHECK(srgbMips.size() == 2);
    JET_CHECK(srgbMips[0].width == 2 && srgbMips[0].height == 2);
    JET_CHECK(srgbMips[1].width == 1 && srgbMips[1].height == 1);
    // sRGB(0.5) ~= 0.7353 * 255 ~= 188
    JET_CHECK(srgbMips[1].rgba8[0] >= 185 && srgbMips[1].rgba8[0] <= 190);
    JET_CHECK(srgbMips[1].rgba8[3] == 255);

    std::vector<AC::MipLevel> linearMips;
    JET_CHECK(
        AC::GenerateMipmapChain(checker, 2, 2, HAF::JetTexColorSpace::Linear, true, linearMips));
    JET_CHECK(linearMips.size() == 2);
    JET_CHECK(linearMips[1].rgba8[0] >= 127 && linearMips[1].rgba8[0] <= 128);
    JET_CHECK(srgbMips[1].rgba8[0] > linearMips[1].rgba8[0] + 50);

    std::vector<AC::MipLevel> noMips;
    JET_CHECK(AC::GenerateMipmapChain(checker, 2, 2, HAF::JetTexColorSpace::Srgb, false, noMips));
    JET_CHECK(noMips.size() == 1);
    JET_CHECK(noMips[0].width == 2 && noMips[0].height == 2);
}

// ============================================================================
// 10. Slice 3: cook-content auto-discovery, 48B->32B JETCOOK3, PBR->Unlit, raw ignore
// ============================================================================
JET_TEST(
    "AssetCooker cook-content auto-discovers Content/, emits 48B JETCOOK3 and Material v2 with DEPS, ignores raw files") {
    TempDir tmp;
    const fs::path matRoot = tmp.path / "CompiledMats";
    const fs::path outDir = tmp.path / "TechnicalOut";

    // Stub compiled .filamat files (no materials-manifest.json required when absent)
    JET_CHECK(AC::WriteFileBytes(matRoot / "UnlitColor.filamat", {'F', 'I', 'L', 'A', 1, 2, 3, 4}));
    JET_CHECK(
        AC::WriteFileBytes(matRoot / "UnlitTextured.filamat", {'F', 'I', 'L', 'A', 5, 6, 7, 8}));
    JET_CHECK(
        AC::WriteFileBytes(matRoot / "StandardPbr.filamat", {'F', 'I', 'L', 'A', 9, 10, 11, 12}));
    JET_CHECK(AC::WriteFileBytes(matRoot / "StandardPbrMasked.filamat",
                                 {'F', 'I', 'L', 'A', 13, 14, 15, 16}));
    JET_CHECK(AC::WriteFileBytes(matRoot / "StandardPbrTransparent.filamat",
                                 {'F', 'I', 'L', 'A', 17, 18, 19, 20}));

    // 1. Three .jettex assets: PNG 2x2 sRGB with mipmaps=true (baseColor), JPEG 1x1 sRGB, RGBA8 2x2 Linear with mipmaps=false (normal)
    const std::vector<std::uint8_t> png2x2 = Make2x2Png();
    HAF::JetTexData texBase{};
    texBase.assetId = AC::GenerateAssetId();
    texBase.width = 2;
    texBase.height = 2;
    texBase.colorSpace = HAF::JetTexColorSpace::Srgb;
    texBase.generateMipmaps = true;
    texBase.sourceEncoding = HAF::JetTexSourceEncoding::Png;
    texBase.payload = png2x2;
    std::vector<std::uint8_t> texBaseBytes;
    JET_CHECK(HAF::EncodeJetTex(texBase, texBaseBytes));
    JET_CHECK(AC::WriteFileBytes(tmp.path / "Content/Textures/T_Base.jettex", texBaseBytes));

    HAF::JetTexData texJpg{};
    texJpg.assetId = AC::GenerateAssetId();
    texJpg.width = 1;
    texJpg.height = 1;
    texJpg.colorSpace = HAF::JetTexColorSpace::Srgb;
    texJpg.generateMipmaps = true;
    texJpg.sourceEncoding = HAF::JetTexSourceEncoding::Jpeg;
    texJpg.payload = Make1x1Jpeg();
    std::vector<std::uint8_t> texJpgBytes;
    JET_CHECK(HAF::EncodeJetTex(texJpg, texJpgBytes));
    JET_CHECK(AC::WriteFileBytes(tmp.path / "Content/Textures/T_Jpg.jettex", texJpgBytes));

    HAF::JetTexData texNormal{};
    texNormal.assetId = AC::GenerateAssetId();
    texNormal.width = 2;
    texNormal.height = 2;
    texNormal.colorSpace = HAF::JetTexColorSpace::Linear;
    texNormal.generateMipmaps = false;
    texNormal.sourceEncoding = HAF::JetTexSourceEncoding::Rgba8;
    texNormal.payload.assign(2 * 2 * 4, 128);
    std::vector<std::uint8_t> texNormalBytes;
    JET_CHECK(HAF::EncodeJetTex(texNormal, texNormalBytes));
    JET_CHECK(AC::WriteFileBytes(tmp.path / "Content/Textures/T_Normal.jettex", texNormalBytes));

    // 2. Two .jetmat assets: textured (with baseColorMap + normalMap; M7 must pack ONLY baseColorMap) and untextured (UnlitColor)
    HAF::JetMaterialDesc matTex{};
    matTex.assetId = AC::GenerateAssetId();
    matTex.masterMaterial = HAF::JetMasterMaterial::StandardPbr;
    matTex.textures.baseColorMap = "Content/Textures/T_Base.jettex";
    matTex.textures.normalMap = "Content/Textures/T_Normal.jettex";
    std::string matTexToml;
    JET_CHECK(HAF::SerializeJetMaterialToml(matTex, matTexToml));
    JET_CHECK(AC::WriteFileText(tmp.path / "Content/Materials/M_Textured.jetmat", matTexToml));

    HAF::JetMaterialDesc matCol{};
    matCol.assetId = AC::GenerateAssetId();
    matCol.masterMaterial = HAF::JetMasterMaterial::Unlit;
    std::string matColToml;
    JET_CHECK(HAF::SerializeJetMaterialToml(matCol, matColToml));
    JET_CHECK(AC::WriteFileText(tmp.path / "Content/Materials/M_Color.jetmat", matColToml));

    // 3. One .jetmesh asset (48B vertices, 2 slots, 2 sections)
    HAF::JetMeshData mesh{};
    mesh.assetId = AC::GenerateAssetId();
    mesh.boundsMin = {0.0f, 0.0f, 0.0f};
    mesh.boundsMax = {1.0f, 1.0f, 0.0f};
    mesh.indexStride = 2;
    mesh.slots = {
        {"body", "Content/Materials/M_Textured.jetmat"},
        {"trim", "Content/Materials/M_Color.jetmat"},
    };
    mesh.sections = {
        {0, 3, 0, 0},
        {3, 3, 1, 0},
    };
    mesh.vertices = {
        {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.75f}},
        {{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
        {{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
    };
    mesh.indices = {0, 1, 2, 0, 2, 1};
    std::vector<std::uint8_t> meshBytes;
    JET_CHECK(HAF::EncodeJetMesh(mesh, meshBytes));
    JET_CHECK(AC::WriteFileBytes(tmp.path / "Content/Meshes/Prop.jetmesh", meshBytes));

    // 4. Stray raw files and authoring documents under Content/ that cook-content MUST ignore
    JET_CHECK(AC::WriteFileBytes(tmp.path / "Content/Raw/Ignored.png", png2x2));
    JET_CHECK(AC::WriteFileBytes(tmp.path / "Content/Raw/Ignored.glb", {'g', 'l', 'T', 'F'}));
    JET_CHECK(
        AC::WriteFileText(tmp.path / "Content/Levels/Ignored.jetlevel", "format='jetlevel'\n"));

    AC::CookContentOptions opts{};
    opts.projectRoot = tmp.path;
    opts.platform = "Windows";
    opts.materialRoot = matRoot;
    opts.outputDir = outDir;

    AC::CookContentReport report{};
    JET_CHECK(AC::CookProjectContent(opts, report));
    JET_CHECK(report.cookedTextures == 3);
    JET_CHECK(report.cookedMaterials == 2);
    JET_CHECK(report.cookedMeshes == 1);
    JET_CHECK(fs::exists(report.manifestPath));
    JET_CHECK(fs::exists(outDir / "Materials/UnlitColor.filamat"));
    JET_CHECK(fs::exists(outDir / "Materials/StandardPbr.filamat"));

    // Verify cooked base texture has 2 mip levels (2x2, 1x1) and sRGB=1
    std::vector<std::uint8_t> cookedBaseTex;
    JET_CHECK(AC::ReadFileBytes(outDir / ("Textures/" + A::ToString(texBase.assetId) + ".jec"),
                                cookedBaseTex));
    JET_CHECK(cookedBaseTex.size() >= 96 + 32 * 3);
    JET_CHECK(std::memcmp(cookedBaseTex.data(), "JETCOOK1", 8) == 0);
    // Chunk count at header offset 80 should be 3 (1 info + 2 mips)
    std::uint32_t baseChunkCount = 0;
    std::memcpy(&baseChunkCount, cookedBaseTex.data() + 80, 4);
    JET_CHECK(baseChunkCount == 3);

    // Verify cooked normal texture has 1 mip level (chunkCount = 2) and colorSpace = 0
    std::vector<std::uint8_t> cookedNormalTex;
    JET_CHECK(AC::ReadFileBytes(outDir / ("Textures/" + A::ToString(texNormal.assetId) + ".jec"),
                                cookedNormalTex));
    std::uint32_t normalChunkCount = 0;
    std::memcpy(&normalChunkCount, cookedNormalTex.data() + 80, 4);
    JET_CHECK(normalChunkCount == 2);

    // Verify cooked mesh is JETCOOK3 with 48B vertex stride and tangent4 + UV preserved
    std::vector<std::uint8_t> cookedMeshBytes;
    JET_CHECK(AC::ReadFileBytes(outDir / ("Meshes/" + A::ToString(mesh.assetId) + ".jec"),
                                cookedMeshBytes));
    JET_CHECK(std::memcmp(cookedMeshBytes.data(), "JETCOOK3", 8) == 0);
    std::uint32_t vStride = 0;
    std::uint64_t vOffset = 0;
    std::memcpy(&vOffset, cookedMeshBytes.data() + 96 + 8, 8);
    std::memcpy(&vStride, cookedMeshBytes.data() + 96 + 24, 4);
    JET_CHECK(vStride == 48);
    float tx = 0.0f, tw = 0.0f, u0 = 0.0f, v0 = 0.0f;
    std::memcpy(&tx, cookedMeshBytes.data() + vOffset + 24, 4);
    std::memcpy(&tw, cookedMeshBytes.data() + vOffset + 36, 4);
    std::memcpy(&u0, cookedMeshBytes.data() + vOffset + 40, 4);
    std::memcpy(&v0, cookedMeshBytes.data() + vOffset + 44, 4);
    JET_CHECK(std::fabs(tx - 1.0f) < 1e-6f && std::fabs(tw - 1.0f) < 1e-6f);
    JET_CHECK(std::fabs(u0 - 0.25f) < 1e-6f && std::fabs(v0 - 0.75f) < 1e-6f);

    // Verify cooked material is Material v2 ("JMAT" v2 + DEPS chunk)
    std::vector<std::uint8_t> cookedMatBytes;
    JET_CHECK(AC::ReadFileBytes(outDir / ("Materials/" + A::ToString(matTex.assetId) + ".jec"),
                                cookedMatBytes));
    A::CookedPayloadDesc matDescExpected{};
    matDescExpected.id = matTex.assetId;
    std::copy_n(cookedMatBytes.data() + 32, 32, matDescExpected.key.bytes.begin());
    matDescExpected.digest = A::ComputeSha256({cookedMatBytes.data(), cookedMatBytes.size()});
    matDescExpected.kind = A::AssetKind::Material;
    matDescExpected.byteSize = cookedMatBytes.size();
    A::CookedPayloadView matView{};
    JET_CHECK(A::ValidateCookedPayload({cookedMatBytes.data(), cookedMatBytes.size()},
                                       matDescExpected, {}, matView));
    A::CookedMaterialDesc decodedMat{};
    JET_CHECK(A::DecodeCookedMaterial(matView, decodedMat));
    JET_CHECK(decodedMat.version == 2);
    JET_CHECK(decodedMat.templateKind == A::MaterialTemplateKind::StandardPbrOpaque);
    JET_CHECK(decodedMat.textureMask == ((1u << 0) | (1u << 2)));
    JET_CHECK(decodedMat.textures[0] == texBase.assetId);
    JET_CHECK(decodedMat.textures[2] == texNormal.assetId);

    // Verify manifest.json: M_Textured depends on BOTH texBase AND texNormal
    std::string manifestText;
    JET_CHECK(AC::ReadFileText(report.manifestPath, manifestText));
    const std::string matTexIdStr = A::ToString(matTex.assetId);
    const std::string texBaseIdStr = A::ToString(texBase.assetId);
    const std::string texNormalIdStr = A::ToString(texNormal.assetId);
    const std::size_t matPos = manifestText.find("\"Id\":\"" + matTexIdStr + "\"");
    JET_CHECK(matPos != std::string::npos);
    const std::size_t depsStart = manifestText.find("\"Dependencies\":[", matPos);
    const std::size_t depsEnd = manifestText.find("]", depsStart);
    const std::string depsSlice = manifestText.substr(depsStart, depsEnd - depsStart);
    JET_CHECK(depsSlice.find(texBaseIdStr) != std::string::npos);
    JET_CHECK(depsSlice.find(texNormalIdStr) != std::string::npos);

    // Invalid .jetmat range must fail cook-content
    JET_CHECK(AC::WriteFileText(
        tmp.path / "Content/Materials/M_Bad.jetmat",
        "format = 'jetmat'\nversion = 1\nassetId = '" + A::ToString(AC::GenerateAssetId()) +
            "'\nmasterMaterial = 'StandardPbr'\nalphaMode = 'OPAQUE'\nalphaCutoff = 0.5\ndoubleSided = false\n"
            "[parameters]\nbaseColorFactor = [1.0, 1.0, 1.0, 1.0]\nmetallicFactor = 0.0\nroughnessFactor = 5.0\n"
            "normalScale = 1.0\nocclusionStrength = 1.0\nemissiveFactor = [0.0, 0.0, 0.0]\n[textures]\n"));
    AC::CookContentReport badReport{};
    JET_CHECK(!AC::CookProjectContent(opts, badReport));

    // Non-string alphaMode must fail ParseJetMaterialToml
    HAF::JetMaterialDesc badAlpha{};
    JET_CHECK(!AC::ParseJetMaterialToml("format = 'jetmat'\nversion = 1\nassetId = '" +
                                            A::ToString(AC::GenerateAssetId()) +
                                            "'\nmasterMaterial = 'StandardPbr'\nalphaMode = 123\n",
                                        badAlpha));

    // Dangling secondary PBR texture map (normalMap missing on disk) must fail cook-content
    fs::remove(tmp.path / "Content/Materials/M_Bad.jetmat");
    JET_CHECK(AC::WriteFileText(
        tmp.path / "Content/Materials/M_DanglingNormal.jetmat",
        "format = 'jetmat'\nversion = 1\nassetId = '" + A::ToString(AC::GenerateAssetId()) +
            "'\nmasterMaterial = 'StandardPbr'\nalphaMode = 'OPAQUE'\nalphaCutoff = 0.5\ndoubleSided = false\n"
            "[parameters]\nbaseColorFactor = [1.0, 1.0, 1.0, 1.0]\nmetallicFactor = 0.0\nroughnessFactor = 0.5\n"
            "normalScale = 1.0\nocclusionStrength = 1.0\nemissiveFactor = [0.0, 0.0, 0.0]\n"
            "[textures]\nnormalMap = 'Content/Textures/T_DoesNotExist.jettex'\n"));
    AC::CookContentReport danglingReport{};
    JET_CHECK(!AC::CookProjectContent(opts, danglingReport));
}

JET_TEST("AssetCooker generate-default-env is deterministic and emits valid JETENV01") {
    TempDir tmp;
    const fs::path outA = tmp.path / "A/DefaultDaylight.jetenv";
    const fs::path outB = tmp.path / "B/DefaultDaylight.jetenv";

    JET_CHECK(AC::GenerateDefaultEnvironment(outA));
    JET_CHECK(AC::GenerateDefaultEnvironment(outB));

    std::vector<std::uint8_t> bytesA, bytesB;
    JET_CHECK(AC::ReadFileBytes(outA, bytesA));
    JET_CHECK(AC::ReadFileBytes(outB, bytesB));
    JET_CHECK(bytesA == bytesB);

    HAF::JetEnvData decoded{};
    JET_CHECK(HAF::DecodeJetEnv({bytesA.data(), bytesA.size()}, decoded));
    JET_CHECK(decoded.assetId.IsValid());
    JET_CHECK(decoded.sourceEncoding == HAF::JetEnvSourceEncoding::Hdr);
    JET_CHECK(decoded.iblSizeDesktop == 128);
    JET_CHECK(decoded.iblSizeMobile == 128);
    JET_CHECK(decoded.skyboxSizeDesktop == 1024);
    JET_CHECK(decoded.skyboxSizeMobile == 512);
    JET_CHECK(std::fabs(decoded.defaultIntensityLux - 30000.0F) < 1e-3F);
    JET_CHECK(decoded.sourceBytes.size() > 100);
}

JET_TEST("AssetCooker imports .hdr and reimports .jetenv preserving AssetId") {
    TempDir tmp;
    const fs::path hdrA = tmp.path / "Source/SkyA.hdr";
    const fs::path hdrB = tmp.path / "Source/SkyB.hdr";

    auto MakeTinyHdr = [](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        const std::string header = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 8 +X 16\n";
        std::vector<std::uint8_t> out(header.begin(), header.end());
        for (int i = 0; i < 8 * 16; ++i) {
            out.push_back(r);
            out.push_back(g);
            out.push_back(b);
            out.push_back(130);
        }
        return out;
    };

    const auto bytesA = MakeTinyHdr(120, 160, 220);
    const auto bytesB = MakeTinyHdr(200, 140, 90);
    JET_CHECK(AC::WriteFileBytes(hdrA, bytesA));
    JET_CHECK(AC::WriteFileBytes(hdrB, bytesB));

    AC::ImportOptions importOpts{};
    importOpts.sourcePath = hdrA;
    importOpts.destContentDir = "Content/Environments";
    importOpts.projectRoot = tmp.path;
    AC::ImportReport importReport{};
    JET_CHECK(AC::ImportEnvironment(importOpts, importReport));
    JET_CHECK(importReport.primaryAssetPath == "Content/Environments/SkyA.jetenv");

    std::vector<std::uint8_t> envBytes1;
    JET_CHECK(AC::ReadFileBytes(tmp.path / importReport.primaryAssetPath, envBytes1));
    HAF::JetEnvData env1{};
    JET_CHECK(HAF::DecodeJetEnv({envBytes1.data(), envBytes1.size()}, env1));
    JET_CHECK(env1.sourceBytes == bytesA);

    AC::ReimportOptions reimportOpts{};
    reimportOpts.assetContentPath = importReport.primaryAssetPath;
    reimportOpts.projectRoot = tmp.path;
    reimportOpts.sourceOverride = hdrB;
    AC::ReimportReport reimportReport{};
    JET_CHECK(AC::ReimportAsset(reimportOpts, reimportReport));
    JET_CHECK(reimportReport.updatedAssets.size() == 1);

    std::vector<std::uint8_t> envBytes2;
    JET_CHECK(AC::ReadFileBytes(tmp.path / importReport.primaryAssetPath, envBytes2));
    HAF::JetEnvData env2{};
    JET_CHECK(HAF::DecodeJetEnv({envBytes2.data(), envBytes2.size()}, env2));
    JET_CHECK(env2.assetId == env1.assetId);
    JET_CHECK(env2.sourceBytes == bytesB);

    // Reject corrupt .hdr magic on import
    const fs::path badHdr = tmp.path / "Source/Corrupt.hdr";
    JET_CHECK(AC::WriteFileBytes(badHdr, {'N', 'O', 'T', '_', 'H', 'D', 'R', '!', '!', '!', '!'}));
    AC::ImportOptions badOpts = importOpts;
    badOpts.sourcePath = badHdr;
    AC::ImportReport badReport{};
    JET_CHECK(!AC::ImportEnvironment(badOpts, badReport));
}

JET_TEST("AssetCooker two-pass cmgen cooks Windows/Android environments and rolls back on failure") {
    const fs::path cmgenExe = AC::DiscoverCmgenExecutable();
    JET_CHECK(!cmgenExe.empty());

    TempDir tmp;
    const fs::path defaultEnvPath = tmp.path / "DefaultDaylight.jetenv";
    JET_CHECK(AC::GenerateDefaultEnvironment(defaultEnvPath));

    // Cook Windows (1024 skybox / 128 IBL)
    {
        AC::EnvCookOptions winOpts{};
        winOpts.platform = "Windows";
        winOpts.cmgenPath = cmgenExe;
        winOpts.iblSamples = 64; // fast deterministic test sample count
        const fs::path winJec = tmp.path / "out/win_env.jec";
        AC::CookedEnvironmentOutput winOut{};
        JET_CHECK(AC::CookEnvironmentFileToJec(defaultEnvPath, winJec, winOpts, winOut));
        JET_CHECK(fs::exists(winJec));
        JET_CHECK(winOut.iblSize == 128);
        JET_CHECK(winOut.iblMipCount >= 1);
        JET_CHECK(winOut.skyboxSize == 1024);

        A::CookedPayloadDesc expected{};
        expected.id = winOut.id;
        expected.key = winOut.key;
        expected.digest = winOut.digest;
        expected.kind = A::AssetKind::Environment;
        expected.byteSize = winOut.byteSize;
        A::CookedPayloadView view{};
        A::CookedValidationLimits limits{};
        limits.maxPayloadBytes = 64ULL * 1024ULL * 1024ULL;
        JET_CHECK(A::ValidateCookedPayload({winOut.bytes.data(), winOut.bytes.size()}, expected,
                                           limits, view));
        A::CookedEnvironmentDesc desc{};
        JET_CHECK(A::DecodeCookedEnvironment(view, desc));
        JET_CHECK(desc.iblSize == 128);
        JET_CHECK(desc.skyboxSize == 1024);
        JET_CHECK(desc.sh3Irradiance[0][0] > 0.0F || desc.sh3Irradiance[0][1] > 0.0F ||
                  desc.sh3Irradiance[0][2] > 0.0F);
    }

    // Cook Android (512 skybox / 128 IBL)
    {
        AC::EnvCookOptions andOpts{};
        andOpts.platform = "Android";
        andOpts.cmgenPath = cmgenExe;
        andOpts.iblSamples = 64;
        const fs::path andJec = tmp.path / "out/android_env.jec";
        AC::CookedEnvironmentOutput andOut{};
        JET_CHECK(AC::CookEnvironmentFileToJec(defaultEnvPath, andJec, andOpts, andOut));
        JET_CHECK(fs::exists(andJec));
        JET_CHECK(andOut.iblSize == 128);
        JET_CHECK(andOut.skyboxSize == 512);
    }

    // Atomic rollback on cmgen failure: corrupt HDR payload inside valid JETENV01
    {
        HAF::JetEnvData badEnv{};
        badEnv.assetId = AC::GenerateAssetId();
        badEnv.sourceEncoding = HAF::JetEnvSourceEncoding::Hdr;
        badEnv.importSource = "bad.hdr";
        const std::string broken = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 9999 +X 9999\n";
        badEnv.sourceBytes.assign(broken.begin(), broken.end());

        std::vector<std::uint8_t> encodedBad;
        JET_CHECK(HAF::EncodeJetEnv(badEnv, encodedBad));
        const fs::path badEnvPath = tmp.path / "Broken.jetenv";
        JET_CHECK(AC::WriteFileBytes(badEnvPath, encodedBad));

        const fs::path failedJec = tmp.path / "out/should_not_exist.jec";
        AC::EnvCookOptions failOpts{};
        failOpts.platform = "Windows";
        failOpts.cmgenPath = cmgenExe;
        failOpts.iblSamples = 64;
        AC::CookedEnvironmentOutput failOut{};
        JET_CHECK(!AC::CookEnvironmentFileToJec(badEnvPath, failedJec, failOpts, failOut));
        JET_CHECK(!fs::exists(failedJec));
    }
}

JET_TEST("AssetCookerRegistry_OrderLookupAndCustomHandler") {
    const auto& defaults = AC::DefaultAssetCookerRegistry();
    JET_CHECK(defaults.Count() == 4);
    JET_CHECK(defaults.FindByExtension(".jettex") != nullptr);
    JET_CHECK(defaults.FindByExtension(".jetmat") != nullptr);
    JET_CHECK(defaults.FindByExtension(".jetmesh") != nullptr);
    JET_CHECK(defaults.FindByExtension(".jetenv") != nullptr);
    JET_CHECK(defaults.FindByTypeId(A::kAssetTypeTexture) != nullptr);
    JET_CHECK(defaults.FindByTypeId(A::kAssetTypeMaterial) != nullptr);
    JET_CHECK(defaults.FindByTypeId(A::kAssetTypeMesh) != nullptr);
    JET_CHECK(defaults.FindByTypeId(A::kAssetTypeEnvironment) != nullptr);

    const auto ordered = defaults.OrderedHandlers();
    JET_CHECK(ordered.size() == 4);
    JET_CHECK(ordered[0]->TypeId() == A::kAssetTypeTexture);
    JET_CHECK(ordered[1]->TypeId() == A::kAssetTypeMaterial);
    JET_CHECK(ordered[2]->TypeId() == A::kAssetTypeMesh);
    JET_CHECK(ordered[3]->TypeId() == A::kAssetTypeEnvironment);

    class DummyAudioHandler final : public AC::IAssetCookerHandler {
    public:
        const char* SourceExtension() const noexcept override { return ".jetaudio"; }
        A::AssetTypeId TypeId() const noexcept override {
            return A::MakeAssetTypeId('A', 'U', 'D', 'I');
        }
        std::uint32_t CookOrder() const noexcept override { return 50; }
        JetEngine::Core::RuntimeResult CookFile(const std::string&,
                                                AC::CookContext&) const override {
            return JetEngine::Core::RuntimeResult::Success();
        }
    };

    AC::AssetCookerRegistry custom;
    AC::RegisterBuiltInCookerHandlers(custom);
    DummyAudioHandler audioHandler;
    JET_CHECK(custom.Register(&audioHandler));
    JET_CHECK(!custom.Register(&audioHandler)); // duplicate rejected
    JET_CHECK(!custom.Register(nullptr));       // null rejected
    JET_CHECK(custom.Count() == 5);
    const auto customOrdered = custom.OrderedHandlers();
    JET_CHECK(customOrdered.size() == 5);
    JET_CHECK(customOrdered[0]->TypeId() == A::MakeAssetTypeId('A', 'U', 'D', 'I'));
    JET_CHECK(customOrdered[1]->TypeId() == A::kAssetTypeTexture);
}

JET_TEST("CookedEnvelopeWriter_CustomFourCCRoundTrip") {
    const auto kAudioType = A::MakeAssetTypeId('A', 'U', 'D', 'I');
    A::AssetPayloadRegistry customRegistry;
    A::RegisterBuiltInAssetPayloadValidators(customRegistry);
    JET_CHECK(customRegistry.Register(
        kAudioType,
        [](const A::CookedPayloadView& view, const A::CookedValidationLimits&)
            -> JetEngine::Core::RuntimeResult {
            if (view.chunkCount != 1 || view.chunks[0].tag != 0x41554431u ||
                view.chunks[0].length < 4) {
                return JetEngine::Core::RuntimeResult::Failure(
                    JetEngine::Core::RuntimeResultCode::DataInvalid, "Audio.Validate",
                    "Invalid audio chunk.");
            }
            return JetEngine::Core::RuntimeResult::Success();
        }));

    const A::AssetId audioId{
        {0xA1, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
         0x10}};
    AC::CookedChunkInput audioChunk{};
    audioChunk.tag = 0x41554431u; // 'AUD1'
    audioChunk.count = 1;
    audioChunk.stride = 4;
    audioChunk.bytes = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};

    AC::CookedAssetRecord rec{};
    JET_CHECK(AC::EncodeEnvelope("audio-cooker-v1", "JETCOOK3", A::kCookedEnvelopeVersion3, audioId,
                                 kAudioType, {audioChunk}, {}, customRegistry, rec));
    JET_CHECK(rec.typeId == kAudioType);
    JET_CHECK(rec.kind == kAudioType.value);

    // Default registry rejects unregistered custom FourCC.
    A::CookedPayloadDesc expected{rec.id, rec.key, rec.digest, A::AssetKind::Mesh, rec.byteSize};
    expected.typeId = kAudioType;
    A::CookedPayloadView view{};
    JET_CHECK(!A::ValidateCookedPayload({rec.bytes.data(), rec.bytes.size()}, expected, {}, view));
    JET_CHECK(A::ValidateCookedPayload({rec.bytes.data(), rec.bytes.size()}, expected, {},
                                       customRegistry, view));
    JET_CHECK(view.descriptor.ResolvedTypeId() == kAudioType);
}

JET_TEST("EnvCooker_PerProfileDesktopVsMobileAndCap") {
    const fs::path cmgenExe = AC::DiscoverCmgenExecutable();
    JET_CHECK(!cmgenExe.empty());

    TempDir tmp;
    const fs::path envPath = tmp.path / "DefaultDaylight.jetenv";
    JET_CHECK(AC::GenerateDefaultEnvironment(envPath));

    // Invalid profile rejected
    {
        AC::EnvCookOptions badOpts{};
        badOpts.platform = "Windows";
        badOpts.profile = "Ultra";
        badOpts.cmgenPath = cmgenExe;
        badOpts.iblSamples = 64;
        AC::CookedEnvironmentOutput badOut{};
        JET_CHECK(!AC::CookEnvironmentFileToJec(envPath, tmp.path / "bad.jec", badOpts, badOut));
    }

    // Desktop profile cooks skybox 1024 (~24.5 MiB)
    AC::CookedEnvironmentOutput desktopOut{};
    {
        AC::EnvCookOptions opts{};
        opts.platform = "Windows";
        opts.profile = "Desktop";
        opts.cmgenPath = cmgenExe;
        opts.iblSamples = 64;
        JET_CHECK(
            AC::CookEnvironmentFileToJec(envPath, tmp.path / "desktop.jec", opts, desktopOut));
        JET_CHECK(desktopOut.iblSize == 128);
        JET_CHECK(desktopOut.skyboxSize == 1024);
        JET_CHECK(desktopOut.byteSize > 16ULL * 1024ULL * 1024ULL);
        JET_CHECK(desktopOut.byteSize <= 64ULL * 1024ULL * 1024ULL);
    }

    // Mobile profile cooks skybox 512 (~6.5 MiB <= 16 MiB cap), even on Windows host platform
    AC::CookedEnvironmentOutput mobileOut{};
    {
        AC::EnvCookOptions opts{};
        opts.platform = "Windows";
        opts.profile = "Mobile";
        opts.cmgenPath = cmgenExe;
        opts.iblSamples = 64;
        JET_CHECK(AC::CookEnvironmentFileToJec(envPath, tmp.path / "mobile.jec", opts, mobileOut));
        JET_CHECK(mobileOut.iblSize == 128);
        JET_CHECK(mobileOut.skyboxSize == 512);
        JET_CHECK(mobileOut.byteSize <= 16ULL * 1024ULL * 1024ULL);
        JET_CHECK(mobileOut.key != desktopOut.key);
    }
}

JET_TEST("GltfImporter_SkipsTextureSlotWithTexCoord1") {
    TempDir tmp;
    auto tri = BuildSimpleTriBuffer();
    const auto png = Make1x1Png();
    const std::size_t img0Off = AppendAligned(tri.bin, png);
    const std::size_t img1Off = AppendAligned(tri.bin, png);

    std::ostringstream js;
    js << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)"
       << R"("nodes":[{"name":"Chair","mesh":0}],)"
       << R"("meshes":[{"name":"Seat","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],)"
       << R"("materials":[{"name":"Velvet","pbrMetallicRoughness":{"baseColorTexture":{"index":0,"texCoord":0}},"occlusionTexture":{"index":1,"texCoord":1}}],)"
       << R"("textures":[{"source":0},{"source":1}],)"
       << R"("images":[{"name":"FabricAlbedo","bufferView":4,"mimeType":"image/png"},{"name":"ChairAO","bufferView":5,"mimeType":"image/png"}],)"
       << R"("buffers":[{"byteLength":)" << tri.bin.size() << R"(}],)"
       << R"("bufferViews":[)"
       << R"({"buffer":0,"byteOffset":)" << tri.posOff << R"(,"byteLength":)" << tri.posLen << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.normOff << R"(,"byteLength":)" << tri.normLen << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.uvOff << R"(,"byteLength":)" << tri.uvLen << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << tri.idxOff << R"(,"byteLength":)" << tri.idxLen << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << img0Off << R"(,"byteLength":)" << png.size() << R"(},)"
       << R"({"buffer":0,"byteOffset":)" << img1Off << R"(,"byteLength":)" << png.size() << R"(}],)"
       << R"("accessors":[)"
       << R"({"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
       << R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},)"
       << R"({"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},)"
       << R"({"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}]})";

    const fs::path glbPath = tmp.path / "Raw/Chair.glb";
    JET_CHECK(AC::WriteFileBytes(glbPath, PackGlb(js.str(), tri.bin)));

    AC::ImportOptions opts{glbPath, "Content/Chair", tmp.path, false, false};
    AC::ImportReport report{};
    JET_CHECK(AC::ImportGltf(opts, report));
    JET_CHECK(HasWarningContaining(report.warnings, "Skipping texture slot"));
    JET_CHECK(fs::exists(tmp.path / "Content/Chair/T_FabricAlbedo.jettex"));
    JET_CHECK(!fs::exists(tmp.path / "Content/Chair/T_ChairAO.jettex"));

    std::vector<std::uint8_t> matBytes;
    JET_CHECK(AC::ReadFileBytes(tmp.path / "Content/Chair/M_Velvet.jetmat", matBytes));
    const std::string matText(matBytes.begin(), matBytes.end());
    JET_CHECK(matText.find("baseColorMap = \"Content/Chair/T_FabricAlbedo.jettex\"") !=
              std::string::npos);
    JET_CHECK(matText.find("occlusionMap") == std::string::npos);
}
