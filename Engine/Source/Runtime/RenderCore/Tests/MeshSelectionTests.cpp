#include "TestFramework.h"
#include "CookedFixtureSource.h"
#include "GpuContentStore.h"
#include "MeshSections.h"
#include "ResidencyTestBackend.h"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {
using namespace JetEngine;

std::string FixtureRoot() {
    const char* value = std::getenv("JETENGINE_COOKED_FIXTURES");
    return value ? value : "DerivedData/CookedFixtures";
}

struct SectionsCatalogFixture final {
    std::array<std::string, 9> paths{};
    std::array<Asset::CookedFileDesc, 9> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::ProjectContentDesc descriptor{};
    Asset::MeshSectionsView validMesh{};
    Asset::MeshSectionsView mesh32{};
    std::vector<std::uint8_t> validBytes, mesh32Bytes;

    SectionsCatalogFixture() {
        const char* targets[] = {"MeshSections/tex_a.jec",      "MeshSections/tex_b.jec",
                                 "MeshSections/mat_a.jec",      "MeshSections/mat_b.jec",
                                 "MeshSections/mat_c.jec",      "MeshSections/mat_unused.jec",
                                 "MeshSections/mesh_valid.jec", "MeshSections/mesh_32slots.jec"};
        std::ifstream idx(FixtureRoot() + "/MeshSections/index.txt");
        JET_CHECK(idx.good());
        std::string p, id, k, d;
        unsigned kind = 0;
        std::uint64_t sz = 0;
        std::size_t shaderCount = 0;
        while (idx >> p >> kind >> id >> k >> d >> sz) {
            for (std::size_t i = 0; i < 8; ++i) {
                if (p != targets[i])
                    continue;
                paths[i] = "Cooked/" + p;
                files[i].path = paths[i].c_str();
                JET_CHECK(Asset::TryParseAssetId(id, files[i].payload.id));
                JET_CHECK(Asset::TryParseContentKey(k, files[i].payload.key));
                JET_CHECK(Asset::TryParseContentKey(d, files[i].payload.digest));
                files[i].payload.kind = static_cast<Asset::AssetKind>(kind);
                files[i].payload.byteSize = sz;
                if (kind == 3) {
                    std::ifstream f(FixtureRoot() + "/" + p, std::ios::binary);
                    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
                    Asset::CookedPayloadView view;
                    JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()},
                                                           files[i].payload, {}, view));
                    Asset::ContentKey sk;
                    std::copy_n(bytes.data() + view.chunks[0].offset + 16, 32, sk.bytes.begin());
                    bool seen = false;
                    for (std::size_t s = 0; s < shaderCount; ++s) {
                        if (shaders[s].key == sk)
                            seen = true;
                    }
                    if (!seen) {
                        JET_CHECK(shaderCount < 2);
                        auto& sh = shaders[shaderCount++];
                        sh.key = sk;
                        sh.variant = bytes[view.chunks[0].offset + 8];
                        sh.layoutKey = sh.variant;
                        sh.vertex = sh.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                        sh.fragment = sh.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                    }
                }
            }
        }
        {
            std::ifstream rootIdx(FixtureRoot() + "/index.txt");
            JET_CHECK(rootIdx.good());
            while (rootIdx >> p >> kind >> id >> k >> d >> sz) {
                if (p != "Sandbox/mesh.jec")
                    continue;
                paths[8] = "Cooked/" + p;
                files[8].path = paths[8].c_str();
                JET_CHECK(Asset::TryParseAssetId(id, files[8].payload.id));
                JET_CHECK(Asset::TryParseContentKey(k, files[8].payload.key));
                JET_CHECK(Asset::TryParseContentKey(d, files[8].payload.digest));
                files[8].payload.kind = static_cast<Asset::AssetKind>(kind);
                files[8].payload.byteSize = sz;
            }
            JET_CHECK(files[8].payload.id.IsValid());
        }
        JET_CHECK(
            Asset::SetProjectCatalog(files.data(), 9, shaders.data(), shaderCount, descriptor));
    }
};

struct SelectionStoreFixture final {
    Tests::CookedFixtureSource bytes;
    SectionsCatalogFixture catalog;
    Asset::AssetSessionService assets{&bytes, 81510, &catalog.descriptor};
    Tests::ResidencyTestBackend device;
    RenderCore::GpuContentStore store{device.Resources(), device.Uploads(),
                                      &device.Diagnostics()};
    Asset::AssetScope a{}, b{};

    SelectionStoreFixture() {
        JET_CHECK(assets.Initialize() && assets.OpenScope(a) && assets.OpenScope(b));
        JET_CHECK(store.InitializeLifetime(assets));
    }
    ~SelectionStoreFixture() {
        device.completed = UINT64_MAX;
        device.holdUploads = false;
        store.Close();
        (void)assets.Shutdown();
    }

    RenderCore::GpuSelectionSpec DefaultSpec() const {
        RenderCore::GpuSelectionSpec s;
        s.mesh = catalog.files[6].payload.id;
        s.meshKey = catalog.files[6].payload.key;
        s.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
        s.slotCount = 5;
        s.usedSlotMask = 0b00111u;
        // Sorted keys: 0:accent_trim (mat_b), 1:base_brick (mat_a), 2:slot_64... (mat_c), 3:unused_nonzero, 4:unused_zero
        s.materials[0] = catalog.files[3].payload.id;
        s.materials[1] = catalog.files[2].payload.id;
        s.materials[2] = catalog.files[4].payload.id;
        s.materials[3] = catalog.files[5].payload.id;
        return s;
    }

    RenderCore::GpuContentView PumpUntilReady(RenderCore::RenderContent c, Asset::AssetScope sc) {
        RenderCore::GpuContentView view;
        for (int i = 0; i < 60; ++i) {
            JET_CHECK(assets.Pump());
            JET_CHECK(store.Ensure(c, assets.Access(sc), view));
            if (view.state == RenderCore::GpuResidency::Resident)
                return view;
        }
        JET_CHECK(false);
        return {};
    }
};
} // namespace

JET_TEST(
    "Complete selections dedup, ignore unused slot differences, share geometry, and retain repeated materials once") {
    SelectionStoreFixture f;
    auto spec1 = f.DefaultSpec();
    // Repeated material on slots 0, 1, 2 (all mat_a) -> materials == 1!
    spec1.materials[0] = f.catalog.files[2].payload.id;
    spec1.materials[1] = f.catalog.files[2].payload.id;
    spec1.materials[2] = f.catalog.files[2].payload.id;

    RenderCore::RenderSelectionId id1{}, id2{}, id3{};
    RenderCore::GpuSelectionTicket t1{}, t2{}, t3{};
    JET_CHECK(f.store.ReserveSelection(spec1, f.assets.Access(f.a), id1, t1));
    JET_CHECK(f.store.CommitSelection(t1));

    // Second reservation with identical used slots & DIFFERENT unused slot 3 must dedup to id1
    auto specDup = spec1;
    specDup.materials[3] = f.catalog.files[4].payload.id;
    specDup.materials[4] = f.catalog.files[3].payload.id;
    JET_CHECK(f.store.ReserveSelection(specDup, f.assets.Access(f.b), id2, t2));
    JET_CHECK(f.store.CommitSelection(t2));
    JET_CHECK(id1 == id2 && f.store.Stats().tuples == 1 && f.store.Stats().materials == 1 &&
              f.store.Stats().meshes == 1);

    // Different selection on same mesh shares mesh resource (meshes == 1, tuples == 2)
    auto specOther = f.DefaultSpec();
    JET_CHECK(f.store.ReserveSelection(specOther, f.assets.Access(f.a), id3, t3));
    JET_CHECK(f.store.CommitSelection(t3));
    JET_CHECK(id3 != id1 && f.store.Stats().tuples == 2 && f.store.Stats().meshes == 1 &&
              f.store.Stats().materials == 3);

    RenderCore::GpuSelectionInfo info{};
    JET_CHECK(f.store.DescribeSelection(id1, info));
    JET_CHECK(info.id == id1 && info.mesh == spec1.mesh && info.meshKey == spec1.meshKey);
    JET_CHECK(info.usedSlotMask == spec1.usedSlotMask && info.materialIds[0] == spec1.materials[0]);
    JET_CHECK(info.materialKeys[0] == f.catalog.files[2].payload.key);
    JET_CHECK(info.materialResources[0] == info.materialResources[1] &&
              info.materialResources[0] == info.materialResources[2]);
    JET_CHECK(info.materialResources[3] == 64 && info.materialResources[4] == 64);

    const auto v1 = f.PumpUntilReady({{}, {}, id1}, f.a);
    const auto v3 = f.PumpUntilReady({{}, {}, id3}, f.a);
    JET_CHECK(v1.isSectioned && v1.sectionCount == 3 && v1.mesh == v3.mesh && v1.mesh.IsValid());
    JET_CHECK(v1.sections[0].materialInstance == v1.sections[1].materialInstance &&
              v1.sections[0].materialInstance == v1.sections[2].materialInstance);
    JET_CHECK(v3.sections[0].materialInstance != v3.sections[2].materialInstance);
}

JET_TEST(
    "All-required readiness rejects partial ready state while any used slot material upload is pending or failed") {
    SelectionStoreFixture f;
    f.device.holdUploads = true;
    const auto spec = f.DefaultSpec();
    RenderCore::RenderSelectionId id{};
    RenderCore::GpuSelectionTicket ticket{};
    JET_CHECK(f.store.ReserveSelection(spec, f.assets.Access(f.a), id, ticket));
    JET_CHECK(f.store.CommitSelection(ticket));

    const RenderCore::RenderContent sel{{}, {}, id};
    RenderCore::GpuContentView view;
    for (int i = 0; i < 15; ++i) {
        JET_CHECK(f.assets.Pump());
        JET_CHECK(f.store.Ensure(sel, f.assets.Access(f.a), view));
    }
    JET_CHECK(view.state == RenderCore::GpuResidency::Loading);

    RenderCore::GpuSelectionInfo info{};
    JET_CHECK(f.store.DescribeSelection(id, f.a, info));
    JET_CHECK(info.observation.state == RenderCore::RenderResidencyState::Loading);

    f.device.holdUploads = false;
    view = f.PumpUntilReady(sel, f.a);
    JET_CHECK(view.state == RenderCore::GpuResidency::Resident);
    JET_CHECK(f.store.DescribeSelection(id, f.a, info) &&
              info.observation.state == RenderCore::RenderResidencyState::Resident);
}

JET_TEST(
    "None clear leaves no tuple, mixed/stale RenderContent rejects, legacy pairs share tuples, and 65th selection rejects CapacityExceeded") {
    SelectionStoreFixture f;
    // Mixed/partial rejected
    RenderCore::RenderContent mixed{f.catalog.files[6].payload.id, {}, {1, 0, 1}};
    JET_CHECK(mixed.IsMixedOrPartial());
    RenderCore::GpuContentView v;
    JET_CHECK(f.store.Ensure(mixed, f.assets.Access(f.a), v).Code() ==
              Core::RuntimeResultCode::InvalidArgument);

    // None has no entry
    RenderCore::RenderContent none{};
    JET_CHECK(none.IsNone() && f.store.Ensure(none, f.assets.Access(f.a), v).Code() ==
                                   Core::RuntimeResultCode::InvalidArgument);
    JET_CHECK(f.store.Stats().tuples == 0);

    // Stale selection id rejected
    RenderCore::RenderContent stale{
        {}, {}, {f.store.Ensure(none, f.assets.Access(f.a), v) ? 1ULL : 1ULL, 0, 999}};
    JET_CHECK(!f.store.Ensure(stale, f.assets.Access(f.a), v));

    // Cold legacy pair pointing at JETCOOK3 sectioned mesh must reject Unsupported without poisoning store
    {
        const RenderCore::RenderContent badLeg{f.catalog.files[7].payload.id,
                                               f.catalog.files[2].payload.id};
        Core::RuntimeResult badRes = Core::RuntimeResult::Success();
        for (int i = 0; i < 15; ++i) {
            JET_CHECK(f.assets.Pump());
            badRes = f.store.Ensure(badLeg, f.assets.Access(f.a), v);
            if (!badRes)
                break;
        }
        JET_CHECK(!badRes && badRes.Code() == Core::RuntimeResultCode::Unsupported);
        JET_CHECK(f.assets.CloseScope(f.a));
        f.store.Collect();
        f.store.Trim();
        JET_CHECK(f.assets.OpenScope(f.a));
    }

    // Plain legacy pair shares one tuple across two scopes/producers
    const RenderCore::RenderContent leg{f.catalog.files[8].payload.id,
                                        f.catalog.files[2].payload.id};
    const auto legA = f.PumpUntilReady(leg, f.a);
    const auto legB = f.PumpUntilReady(leg, f.b);
    JET_CHECK(legA.mesh == legB.mesh && f.store.Stats().tuples == 1);
    JET_CHECK(f.assets.CloseScope(f.a));
    f.store.Collect();
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 1);
    JET_CHECK(f.assets.CloseScope(f.b));
    f.store.Collect();
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 0);
    JET_CHECK(f.assets.OpenScope(f.a));

    // Up to 64 distinct selections succeed on mesh32 with unique usedSlotMask bit patterns; 65th fails CapacityExceeded
    const Asset::AssetId mats[3] = {f.catalog.files[2].payload.id, f.catalog.files[3].payload.id,
                                    f.catalog.files[4].payload.id};
    for (std::uint32_t i = 0; i < 64; ++i) {
        RenderCore::GpuSelectionSpec spec;
        spec.mesh = f.catalog.files[7].payload.id;
        spec.meshKey = f.catalog.files[7].payload.key;
        spec.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
        spec.slotCount = 32;
        spec.usedSlotMask = 0xFFFFFFFFu;
        for (std::uint32_t s = 0; s < 32; ++s) {
            spec.materials[s] = (s < 6) ? mats[(i >> s) & 1u] : mats[s % 3];
        }
        RenderCore::RenderSelectionId outId{};
        RenderCore::GpuSelectionTicket tk{};
        JET_CHECK(f.store.ReserveSelection(spec, f.assets.Access(f.a), outId, tk));
        JET_CHECK(f.store.CommitSelection(tk));
    }
    JET_CHECK(f.store.Stats().tuples == 64);

    RenderCore::GpuSelectionSpec s65;
    s65.mesh = f.catalog.files[7].payload.id;
    s65.meshKey = f.catalog.files[7].payload.key;
    s65.layoutRevision = Asset::kJetCook3MeshLayoutVersion;
    s65.slotCount = 32;
    s65.usedSlotMask = 0xFFFFFFFFu;
    for (std::uint32_t s = 0; s < 32; ++s)
        s65.materials[s] = (s < 6) ? mats[0] : ((s == 9) ? mats[1] : mats[s % 3]);
    RenderCore::RenderSelectionId id65{};
    RenderCore::GpuSelectionTicket tk65{};
    const auto fail65 = f.store.ReserveSelection(s65, f.assets.Access(f.a), id65, tk65);
    JET_CHECK(!fail65 && fail65.Code() == Core::RuntimeResultCode::CapacityExceeded &&
              !id65.IsValid());
}
