#include "GpuContentStore.h"
#include "ResidencyTestBackend.h"
#include "CookedCatalogFixture.h"
using namespace JetEngine;
namespace {
struct ResidencyFixture {
    Tests::FixtureCatalogRecords catalog{"Sandbox"};
    Tests::CookedFixtureSource bytes;
    Asset::AssetSessionService assets{&bytes, 22000, &catalog.descriptor};
    Tests::ResidencyTestBackend backend;
    RenderCore::GpuContentStore store{backend.Resources(), backend.Uploads(),
                                      &backend.Diagnostics()};
    Asset::AssetScope a{}, b{};
    ResidencyFixture() {
        JET_CHECK(assets.Initialize() && assets.OpenScope(a) && assets.OpenScope(b));
        JET_CHECK(store.InitializeLifetime(assets));
    }
    ~ResidencyFixture() {
        backend.completed = UINT64_MAX;
        backend.holdUploads = false;
        store.Close();
        (void)assets.Shutdown();
    }
    std::array<Asset::AssetId, 9> Ids(Asset::AssetKind kind) {
        std::array<Asset::AssetId, 9> out{};
        unsigned n = 0;
        for (const auto& f : catalog.descriptor.Files())
            if (f.payload.kind == kind) {
                JET_CHECK(n < 9);
                out[n++] = f.payload.id;
            }
        JET_CHECK(n == 9);
        return out;
    }
    RenderCore::GpuContentView Ready(RenderCore::RenderContent c, Asset::AssetScope scope) {
        RenderCore::GpuContentView view;
        for (unsigned i = 0; i < 100; ++i) {
            JET_CHECK(assets.Pump());
            JET_CHECK(store.Ensure(c, assets.Access(scope), view));
            if (view.state == RenderCore::GpuResidency::Resident)
                return view;
        }
        JET_CHECK(false);
        return {};
    }
};
}
JET_TEST(
    "Scoped GPU claims share typed mesh material and texture resources across distinct draw tuples") {
    ResidencyFixture f;
    auto meshes = f.Ids(Asset::AssetKind::Mesh), materials = f.Ids(Asset::AssetKind::Material);
    auto aa = f.Ready({meshes[0], materials[1]}, f.a), ab = f.Ready({meshes[0], materials[0]}, f.a),
         ba = f.Ready({meshes[1], materials[1]}, f.b);
    JET_CHECK(aa.mesh == ab.mesh && aa.mesh.IsValid());
    JET_CHECK(aa.materialInstance.IsValid() && aa.materialInstance == ba.materialInstance);
    JET_CHECK(f.store.Stats().tuples == 3 && f.store.Stats().meshes == 2 &&
              f.store.Stats().materials == 2 && f.store.Stats().textures == 1);
    JET_CHECK(f.backend.meshes[aa.mesh.Index()].boundsMin[0] <=
              f.backend.meshes[aa.mesh.Index()].boundsMax[0]);
    JET_CHECK(f.assets.CloseScope(f.a));
    f.store.Collect();
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 1 && f.store.Stats().meshes == 1);
    JET_CHECK(f.Ready({meshes[1], materials[1]}, f.b).mesh == ba.mesh);
}
JET_TEST(
    "Exact packet pins preserve shared Level resources through claim close and incomplete submitted fence") {
    ResidencyFixture f;
    auto m = f.Ids(Asset::AssetKind::Mesh), mat = f.Ids(Asset::AssetKind::Material);
    RenderCore::RenderContent c{m[0], mat[0]};
    auto view = f.Ready(c, f.a);
    JET_CHECK(f.Ready(c, f.b).mesh == view.mesh);
    Asset::AssetScope scope = f.a;
    RenderCore::ContentPin pin;
    JET_CHECK(f.store.Pin(&c, &scope, 1, f.a, pin));
    JET_CHECK(f.store.Submitted(pin, 8));
    f.backend.submitted = 8;
    JET_CHECK(f.assets.CloseScope(f.a) && f.assets.CloseScope(f.b));
    f.store.Collect();
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 1 && f.backend.meshes[view.mesh.Index()].alive);
    RenderCore::GpuContentView retained;
    JET_CHECK(f.store.EnsurePinned(c, pin, retained));
    pin.reset();
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 1 && f.backend.meshes[view.mesh.Index()].alive);
    f.backend.completed = 8;
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 0 && !f.backend.meshes[view.mesh.Index()].alive);
}
JET_TEST(
    "One hundred distinct combination visits reuse at most 64 tuples and final trim keeps the exact Common set") {
    ResidencyFixture f;
    auto m = f.Ids(Asset::AssetKind::Mesh), mat = f.Ids(Asset::AssetKind::Material);
    RenderCore::RenderContent common{m[0], mat[0]};
    f.Ready(common, f.a);
    for (unsigned i = 0; i < 120; ++i) {
        Asset::AssetScope transient;
        JET_CHECK(f.assets.OpenScope(transient));
        RenderCore::RenderContent c{m[(i / 9) % 9], mat[i % 9]};
        f.Ready(c, transient);
        JET_CHECK(f.assets.CloseScope(transient));
        f.store.Collect();
        JET_CHECK(f.store.Stats().tuples <= 64);
    }
    f.store.Trim();
    auto stats = f.store.Stats();
    JET_CHECK(stats.tuples == 1 && stats.meshes == 1 && stats.materials == 1 &&
              stats.peakTuples <= 64);
    RenderCore::RenderResidencyObservation observed;
    JET_CHECK(f.store.Observe(common, f.a, observed));
    JET_CHECK(observed.state == RenderCore::RenderResidencyState::Resident);
    JET_CHECK(f.assets.CloseScope(f.a));
    JET_CHECK(f.store.Observe(common, f.a, observed));
    JET_CHECK(observed.state != RenderCore::RenderResidencyState::Resident);
}
JET_TEST("Frame reconciliation expires absent claims without closing a live peer scope or pin") {
    ResidencyFixture f;
    auto m = f.Ids(Asset::AssetKind::Mesh), mat = f.Ids(Asset::AssetKind::Material);
    RenderCore::RenderContent c{m[0], mat[1]};
    auto a = f.Ready(c, f.a);
    f.Ready(c, f.b);
    Asset::AssetScope scope = f.a;
    RenderCore::ContentPin pin;
    JET_CHECK(f.store.Pin(&c, &scope, 1, f.a, pin));
    scope = f.b;
    f.store.Reconcile(&c, &scope, 1);
    RenderCore::RenderResidencyObservation observed;
    JET_CHECK(f.store.Observe(c, f.a, observed) &&
              observed.state == RenderCore::RenderResidencyState::NotRequested);
    JET_CHECK(f.store.Observe(c, f.b, observed) &&
              observed.state == RenderCore::RenderResidencyState::Resident);
    RenderCore::GpuContentView retained;
    JET_CHECK(f.store.EnsurePinned(c, pin, retained) && retained.mesh == a.mesh);
    pin.reset();
}
JET_TEST(
    "Four mesh part instances share Level claims and held packet resources survive the final incomplete fence") {
    ResidencyFixture f;
    const auto meshes = f.Ids(Asset::AssetKind::Mesh),
               materials = f.Ids(Asset::AssetKind::Material);
    const RenderCore::RenderContent a{meshes[0], materials[0]}, b{meshes[0], materials[1]};
    std::array<RenderCore::RenderContent, 4> parts{a, a, b, b};
    std::array<Asset::AssetScope, 4> scopes{f.a, f.a, f.a, f.a};
    const auto before = f.assets.Stats().scopes;
    const auto first = f.Ready(a, f.a);
    f.Ready(b, f.a);
    for (const auto& part : parts)
        f.Ready(part, f.a);
    JET_CHECK(f.assets.Stats().scopes == before && f.store.Stats().tuples == 2 &&
              f.store.Stats().meshes == 1);
    RenderCore::ContentPin packet;
    JET_CHECK(f.store.Pin(parts.data(), scopes.data(), parts.size(), f.a, packet));
    JET_CHECK(f.store.Submitted(packet, 12));
    f.backend.submitted = 12;
    f.store.Reconcile(nullptr, nullptr, 0);
    JET_CHECK(f.assets.CloseScope(f.a));
    f.store.Collect();
    f.store.Trim();
    for (const auto& part : parts) {
        RenderCore::GpuContentView view;
        JET_CHECK(f.store.EnsurePinned(part, packet, view) && view.mesh == first.mesh);
    }
    packet.reset();
    f.backend.completed = 11;
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 2 && f.backend.meshes[first.mesh.Index()].alive);
    f.backend.completed = 12;
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 0 && !f.backend.meshes[first.mesh.Index()].alive);
}
JET_TEST(
    "US3 Cross-Level selections share geometry/materials, enforce 64 claim/pin pressure, and report delayed-fence retention") {
    ResidencyFixture f;
    const auto meshes = f.Ids(Asset::AssetKind::Mesh),
               materials = f.Ids(Asset::AssetKind::Material);
    RenderCore::RenderContent cA{meshes[0], materials[0]}, cB{meshes[0], materials[1]};
    auto vA = f.Ready(cA, f.a), vB = f.Ready(cB, f.b);
    JET_CHECK(vA.mesh == vB.mesh && f.store.Stats().meshes == 1 && f.store.Stats().claims == 2);
    auto vAB = f.Ready(cA, f.b);
    JET_CHECK(vAB.mesh == vA.mesh && f.store.Stats().tuples == 2 && f.store.Stats().claims == 3);
    Asset::AssetScope pinScope = f.a;
    RenderCore::ContentPin pin{};
    JET_CHECK(f.store.Pin(&cA, &pinScope, 1, f.a, pin));
    JET_CHECK(f.store.Submitted(pin, 21));
    f.backend.submitted = 21;
    f.backend.completed = 20;
    JET_CHECK(f.assets.CloseScope(f.a));
    f.store.Collect();
    JET_CHECK(f.store.Stats().meshes == 1 && f.store.Stats().claims == 2);
    RenderCore::GpuRetentionObservation ret{};
    JET_CHECK(f.store.ObserveRetention(ret));
    JET_CHECK(ret.submittedWatermark == 21 && ret.completedWatermark == 20 && ret.entryCount == 2);
    bool sawHeld = false, sawClaim = false;
    for (std::uint32_t i = 0; i < ret.entryCount; ++i) {
        if (ret.entries[i].content == cA &&
            RenderCore::HasReason(ret.entries[i].reasons,
                                  RenderCore::GpuRetentionReason::HeldPacket))
            sawHeld = true;
        if (ret.entries[i].content == cB &&
            RenderCore::HasReason(ret.entries[i].reasons,
                                  RenderCore::GpuRetentionReason::ScopeClaim))
            sawClaim = true;
    }
    JET_CHECK(sawHeld && sawClaim);
    f.store.Reconcile(&cB, &f.b, 1);
    pin.reset();
    f.store.Trim();
    JET_CHECK(f.store.ObserveRetention(ret));
    bool sawFence = false;
    for (std::uint32_t i = 0; i < ret.entryCount; ++i)
        if (ret.entries[i].content == cA &&
            RenderCore::HasReason(ret.entries[i].reasons,
                                  RenderCore::GpuRetentionReason::IncompleteFence))
            sawFence = true;
    JET_CHECK(sawFence && f.store.Stats().tuples == 2 && f.backend.meshes[vA.mesh.Index()].alive);
    f.backend.completed = 21;
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 1 && f.store.Stats().meshes == 1 &&
              f.backend.meshes[vA.mesh.Index()].alive);
    JET_CHECK(f.assets.CloseScope(f.b));
    f.store.Collect();
    JET_CHECK(f.store.ObserveRetention(ret) && ret.entryCount == 1 &&
              RenderCore::HasReason(ret.entries[0].reasons,
                                    RenderCore::GpuRetentionReason::ReusableCache));
    std::array<Asset::AssetScope, 30> extraScopes{};
    for (auto& s : extraScopes)
        JET_CHECK(f.assets.OpenScope(s));
    std::array<RenderCore::ContentPin, 64> pins{};
    Asset::AssetScope cScope;
    JET_CHECK(f.assets.OpenScope(cScope));
    f.Ready(cB, cScope);
    for (auto& p : pins)
        JET_CHECK(f.store.Pin(&cB, &cScope, 1, cScope, p));
    RenderCore::ContentPin overPin{};
    JET_CHECK(f.store.Pin(&cB, &cScope, 1, cScope, overPin).Code() ==
              Core::RuntimeResultCode::CapacityExceeded);
    for (auto& p : pins)
        p.reset();
    for (auto& s : extraScopes)
        JET_CHECK(f.assets.CloseScope(s));
    JET_CHECK(f.assets.CloseScope(cScope));
    f.store.Trim();
    JET_CHECK(f.store.Stats().tuples == 0 && !f.backend.meshes[vA.mesh.Index()].alive);
}
JET_TEST(
    "Per-frame GPU upload budget defers subsequent assets to next frame but still rejects oversized single asset") {
    ResidencyFixture f;
    const auto meshes = f.Ids(Asset::AssetKind::Mesh),
               materials = f.Ids(Asset::AssetKind::Material);
    const RenderCore::RenderContent c0{meshes[0], materials[0]}, c1{meshes[1], materials[0]};
    // Probe one mesh upload size by letting c0 load first under a generous limit, then enforce a tight 1-mesh-per-frame limit.
    RenderCore::GpuContentView probe{};
    for (unsigned i = 0; i < 100; ++i) {
        JET_CHECK(f.assets.Pump());
        JET_CHECK(f.store.Ensure(c0, f.assets.Access(f.a), probe));
        if (probe.state == RenderCore::GpuResidency::Resident)
            break;
    }
    JET_CHECK(probe.state == RenderCore::GpuResidency::Resident);
    const std::uint64_t oneMeshBytes = f.backend.meshes[probe.mesh.Index()].bytes;
    JET_CHECK(oneMeshBytes > 0);

    // Close and reset store to test two fresh meshes competing in the same frame budget.
    f.backend.BeginFrameBudget();
    f.backend.maxPerFrameUploadBytes = oneMeshBytes;
    const RenderCore::RenderContent c2{meshes[2], materials[0]}, c3{meshes[3], materials[0]};
    RenderCore::GpuContentView v2{}, v3{};
    // Pump until both CPU payloads are ready and c2 uploads, exhausting the frame budget.
    for (unsigned i = 0; i < 100; ++i) {
        JET_CHECK(f.assets.Pump());
        JET_CHECK(f.store.Ensure(c2, f.assets.Access(f.a), v2));
        if (f.backend.uploadBytesThisFrame > 0)
            break;
    }
    JET_CHECK(f.backend.uploadBytesThisFrame == oneMeshBytes);
    // In the same frame, c3 must defer cleanly (Success + Loading) rather than failing RenderFrame.
    bool sawDeferredLoading = false;
    for (unsigned i = 0; i < 50; ++i) {
        JET_CHECK(f.assets.Pump());
        JET_CHECK(f.store.Ensure(c3, f.assets.Access(f.a), v3));
        if (v3.state != RenderCore::GpuResidency::Resident)
            sawDeferredLoading = true;
    }
    JET_CHECK(sawDeferredLoading && v3.state != RenderCore::GpuResidency::Resident);
    // Once the next frame resets the upload budget, c3 uploads and becomes Resident.
    f.backend.BeginFrameBudget();
    for (unsigned i = 0; i < 50; ++i) {
        JET_CHECK(f.assets.Pump());
        JET_CHECK(f.store.Ensure(c3, f.assets.Access(f.a), v3));
        if (v3.state == RenderCore::GpuResidency::Resident)
            break;
    }
    JET_CHECK(v3.state == RenderCore::GpuResidency::Resident);

    // On a fresh frame (uploadBytesThisFrame == 0), a single asset larger than maxPerFrameUploadBytes must still fail honestly.
    f.backend.BeginFrameBudget();
    f.backend.maxPerFrameUploadBytes = oneMeshBytes - 1;
    const RenderCore::RenderContent c4{meshes[4], materials[0]};
    RenderCore::GpuContentView v4{};
    Core::RuntimeResult oversizeResult = Core::RuntimeResult::Success();
    for (unsigned i = 0; i < 100; ++i) {
        JET_CHECK(f.assets.Pump());
        oversizeResult = f.store.Ensure(c4, f.assets.Access(f.a), v4);
        if (!oversizeResult)
            break;
    }
    JET_CHECK(oversizeResult.Code() == Core::RuntimeResultCode::CapacityExceeded);
}

JET_TEST("GpuContentStore manages Environment residency, pinning, fence obligations, and scope release") {
    // Build a minimal valid cooked JETCOOK3 Environment payload in memory
    struct MemSource final : Asset::IAssetByteSource {
        std::vector<std::uint8_t> envBytes;
        bool live = false;
        bool cancelled = false;
        std::uint64_t gen = 1;
        Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc,
                                      Asset::ByteReadTicket& output) override {
            if (live || !desc.relativePath ||
                std::string(desc.relativePath) != "Environments/TestEnv.jec" ||
                desc.offset + desc.byteCount > envBytes.size()) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::NotFound, "MemSource",
                                                    "Not found",
                                                    Core::RuntimeResultSeverity::Recoverable);
            }
            live = true;
            cancelled = false;
            output = MakeTicket(1, gen);
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult Poll(Asset::ByteReadTicket ticket,
                                 Asset::ByteReadCompletion& output) override {
            if (!live || !ticket.IsValid()) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                    "MemSource", "Invalid ticket",
                                                    Core::RuntimeResultSeverity::Recoverable);
            }
            output.state = cancelled ? Asset::ByteReadState::Cancelled : Asset::ByteReadState::Ready;
            output.result = cancelled
                                ? Core::RuntimeResult::Failure(
                                      Core::RuntimeResultCode::Cancelled, "MemSource", "Cancelled",
                                      Core::RuntimeResultSeverity::Recoverable)
                                : Core::RuntimeResult::Success();
            output.bytes =
                cancelled ? Asset::ByteView{} : Asset::ByteView{envBytes.data(), envBytes.size()};
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult Cancel(Asset::ByteReadTicket ticket) override {
            if (!live || !ticket.IsValid()) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                    "MemSource", "Invalid ticket",
                                                    Core::RuntimeResultSeverity::Recoverable);
            }
            cancelled = true;
            return Core::RuntimeResult::Success();
        }
        Core::RuntimeResult Release(Asset::ByteReadTicket ticket) override {
            if (!live || !ticket.IsValid()) {
                return Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                                    "MemSource", "Invalid ticket",
                                                    Core::RuntimeResultSeverity::Recoverable);
            }
            live = false;
            ++gen;
            return Core::RuntimeResult::Success();
        }
    };

    Asset::AssetId envId{};
    for (std::size_t i = 0; i < 16; ++i)
        envId.bytes[i] = static_cast<std::uint8_t>(0xA0 + i);
    Asset::ContentKey envKey{};
    for (std::size_t i = 0; i < 32; ++i)
        envKey.bytes[i] = static_cast<std::uint8_t>(0xB0 + i);

    constexpr std::uint32_t kIblSize = 16;
    constexpr std::uint32_t kIblMips = 5;
    constexpr std::uint32_t kSkySize = 16;
    std::uint64_t iblBytes = 0;
    for (std::uint32_t m = 0; m < kIblMips; ++m) {
        const std::uint64_t d = std::max<std::uint32_t>(1u, kIblSize >> m);
        iblBytes += 6ULL * d * d * 4ULL;
    }
    const std::uint64_t skyBytes = 6ULL * kSkySize * kSkySize * 4ULL;

    const std::size_t headerAndTable = 96 + 4 * 32;
    const std::size_t infoOff = headerAndTable;
    const std::size_t shOff = infoOff + Asset::kCookedEnvInfoByteSize;
    const std::size_t iblOff = shOff + Asset::kCookedEnvSh3ByteSize;
    const std::size_t skyOff = iblOff + static_cast<std::size_t>(iblBytes);
    const std::size_t totalSize = skyOff + static_cast<std::size_t>(skyBytes);

    MemSource src{};
    src.envBytes.assign(totalSize, 0);
    auto put32 = [&](std::size_t off, std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i)
            src.envBytes[off + i] = static_cast<std::uint8_t>(v >> (i * 8));
    };
    auto put64 = [&](std::size_t off, std::uint64_t v) {
        for (unsigned i = 0; i < 8; ++i)
            src.envBytes[off + i] = static_cast<std::uint8_t>(v >> (i * 8));
    };
    auto putF32 = [&](std::size_t off, float v) {
        std::uint32_t b = 0;
        std::memcpy(&b, &v, 4);
        put32(off, b);
    };

    std::memcpy(src.envBytes.data(), "JETCOOK3", 8);
    put32(8, Asset::kCookedEnvelopeVersion3);
    put32(12, 96);
    std::memcpy(src.envBytes.data() + 16, envId.bytes.data(), 16);
    std::memcpy(src.envBytes.data() + 32, envKey.bytes.data(), 32);
    put64(64, totalSize);
    put64(72, 96);
    put32(80, 4);
    put32(84, static_cast<std::uint32_t>(Asset::AssetKind::Environment));
    put64(88, 0);

    auto writeChunk = [&](std::size_t idx, std::uint32_t tag, std::uint32_t count,
                          std::uint64_t off, std::uint64_t len, std::uint32_t stride,
                          std::uint32_t aux) {
        const std::size_t base = 96 + idx * 32;
        put32(base, tag);
        put32(base + 4, count);
        put64(base + 8, off);
        put64(base + 16, len);
        put32(base + 24, stride);
        put32(base + 28, aux);
    };
    writeChunk(0, Asset::kChunkTagEnvInfo, 1, infoOff, Asset::kCookedEnvInfoByteSize,
               Asset::kCookedEnvInfoByteSize, 0);
    writeChunk(1, Asset::kChunkTagEnvSh3, Asset::kCookedEnvSh3Count, shOff,
               Asset::kCookedEnvSh3ByteSize, 12, 0);
    writeChunk(2, Asset::kChunkTagEnvIblMips, kIblMips * 6u, iblOff, iblBytes, 4, kIblSize);
    writeChunk(3, Asset::kChunkTagEnvSkybox, 6u, skyOff, skyBytes, 4, kSkySize);

    put32(infoOff + 0, Asset::kCookedEnvFormatR11G11B10F);
    put32(infoOff + 4, kIblSize);
    put32(infoOff + 8, kIblMips);
    put32(infoOff + 12, kSkySize);
    putF32(infoOff + 16, 25000.0F);
    put32(infoOff + 20, 0);
    putF32(shOff, 1.0F);

    Asset::CookedFileDesc rec{};
    rec.payload.id = envId;
    rec.payload.key = envKey;
    rec.payload.digest = Asset::ComputeSha256({src.envBytes.data(), src.envBytes.size()});
    rec.payload.kind = Asset::AssetKind::Environment;
    rec.payload.byteSize = totalSize;
    rec.path = "Environments/TestEnv.jec";

    Asset::ProjectContentDesc catalog{};
    JET_CHECK(Asset::SetProjectCatalog(&rec, 1, nullptr, 0, catalog));

    Asset::AssetSessionService assets(&src, 64 * 1024, &catalog);
    Asset::AssetScope scope{};
    JET_CHECK(assets.Initialize() && assets.OpenScope(scope));

    Tests::ResidencyTestBackend backend;
    RenderCore::GpuContentStore store(backend.Resources(), backend.Uploads(),
                                      &backend.Diagnostics());
    JET_CHECK(store.InitializeLifetime(assets));

    RenderCore::GpuEnvironmentView envView{};
    for (unsigned i = 0; i < 64; ++i) {
        JET_CHECK(assets.Pump());
        JET_CHECK(store.EnsureEnvironment(envId, assets.Access(scope), envView));
        if (envView.state == RenderCore::GpuResidency::Resident)
            break;
    }
    JET_CHECK(envView.state == RenderCore::GpuResidency::Resident);
    JET_CHECK(envView.environment.IsValid());
    JET_CHECK(std::fabs(envView.defaultIntensityLux - 25000.0F) < 1e-3F);
    JET_CHECK(store.Stats().environments == 1 && backend.environmentCreates == 1);

    // ResolveEnvironment returns cached resident handle
    RenderCore::GpuEnvironmentView resolved{};
    JET_CHECK(store.ResolveEnvironment(envId, resolved));
    JET_CHECK(resolved.environment == envView.environment);

    // PinEnvironment + Submitted fence protects Environment through DropScope until fence completes
    RenderCore::ContentPin pin;
    JET_CHECK(store.PinEnvironment(envId, scope, pin));
    JET_CHECK(store.HasPins());
    JET_CHECK(store.Submitted(pin, 5));
    backend.submitted = 5;

    store.DropScope(scope);
    JET_CHECK(store.Stats().environments == 1 && backend.environmentDestroys == 0);

    pin.reset();
    store.Trim();
    // Still protected by submitted fence 5 > completed 0
    JET_CHECK(store.Stats().environments == 1 && backend.environmentDestroys == 0);

    // Advance completed fence -> Environment destroyed cleanly
    backend.completed = 5;
    store.Trim();
    JET_CHECK(store.Stats().environments == 0 && backend.environmentDestroys == 1);
    JET_CHECK(backend.allocatedBytes == 0);

    store.Close();
    JET_CHECK(assets.Shutdown());
}
