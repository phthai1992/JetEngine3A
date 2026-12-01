#include "TestFramework.h"
#include "AssetSessionService.h"
#include "CookedFixtureSource.h"
#include "CookedPayload.h"
#include "MeshSections.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace JetEngine;

struct SectionFixture final {
    std::vector<std::uint8_t> bytes;
    Asset::CookedPayloadDesc expected{};
    std::string path;
};

std::string FixtureRoot() {
    const char* value = std::getenv("JETENGINE_COOKED_FIXTURES");
    return value ? value : "DerivedData/CookedFixtures";
}

SectionFixture LoadSectionFixture(const char* requested) {
    std::ifstream index(FixtureRoot() + "/MeshSections/index.txt");
    JET_CHECK(index.good());
    std::string path, id, key, digest;
    unsigned kind = 0;
    std::uint64_t size = 0;
    while (index >> path >> kind >> id >> key >> digest >> size) {
        if (path != requested)
            continue;
        SectionFixture f;
        f.path = path;
        JET_CHECK(Asset::TryParseAssetId(id, f.expected.id));
        JET_CHECK(Asset::TryParseContentKey(key, f.expected.key));
        JET_CHECK(Asset::TryParseContentKey(digest, f.expected.digest));
        f.expected.kind = static_cast<Asset::AssetKind>(kind);
        f.expected.byteSize = size;
        std::ifstream file(FixtureRoot() + "/" + path, std::ios::binary);
        JET_CHECK(file.good());
        f.bytes.assign(std::istreambuf_iterator<char>(file), {});
        JET_CHECK(f.bytes.size() == size);
        return f;
    }
    JET_CHECK(false);
    return {};
}

void PutU32(std::vector<std::uint8_t>& b, std::size_t off, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        b.at(off + i) = static_cast<std::uint8_t>(v >> (i * 8));
}
void PutU64(std::vector<std::uint8_t>& b, std::size_t off, std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i)
        b.at(off + i) = static_cast<std::uint8_t>(v >> (i * 8));
}
void Rehash(SectionFixture& f) {
    f.expected.byteSize = f.bytes.size();
    f.expected.digest = Asset::ComputeSha256({f.bytes.data(), f.bytes.size()});
}

void ExpectReject(const SectionFixture& f, const char* expectedStage = nullptr,
                  Asset::CookedValidationLimits limits = {}) {
    Asset::CookedPayloadView view;
    view.chunkCount = 41;
    const auto validated =
        Asset::ValidateCookedPayload({f.bytes.data(), f.bytes.size()}, f.expected, limits, view);
    if (!validated) {
        JET_CHECK(validated.Code() == Core::RuntimeResultCode::DataInvalid ||
                  validated.Code() == Core::RuntimeResultCode::CapacityExceeded);
        if (expectedStage)
            JET_CHECK(validated.Stage() == expectedStage);
        JET_CHECK(view.chunkCount == 41);
        return;
    }
    Asset::MeshSectionsView decoded;
    decoded.slotCount = 19;
    const auto secResult = Asset::DecodeMeshSections(view, decoded);
    JET_CHECK(!secResult);
    JET_CHECK(decoded.slotCount == 19);
}

struct SectionCatalogFixture final {
    std::array<std::string, 8> paths{};
    std::array<Asset::CookedFileDesc, 8> files{};
    Asset::ProjectContentDesc descriptor{};
    std::array<SectionFixture, 8> loaded{};
    std::size_t count = 0;

    explicit SectionCatalogFixture(const char* meshRel = "MeshSections/mesh_valid.jec") {
        const char* entries[] = {"MeshSections/tex_a.jec",
                                 "MeshSections/tex_b.jec",
                                 "MeshSections/mat_a.jec",
                                 "MeshSections/mat_b.jec",
                                 "MeshSections/mat_c.jec",
                                 "MeshSections/mat_unused.jec",
                                 meshRel};
        count = 7;
        for (std::size_t i = 0; i < count; ++i) {
            loaded[i] = LoadSectionFixture(entries[i]);
            paths[i] = "Cooked/" + loaded[i].path;
            files[i].path = paths[i].c_str();
            files[i].payload = loaded[i].expected;
        }
        JET_CHECK(Asset::SetProjectCatalog(files.data(), count, nullptr, 0, descriptor));
    }
};
} // namespace

JET_TEST(
    "JETCOOK3 valid mesh with 64-byte key, unused zero/nonzero defaults, and DEPS decodes cleanly") {
    const auto valid = LoadSectionFixture("MeshSections/mesh_valid.jec");
    const auto reordered = LoadSectionFixture("MeshSections/mesh_reordered.jec");
    const auto depChanged = LoadSectionFixture("MeshSections/mesh_dep_changed.jec");
    JET_CHECK(valid.bytes == reordered.bytes);
    JET_CHECK(valid.expected.key == reordered.expected.key);
    JET_CHECK(valid.expected.key != depChanged.expected.key);

    Asset::CookedPayloadView view;
    JET_CHECK(Asset::ValidateCookedPayload({valid.bytes.data(), valid.bytes.size()}, valid.expected,
                                           {}, view));
    JET_CHECK(view.chunkCount == 5);
    JET_CHECK(view.chunks[2].tag == Asset::kChunkTagMeshSlots);
    JET_CHECK(view.chunks[3].tag == Asset::kChunkTagMeshSections);
    JET_CHECK(view.chunks[4].tag == Asset::kChunkTagDeps);

    Asset::MeshSectionsView decoded;
    JET_CHECK(Asset::DecodeMeshSections(view, decoded));
    JET_CHECK(decoded.assetId == valid.expected.id);
    JET_CHECK(decoded.contentKey == valid.expected.key);
    JET_CHECK(decoded.digest == valid.expected.digest);
    JET_CHECK(decoded.layoutRevision == Asset::kJetCook3MeshLayoutVersion);
    JET_CHECK(decoded.vertexCount == 9 && decoded.vertexStride == 32);
    JET_CHECK(decoded.indexCount == 9 && decoded.indexStride == 2);
    JET_CHECK(decoded.slotCount == 5 && decoded.sectionCount == 3);
    JET_CHECK(
        decoded.usedSlotMask ==
        0b00111u); // sorted: accent_trim(0), base_brick(1), slot_64...(2), unused_nonzero(3), unused_zero(4)

    for (std::uint32_t i = 1; i < decoded.slotCount; ++i) {
        JET_CHECK(decoded.slots[i - 1].key < decoded.slots[i].key);
    }
    const std::string expected64 =
        "slot_64_01234567890123456789012345678901234567890123456789012345";
    JET_CHECK(expected64.size() == 64);
    JET_CHECK(decoded.slots[2].key.length == 64);
    JET_CHECK(decoded.slots[2].key.View() == expected64);
    JET_CHECK(decoded.slots[2].defaultMaterial.IsValid());
    JET_CHECK(decoded.slots[3].key.View() == "unused_nonzero" &&
              decoded.slots[3].defaultMaterial.IsValid());
    JET_CHECK(decoded.slots[4].key.View() == "unused_zero" &&
              !decoded.slots[4].defaultMaterial.IsValid());
    // Direct DEPS must include unused nonzero default material
    JET_CHECK(decoded.dependencyMaterialCount == 4);
    bool foundUnusedDep = false;
    for (std::uint32_t d = 0; d < decoded.dependencyMaterialCount; ++d) {
        if (decoded.dependencyMaterials[d] == decoded.slots[3].defaultMaterial)
            foundUnusedDep = true;
    }
    JET_CHECK(foundUnusedDep);
}

JET_TEST(
    "JETCOOK3 accepts exact 32 slots and 32 sections while legacy JETCOOK1 does not decode as sectioned") {
    const auto mesh32 = LoadSectionFixture("MeshSections/mesh_32slots.jec");
    Asset::CookedPayloadView view;
    JET_CHECK(Asset::ValidateCookedPayload({mesh32.bytes.data(), mesh32.bytes.size()},
                                           mesh32.expected, {}, view));
    Asset::MeshSectionsView decoded;
    JET_CHECK(Asset::DecodeMeshSections(view, decoded));
    JET_CHECK(decoded.slotCount == Asset::kMaxMeshSlots);
    JET_CHECK(decoded.sectionCount == Asset::kMaxMeshSections);
    JET_CHECK(decoded.usedSlotMask == 0xFFFFFFFFu);

    // Legacy JETCOOK1 mesh remains valid under ValidateCookedPayload and is rejected by DecodeMeshSections
    const auto* env = std::getenv("JETENGINE_COOKED_FIXTURES");
    const std::string root = env ? env : "DerivedData/CookedFixtures";
    std::ifstream idx(root + "/index.txt");
    std::string p, id, k, d;
    unsigned kind = 0;
    std::uint64_t sz = 0;
    bool checkedLegacy = false;
    while (idx >> p >> kind >> id >> k >> d >> sz) {
        if (p != "Sandbox/mesh.jec")
            continue;
        Asset::CookedPayloadDesc leg;
        JET_CHECK(Asset::TryParseAssetId(id, leg.id) && Asset::TryParseContentKey(k, leg.key) &&
                  Asset::TryParseContentKey(d, leg.digest));
        leg.kind = static_cast<Asset::AssetKind>(kind);
        leg.byteSize = sz;
        std::ifstream f(root + "/" + p, std::ios::binary);
        std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
        Asset::CookedPayloadView legView;
        JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, leg, {}, legView));
        Asset::MeshSectionsView legSec;
        JET_CHECK(!Asset::DecodeMeshSections(legView, legSec));
        checkedLegacy = true;
    }
    JET_CHECK(checkedLegacy);
}

JET_TEST(
    "JETCOOK3 rejects corrupt headers, post-NUL key bytes, unsorted slots, zero used defaults, bad partitions, 33rd slot, and DEPS mismatches") {
    for (const char* path :
         {"MeshSections/corrupt_header.jec", "MeshSections/corrupt_postnul_key.jec",
          "MeshSections/corrupt_unsorted_slots.jec", "MeshSections/corrupt_used_zero_default.jec",
          "MeshSections/corrupt_bad_partition.jec", "MeshSections/corrupt_33_slots.jec",
          "MeshSections/corrupt_deps_mismatch.jec"}) {
        ExpectReject(LoadSectionFixture(path));
    }

    // Wrong digest rejected before payload inspection
    auto badHash = LoadSectionFixture("MeshSections/mesh_valid.jec");
    badHash.bytes.back() ^= 0xFFu;
    ExpectReject(badHash, "Asset.Cooked.Hash");

    // Wrong magic / envelope / kind rejected
    auto badMagic = LoadSectionFixture("MeshSections/mesh_valid.jec");
    badMagic.bytes[7] = '2';
    ExpectReject(badMagic, "Asset.Cooked.Header");

    // 33rd section (with <=32 slots) rejected explicitly
    auto s33 = LoadSectionFixture("MeshSections/mesh_32slots.jec");
    // Append one extra 16-byte section row in place by splitting section 0 or appending before DEPS would require re-encoding;
    // directly test bounds rejection on section chunk count = 33
    PutU32(s33.bytes, 96 + 3 * 32 + 4, 33);
    Rehash(s33);
    ExpectReject(s33);

    // Non-ASCII character in slot key rejected
    auto badKey = LoadSectionFixture("MeshSections/mesh_valid.jec");
    const std::uint64_t slotOff = 256 + 9 * 32 + 9 * 2;
    badKey.bytes[slotOff] = 0x80u;
    Rehash(badKey);
    ExpectReject(badKey);

    // Nonzero section reserved0 rejected
    auto badReserved = LoadSectionFixture("MeshSections/mesh_valid.jec");
    const std::uint64_t secOff = slotOff + 5 * 80;
    badReserved.bytes[secOff + 12] = 1;
    Rehash(badReserved);
    ExpectReject(badReserved);
}

JET_TEST(
    "AssetSessionService validates JETCOOK3 default-material kinds and keys in sequential and worker paths without unconditional requests") {
    Tests::CookedFixtureSource source;
    {
        SectionCatalogFixture cat;
        Asset::AssetSessionService svc(&source, 81501, &cat.descriptor);
        JET_CHECK(svc.Initialize());
        Asset::AssetScope scope;
        JET_CHECK(svc.OpenScope(scope));
        const auto access = svc.Access(scope);
        Asset::AssetDemand demand;
        JET_CHECK(access.Request(cat.loaded[6].expected.id, demand));
        // Unused defaults and used defaults must not generate unconditional requests
        JET_CHECK(svc.Stats().requests == 1);

        Asset::AssetSessionService::PreparationWork work;
        bool preparedWorker = false;
        Asset::AssetRequestStatus status;
        for (int step = 0; step < 20; ++step) {
            JET_CHECK(svc.Pump(true));
            if (!preparedWorker && svc.CapturePreparation(work)) {
                std::thread t([&] { Asset::AssetSessionService::Prepare(work); });
                t.join();
                JET_CHECK(svc.ApplyPreparation(work));
                preparedWorker = true;
            }
            JET_CHECK(access.Poll(demand, status));
            if (status.state == Asset::AssetRequestState::Ready)
                break;
        }
        JET_CHECK(preparedWorker && status.state == Asset::AssetRequestState::Ready &&
                  status.payload);
        Asset::MeshSectionsView view;
        JET_CHECK(Asset::DecodeMeshSections(*status.payload, view));
        JET_CHECK(access.Release(demand));
        JET_CHECK(svc.CloseScope(scope) && svc.Shutdown());
    }

    // Wrong kind for unused default material in catalog (Texture instead of Material) must reject mesh delivery
    {
        SectionCatalogFixture cat;
        cat.files[5].payload.kind = Asset::AssetKind::Texture;
        Asset::AssetSessionService svc(&source, 81502, &cat.descriptor);
        JET_CHECK(svc.Initialize());
        Asset::AssetScope scope;
        JET_CHECK(svc.OpenScope(scope));
        const auto access = svc.Access(scope);
        Asset::AssetDemand demand;
        JET_CHECK(access.Request(cat.loaded[6].expected.id, demand));
        Asset::AssetRequestStatus status;
        for (int step = 0; step < 20; ++step) {
            JET_CHECK(svc.Pump(false));
            JET_CHECK(access.Poll(demand, status));
            if (status.state != Asset::AssetRequestState::Pending)
                break;
        }
        JET_CHECK(status.state == Asset::AssetRequestState::Failed && !status.result);
        JET_CHECK(status.result.Code() == Core::RuntimeResultCode::DataInvalid);
        JET_CHECK(access.Release(demand));
        JET_CHECK(svc.CloseScope(scope) && svc.Shutdown());
    }
}
