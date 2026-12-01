#include "JetMeshCodec.h"

#include <cmath>
#include <cstring>
#include <limits>

namespace JetEngine::HostAssetFormat {

namespace {

Core::RuntimeResult Fail(Core::RuntimeResultCode code, const char* message) {
    return Core::RuntimeResult::Failure(code, "HostAssetFormat.JetMesh", message,
                                        Core::RuntimeResultSeverity::Recoverable);
}

void WriteU16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
}

void WriteU32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

void WriteF32(std::vector<std::uint8_t>& out, float v) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    WriteU32(out, bits);
}

void WriteBytes(std::vector<std::uint8_t>& out, const void* data, std::size_t size) {
    const auto* ptr = static_cast<const std::uint8_t*>(data);
    out.insert(out.end(), ptr, ptr + size);
}

struct ByteReader final {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t cursor = 0;

    [[nodiscard]] bool Has(std::size_t n) const noexcept {
        return cursor <= size && n <= (size - cursor);
    }

    [[nodiscard]] bool ReadBytes(void* dst, std::size_t n) noexcept {
        if (!Has(n)) {
            return false;
        }
        if (n > 0) {
            std::memcpy(dst, data + cursor, n);
            cursor += n;
        }
        return true;
    }

    [[nodiscard]] bool ReadU16(std::uint16_t& out) noexcept {
        if (!Has(2)) {
            return false;
        }
        out = static_cast<std::uint16_t>(static_cast<std::uint16_t>(data[cursor]) |
                                         (static_cast<std::uint16_t>(data[cursor + 1]) << 8));
        cursor += 2;
        return true;
    }

    [[nodiscard]] bool ReadU32(std::uint32_t& out) noexcept {
        if (!Has(4)) {
            return false;
        }
        out = static_cast<std::uint32_t>(data[cursor]) |
              (static_cast<std::uint32_t>(data[cursor + 1]) << 8) |
              (static_cast<std::uint32_t>(data[cursor + 2]) << 16) |
              (static_cast<std::uint32_t>(data[cursor + 3]) << 24);
        cursor += 4;
        return true;
    }

    [[nodiscard]] bool ReadF32(float& out) noexcept {
        std::uint32_t bits = 0;
        if (!ReadU32(bits)) {
            return false;
        }
        std::memcpy(&out, &bits, sizeof(out));
        return true;
    }

    [[nodiscard]] bool ReadString(std::uint32_t maxLen, std::string& out) {
        std::uint32_t len = 0;
        if (!ReadU32(len) || len > maxLen || !Has(len)) {
            return false;
        }
        out.assign(reinterpret_cast<const char*>(data + cursor), len);
        cursor += len;
        return true;
    }
};

[[nodiscard]] bool IsFiniteVec3(const std::array<float, 3>& v) noexcept {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

[[nodiscard]] bool IsFiniteVertex(const JetMeshVertex& v) noexcept {
    return IsFiniteVec3(v.position) && IsFiniteVec3(v.normal) && std::isfinite(v.tangent[0]) &&
           std::isfinite(v.tangent[1]) && std::isfinite(v.tangent[2]) &&
           std::isfinite(v.tangent[3]) && std::isfinite(v.uv[0]) && std::isfinite(v.uv[1]);
}

} // namespace

bool IsValidJetMeshSlotKey(std::string_view slotKey) noexcept {
    if (slotKey.empty() || slotKey.size() > kMaxJetMeshSlotKeyBytes) {
        return false;
    }
    for (char c : slotKey) {
        const auto ch = static_cast<unsigned char>(c);
        if (ch < 0x21u || ch > 0x7Eu) {
            return false;
        }
    }
    return true;
}

Core::RuntimeResult ValidateJetMesh(const JetMeshData& mesh) {
    if (!mesh.assetId.IsValid()) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid mesh assetId.");
    }
    if ((mesh.flags & ~kJetMeshFlagLegacyCook1) != 0u) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Unsupported mesh flags in v1.");
    }
    if (!IsFiniteVec3(mesh.boundsMin) || !IsFiniteVec3(mesh.boundsMax)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Non-finite mesh AABB bounds.");
    }
    for (std::size_t axis = 0; axis < 3; ++axis) {
        if (mesh.boundsMin[axis] > mesh.boundsMax[axis]) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Inverted mesh AABB bounds.");
        }
    }
    if (!IsValidImportSource(mesh.importSource)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid mesh importSource.");
    }
    if (mesh.vertices.empty() || mesh.vertices.size() > kMaxJetMeshVertices) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Mesh vertex count out of bounds.");
    }
    if (mesh.indices.empty() || mesh.indices.size() > kMaxJetMeshIndices ||
        (mesh.indices.size() % 3) != 0) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "Mesh index count must be a non-zero multiple of 3 within bounds.");
    }
    if (mesh.indexStride != 2 && mesh.indexStride != 4) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Mesh indexStride must be 2 or 4.");
    }
    if (mesh.indexStride == 2 && mesh.vertices.size() > 65536u) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "16-bit indexStride cannot address more than 65536 vertices.");
    }
    if (mesh.slots.empty() || mesh.slots.size() > kMaxJetMeshSlots) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Mesh slot count must be in 1..32.");
    }
    if (mesh.sections.empty() || mesh.sections.size() > kMaxJetMeshSections) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Mesh section count must be in 1..32.");
    }

    for (std::size_t i = 0; i < mesh.slots.size(); ++i) {
        const auto& slot = mesh.slots[i];
        if (!IsValidJetMeshSlotKey(slot.slotKey)) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid mesh slotKey.");
        }
        if (i > 0 && !(mesh.slots[i - 1].slotKey < slot.slotKey)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Mesh slots must be strictly sorted ascending by slotKey.");
        }
        if (!IsValidContentMaterialPath(slot.defaultMaterialPath)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Invalid mesh slot defaultMaterialPath.");
        }
    }

    std::uint64_t expectedFirstIndex = 0;
    for (const auto& section : mesh.sections) {
        if (section.reserved != 0) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Non-zero section reserved field.");
        }
        if (section.indexCount == 0 || (section.indexCount % 3) != 0) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Section indexCount must be a non-zero multiple of 3.");
        }
        if (section.slotIndex >= mesh.slots.size()) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Section slotIndex out of range.");
        }
        if (section.firstIndex != expectedFirstIndex) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Mesh sections must be contiguous from 0.");
        }
        expectedFirstIndex += section.indexCount;
    }
    if (expectedFirstIndex != mesh.indices.size()) {
        return Fail(Core::RuntimeResultCode::DataInvalid,
                    "Mesh sections must cover the full index buffer.");
    }

    for (const auto& v : mesh.vertices) {
        if (!IsFiniteVertex(v)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Non-finite float in mesh vertex buffer.");
        }
    }

    const auto vertexCount = static_cast<std::uint32_t>(mesh.vertices.size());
    for (std::uint32_t idx : mesh.indices) {
        if (idx >= vertexCount) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Mesh index out of vertex bounds.");
        }
        if (mesh.indexStride == 2 && idx > std::numeric_limits<std::uint16_t>::max()) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Mesh index exceeds u16 range.");
        }
    }

    return Core::RuntimeResult::Success();
}

Core::RuntimeResult EncodeJetMesh(const JetMeshData& mesh, std::vector<std::uint8_t>& outBytes) {
    auto validation = ValidateJetMesh(mesh);
    if (!validation) {
        return validation;
    }

    std::vector<std::uint8_t> buf;
    const std::size_t estimatedSize =
        96u + mesh.importSource.size() + mesh.slots.size() * 128u + mesh.sections.size() * 16u +
        mesh.vertices.size() * kJetMeshVertexStride + mesh.indices.size() * mesh.indexStride;
    buf.reserve(estimatedSize);

    // Header
    WriteBytes(buf, kJetMeshMagic, sizeof(kJetMeshMagic));
    WriteU32(buf, kJetMeshVersion);
    WriteBytes(buf, mesh.assetId.bytes.data(), mesh.assetId.bytes.size());
    WriteU32(buf, mesh.flags);
    WriteU32(buf, mesh.sourceMeshIndex);
    for (float f : mesh.boundsMin) {
        WriteF32(buf, f);
    }
    for (float f : mesh.boundsMax) {
        WriteF32(buf, f);
    }
    WriteU32(buf, static_cast<std::uint32_t>(mesh.vertices.size()));
    WriteU32(buf, static_cast<std::uint32_t>(mesh.indices.size()));
    WriteU32(buf, mesh.indexStride);
    WriteU32(buf, static_cast<std::uint32_t>(mesh.slots.size()));
    WriteU32(buf, static_cast<std::uint32_t>(mesh.sections.size()));
    WriteU32(buf, static_cast<std::uint32_t>(mesh.importSource.size()));
    WriteBytes(buf, mesh.importSource.data(), mesh.importSource.size());

    // Slot table
    for (const auto& slot : mesh.slots) {
        std::array<char, kMaxJetMeshSlotKeyBytes> paddedKey{};
        std::memcpy(paddedKey.data(), slot.slotKey.data(), slot.slotKey.size());
        WriteBytes(buf, paddedKey.data(), paddedKey.size());
        WriteU32(buf, static_cast<std::uint32_t>(slot.defaultMaterialPath.size()));
        WriteBytes(buf, slot.defaultMaterialPath.data(), slot.defaultMaterialPath.size());
    }

    // Section table
    for (const auto& section : mesh.sections) {
        WriteU32(buf, section.firstIndex);
        WriteU32(buf, section.indexCount);
        WriteU32(buf, section.slotIndex);
        WriteU32(buf, section.reserved);
    }

    // Vertex buffer (48B interleaved)
    for (const auto& v : mesh.vertices) {
        for (float f : v.position) {
            WriteF32(buf, f);
        }
        for (float f : v.normal) {
            WriteF32(buf, f);
        }
        for (float f : v.tangent) {
            WriteF32(buf, f);
        }
        for (float f : v.uv) {
            WriteF32(buf, f);
        }
    }

    // Index buffer
    if (mesh.indexStride == 2) {
        for (std::uint32_t idx : mesh.indices) {
            WriteU16(buf, static_cast<std::uint16_t>(idx));
        }
    } else {
        for (std::uint32_t idx : mesh.indices) {
            WriteU32(buf, idx);
        }
    }

    outBytes = std::move(buf);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult DecodeJetMesh(Asset::ByteView bytes, JetMeshData& outMesh) {
    if (!bytes.data && bytes.size != 0) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Null byte buffer with non-zero size.");
    }
    ByteReader reader{bytes.data, bytes.size, 0};

    char magic[8]{};
    if (!reader.ReadBytes(magic, sizeof(magic)) ||
        std::memcmp(magic, kJetMeshMagic, sizeof(kJetMeshMagic)) != 0) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Invalid JETMESH1 magic.");
    }

    std::uint32_t version = 0;
    if (!reader.ReadU32(version) || version != kJetMeshVersion) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Unsupported JETMESH1 version.");
    }

    JetMeshData candidate{};
    std::uint32_t vertexCount = 0;
    std::uint32_t indexCount = 0;
    std::uint32_t slotCount = 0;
    std::uint32_t sectionCount = 0;

    if (!reader.ReadBytes(candidate.assetId.bytes.data(), candidate.assetId.bytes.size()) ||
        !reader.ReadU32(candidate.flags) || !reader.ReadU32(candidate.sourceMeshIndex) ||
        !reader.ReadF32(candidate.boundsMin[0]) || !reader.ReadF32(candidate.boundsMin[1]) ||
        !reader.ReadF32(candidate.boundsMin[2]) || !reader.ReadF32(candidate.boundsMax[0]) ||
        !reader.ReadF32(candidate.boundsMax[1]) || !reader.ReadF32(candidate.boundsMax[2]) ||
        !reader.ReadU32(vertexCount) || !reader.ReadU32(indexCount) ||
        !reader.ReadU32(candidate.indexStride) || !reader.ReadU32(slotCount) ||
        !reader.ReadU32(sectionCount) ||
        !reader.ReadString(static_cast<std::uint32_t>(kMaxImportSourceBytes),
                           candidate.importSource)) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Truncated or invalid JETMESH1 header.");
    }

    if (vertexCount == 0 || vertexCount > kMaxJetMeshVertices || indexCount == 0 ||
        indexCount > kMaxJetMeshIndices || (indexCount % 3) != 0 ||
        (candidate.indexStride != 2 && candidate.indexStride != 4) || slotCount == 0 ||
        slotCount > kMaxJetMeshSlots || sectionCount == 0 || sectionCount > kMaxJetMeshSections) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "JETMESH1 header counts out of bounds.");
    }

    // Slot table
    candidate.slots.resize(slotCount);
    for (std::uint32_t i = 0; i < slotCount; ++i) {
        std::array<char, kMaxJetMeshSlotKeyBytes> rawKey{};
        if (!reader.ReadBytes(rawKey.data(), rawKey.size())) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Truncated JETMESH1 slot table.");
        }
        std::size_t keyLen = 0;
        while (keyLen < rawKey.size() && rawKey[keyLen] != '\0') {
            ++keyLen;
        }
        for (std::size_t pad = keyLen; pad < rawKey.size(); ++pad) {
            if (rawKey[pad] != '\0') {
                return Fail(Core::RuntimeResultCode::DataInvalid,
                            "Non-zero padding after NUL in slotKey.");
            }
        }
        candidate.slots[i].slotKey.assign(rawKey.data(), keyLen);
        if (!reader.ReadString(static_cast<std::uint32_t>(kMaxContentAssetPathBytes),
                               candidate.slots[i].defaultMaterialPath)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Truncated or oversized slot defaultMaterialPath.");
        }
    }

    // Section table
    const std::uint64_t sectionBytes = std::uint64_t(sectionCount) * 16u;
    const std::uint64_t vertexBytes = std::uint64_t(vertexCount) * kJetMeshVertexStride;
    const std::uint64_t indexBytes = std::uint64_t(indexCount) * candidate.indexStride;
    const std::uint64_t remainingExpected = sectionBytes + vertexBytes + indexBytes;
    if (reader.cursor > reader.size || (reader.size - reader.cursor) != remainingExpected) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "JETMESH1 payload size mismatch.");
    }

    candidate.sections.resize(sectionCount);
    for (std::uint32_t i = 0; i < sectionCount; ++i) {
        auto& sec = candidate.sections[i];
        if (!reader.ReadU32(sec.firstIndex) || !reader.ReadU32(sec.indexCount) ||
            !reader.ReadU32(sec.slotIndex) || !reader.ReadU32(sec.reserved)) {
            return Fail(Core::RuntimeResultCode::DataInvalid, "Truncated JETMESH1 section table.");
        }
    }

    candidate.vertices.resize(vertexCount);
    for (std::uint32_t i = 0; i < vertexCount; ++i) {
        auto& v = candidate.vertices[i];
        for (float& f : v.position) {
            (void)reader.ReadF32(f);
        }
        for (float& f : v.normal) {
            (void)reader.ReadF32(f);
        }
        for (float& f : v.tangent) {
            (void)reader.ReadF32(f);
        }
        for (float& f : v.uv) {
            (void)reader.ReadF32(f);
        }
    }

    candidate.indices.resize(indexCount);
    if (candidate.indexStride == 2) {
        for (std::uint32_t i = 0; i < indexCount; ++i) {
            std::uint16_t idx = 0;
            (void)reader.ReadU16(idx);
            candidate.indices[i] = idx;
        }
    } else {
        for (std::uint32_t i = 0; i < indexCount; ++i) {
            (void)reader.ReadU32(candidate.indices[i]);
        }
    }

    if (reader.cursor != reader.size) {
        return Fail(Core::RuntimeResultCode::DataInvalid, "Unexpected trailing bytes in JETMESH1.");
    }

    auto validation = ValidateJetMesh(candidate);
    if (!validation) {
        return validation;
    }

    outMesh = std::move(candidate);
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult RewriteMeshMaterialSlotPath(Asset::ByteView inputBytes,
                                                std::string_view oldMaterialPath,
                                                std::string_view newMaterialPath,
                                                std::vector<std::uint8_t>& outBytes,
                                                std::uint32_t& outRewrittenCount) {
    if (!IsValidContentMaterialPath(oldMaterialPath) ||
        !IsValidContentMaterialPath(newMaterialPath)) {
        return Fail(Core::RuntimeResultCode::InvalidArgument, "Invalid old or new material path.");
    }

    JetMeshData mesh{};
    auto decoded = DecodeJetMesh(inputBytes, mesh);
    if (!decoded) {
        return decoded;
    }

    std::uint32_t count = 0;
    for (auto& slot : mesh.slots) {
        if (slot.defaultMaterialPath == oldMaterialPath) {
            slot.defaultMaterialPath.assign(newMaterialPath);
            ++count;
        }
    }

    std::vector<std::uint8_t> encoded;
    if (count == 0) {
        encoded.assign(inputBytes.data, inputBytes.data + inputBytes.size);
    } else {
        auto result = EncodeJetMesh(mesh, encoded);
        if (!result) {
            return result;
        }
    }

    outBytes = std::move(encoded);
    outRewrittenCount = count;
    return Core::RuntimeResult::Success();
}

} // namespace JetEngine::HostAssetFormat
