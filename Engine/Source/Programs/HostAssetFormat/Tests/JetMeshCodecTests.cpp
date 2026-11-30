#include "JetMeshCodec.h"
#include "TestFramework.h"

#include <cmath>
#include <cstring>
#include <limits>

namespace {

using namespace JetEngine;
using namespace JetEngine::HostAssetFormat;

Asset::AssetId MakeAssetId(std::uint8_t seed) {
    Asset::AssetId id{};
    for (std::size_t i = 0; i < id.bytes.size(); ++i) {
        id.bytes[i] = static_cast<std::uint8_t>(seed + i);
    }
    return id;
}

JetMeshData MakeValidMesh(std::uint32_t indexStride = 2) {
    JetMeshData mesh{};
    mesh.assetId = MakeAssetId(0x11);
    mesh.flags = 0;
    mesh.sourceMeshIndex = kSingleMeshBakedSourceIndex;
    mesh.boundsMin = {-1.0f, -2.0f, -3.0f};
    mesh.boundsMax = {1.0f, 2.0f, 3.0f};
    mesh.indexStride = indexStride;
    mesh.importSource = "Sources/Props/Crate.glb";
    mesh.slots = {
        {"Body", "Content/Materials/M_Crate_Body.jetmat"},
        {"Trim", "Content/Materials/M_Crate_Trim.jetmat"},
    };
    mesh.sections = {
        {0, 3, 0, 0},
        {3, 3, 1, 0},
    };
    mesh.vertices = {
        {{-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
        {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
        {{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {0.5f, 1.0f}},
        {{0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f, -1.0f}, {0.25f, 0.75f}},
    };
    mesh.indices = {0, 1, 2, 0, 2, 3};
    return mesh;
}

JET_TEST("JetMeshCodec roundtrips 48B vertices, sourceMeshIndex, sorted slots, contiguous sections for u16 and u32") {
    for (std::uint32_t stride : {2u, 4u}) {
        JetMeshData input = MakeValidMesh(stride);
        if (stride == 4u) {
            input.sourceMeshIndex = 5u;
        }
        std::vector<std::uint8_t> encoded;
        JET_CHECK(EncodeJetMesh(input, encoded));
        JET_CHECK(encoded.size() > 64);
        JET_CHECK(std::memcmp(encoded.data(), "JETMESH1", 8) == 0);

        JetMeshData decoded{};
        JET_CHECK(DecodeJetMesh({encoded.data(), encoded.size()}, decoded));
        JET_CHECK(decoded.assetId == input.assetId);
        JET_CHECK(decoded.flags == input.flags);
        JET_CHECK(decoded.sourceMeshIndex == input.sourceMeshIndex);
        JET_CHECK(decoded.boundsMin == input.boundsMin);
        JET_CHECK(decoded.boundsMax == input.boundsMax);
        JET_CHECK(decoded.indexStride == input.indexStride);
        JET_CHECK(decoded.importSource == input.importSource);
        JET_CHECK(decoded.slots.size() == input.slots.size());
        for (std::size_t i = 0; i < input.slots.size(); ++i) {
            JET_CHECK(decoded.slots[i].slotKey == input.slots[i].slotKey);
            JET_CHECK(decoded.slots[i].defaultMaterialPath == input.slots[i].defaultMaterialPath);
        }
        JET_CHECK(decoded.sections.size() == input.sections.size());
        for (std::size_t i = 0; i < input.sections.size(); ++i) {
            JET_CHECK(decoded.sections[i].firstIndex == input.sections[i].firstIndex);
            JET_CHECK(decoded.sections[i].indexCount == input.sections[i].indexCount);
            JET_CHECK(decoded.sections[i].slotIndex == input.sections[i].slotIndex);
            JET_CHECK(decoded.sections[i].reserved == 0u);
        }
        JET_CHECK(decoded.vertices.size() == input.vertices.size());
        for (std::size_t i = 0; i < input.vertices.size(); ++i) {
            JET_CHECK(decoded.vertices[i].position == input.vertices[i].position);
            JET_CHECK(decoded.vertices[i].normal == input.vertices[i].normal);
            JET_CHECK(decoded.vertices[i].tangent == input.vertices[i].tangent);
            JET_CHECK(decoded.vertices[i].uv == input.vertices[i].uv);
        }
        JET_CHECK(decoded.indices == input.indices);
    }
}

JET_TEST("JetMeshCodec rejects corrupt magic, version, truncation, trailing bytes, and preserves output") {
    JetMeshData input = MakeValidMesh();
    std::vector<std::uint8_t> encoded;
    JET_CHECK(EncodeJetMesh(input, encoded));

    JetMeshData sentinel{};
    sentinel.sourceMeshIndex = 99u;

    // Corrupt magic
    {
        auto bad = encoded;
        bad[7] = '2';
        JET_CHECK(!DecodeJetMesh({bad.data(), bad.size()}, sentinel));
        JET_CHECK(sentinel.sourceMeshIndex == 99u);
    }
    // Wrong version
    {
        auto bad = encoded;
        bad[8] = 2;
        JET_CHECK(!DecodeJetMesh({bad.data(), bad.size()}, sentinel));
        JET_CHECK(sentinel.sourceMeshIndex == 99u);
    }
    // Truncated
    {
        JET_CHECK(!DecodeJetMesh({encoded.data(), encoded.size() - 1}, sentinel));
        JET_CHECK(!DecodeJetMesh({encoded.data(), 12}, sentinel));
        JET_CHECK(sentinel.sourceMeshIndex == 99u);
    }
    // Trailing garbage
    {
        auto bad = encoded;
        bad.push_back(0xAA);
        JET_CHECK(!DecodeJetMesh({bad.data(), bad.size()}, sentinel));
        JET_CHECK(sentinel.sourceMeshIndex == 99u);
    }
    // Non-zero padding inside fixed 64B slotKey
    {
        auto bad = encoded;
        // Header size = 8(magic)+4(ver)+16(id)+4(flags)+4(srcIdx)+24(aabb)+20(5 counts)+4(srcLen)+srcLen
        const std::size_t slot0Offset = 84u + input.importSource.size();
        bad[slot0Offset + 63u] = 'X';
        JET_CHECK(!DecodeJetMesh({bad.data(), bad.size()}, sentinel));
        JET_CHECK(sentinel.sourceMeshIndex == 99u);
    }
}

JET_TEST("JetMeshCodec rejects invalid bounds, slots, sections, indices, and material paths") {
    std::vector<std::uint8_t> out;

    // Zero assetId
    {
        auto m = MakeValidMesh();
        m.assetId = {};
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    // Inverted and NaN bounds
    {
        auto m = MakeValidMesh();
        m.boundsMin[0] = 5.0f;
        m.boundsMax[0] = 1.0f;
        JET_CHECK(!EncodeJetMesh(m, out));
        m.boundsMin[0] = std::numeric_limits<float>::quiet_NaN();
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    // Non-finite vertex
    {
        auto m = MakeValidMesh();
        m.vertices[0].tangent[3] = std::numeric_limits<float>::infinity();
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    // Unsorted / duplicate / invalid slot keys / >32 slots
    {
        auto m = MakeValidMesh();
        std::swap(m.slots[0], m.slots[1]);
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    {
        auto m = MakeValidMesh();
        m.slots[1].slotKey = m.slots[0].slotKey;
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    {
        auto m = MakeValidMesh();
        m.slots[0].slotKey = "Has Space";
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    {
        auto m = MakeValidMesh();
        m.slots.clear();
        for (int i = 0; i < 33; ++i) {
            const std::string key = (i < 10 ? "Slot0" : "Slot") + std::to_string(i);
            m.slots.push_back({key, "Content/Materials/M_Test.jetmat"});
        }
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    // Invalid slot material paths
    {
        auto m = MakeValidMesh();
        m.slots[0].defaultMaterialPath = "Assets/M_Bad.jetmat";
        JET_CHECK(!EncodeJetMesh(m, out));
        m.slots[0].defaultMaterialPath = "Content/Materials/M_Bad.jettex";
        JET_CHECK(!EncodeJetMesh(m, out));
        m.slots[0].defaultMaterialPath = "Content/../Escape.jetmat";
        JET_CHECK(!EncodeJetMesh(m, out));
        m.slots[0].defaultMaterialPath = "Content\\Materials\\M_Bad.jetmat";
        JET_CHECK(!EncodeJetMesh(m, out));
        m.slots[0].defaultMaterialPath = "Content/.jetmat";
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    // Non-contiguous sections, out-of-range slotIndex, non-zero reserved
    {
        auto m = MakeValidMesh();
        m.sections[1].firstIndex = 2; // overlaps section 0
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    {
        auto m = MakeValidMesh();
        m.sections[1].indexCount = 0;
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    {
        auto m = MakeValidMesh();
        m.sections[1].slotIndex = 2;
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    {
        auto m = MakeValidMesh();
        m.sections[0].reserved = 1;
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    // Out-of-bounds index and invalid indexStride
    {
        auto m = MakeValidMesh();
        m.indices[0] = 99;
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    {
        auto m = MakeValidMesh();
        m.indexStride = 3;
        JET_CHECK(!EncodeJetMesh(m, out));
    }
    // Invalid importSource (backslash / >1024B)
    {
        auto m = MakeValidMesh();
        m.importSource = "Sources\\Crate.glb";
        JET_CHECK(!EncodeJetMesh(m, out));
        m.importSource.assign(kMaxImportSourceBytes + 1, 'a');
        JET_CHECK(!EncodeJetMesh(m, out));
    }
}

JET_TEST("RewriteMeshMaterialSlotPath updates matching slots and rejects invalid paths") {
    JetMeshData input = MakeValidMesh();
    input.slots = {
        {"A_Primary", "Content/Materials/Old/M_Shared.jetmat"},
        {"B_Other", "Content/Materials/Keep/M_Keep.jetmat"},
        {"C_Secondary", "Content/Materials/Old/M_Shared.jetmat"},
    };
    input.sections = {
        {0, 3, 0, 0},
        {3, 3, 2, 0},
    };
    std::vector<std::uint8_t> encoded;
    JET_CHECK(EncodeJetMesh(input, encoded));

    std::vector<std::uint8_t> rewritten;
    std::uint32_t count = 99;
    JET_CHECK(RewriteMeshMaterialSlotPath(
        {encoded.data(), encoded.size()},
        "Content/Materials/Old/M_Shared.jetmat",
        "Content/Materials/New/M_Shared.jetmat",
        rewritten,
        count));
    JET_CHECK(count == 2u);

    JetMeshData decoded{};
    JET_CHECK(DecodeJetMesh({rewritten.data(), rewritten.size()}, decoded));
    JET_CHECK(decoded.slots[0].defaultMaterialPath == "Content/Materials/New/M_Shared.jetmat");
    JET_CHECK(decoded.slots[1].defaultMaterialPath == "Content/Materials/Keep/M_Keep.jetmat");
    JET_CHECK(decoded.slots[2].defaultMaterialPath == "Content/Materials/New/M_Shared.jetmat");
    JET_CHECK(decoded.assetId == input.assetId);
    JET_CHECK(decoded.vertices.size() == input.vertices.size());
    JET_CHECK(decoded.indices == input.indices);

    // No match returns 0 and identical bytes
    std::vector<std::uint8_t> unchanged;
    JET_CHECK(RewriteMeshMaterialSlotPath(
        {encoded.data(), encoded.size()},
        "Content/Materials/Missing.jetmat",
        "Content/Materials/New/M_Shared.jetmat",
        unchanged,
        count));
    JET_CHECK(count == 0u);
    JET_CHECK(unchanged == encoded);

    // Invalid paths rejected without mutating output
    count = 77;
    JET_CHECK(!RewriteMeshMaterialSlotPath(
        {encoded.data(), encoded.size()},
        "BadPath/M_Shared.jetmat",
        "Content/Materials/New/M_Shared.jetmat",
        unchanged,
        count));
    JET_CHECK(count == 77u);
}

} // namespace
