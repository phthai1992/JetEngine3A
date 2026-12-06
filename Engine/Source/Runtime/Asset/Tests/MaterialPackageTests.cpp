#include "AssetSessionService.h"
#include "CookedFixtureSource.h"
#include "ShaderPackageContainer.h"
#include "TestFramework.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace JetEngine;

namespace {
class MockMaterialByteSource final : public Asset::IAssetByteSource {
public:
    struct Entry final {
        std::vector<std::uint8_t> bytes;
        bool failIo = false;
        bool truncate = false;
    };

    std::map<std::string, Entry> files;
    bool delayed = false;
    unsigned cancels = 0;
    unsigned releases = 0;
    unsigned reads = 0;

    Core::RuntimeResult BeginRead(const Asset::ByteReadDesc& desc,
                                  Asset::ByteReadTicket& output) override {
        if (live_) {
            return Fail(Core::RuntimeResultCode::CapacityExceeded);
        }
        if (!desc.relativePath) {
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        }
        const auto it = files.find(desc.relativePath);
        if (it == files.end()) {
            return Fail(Core::RuntimeResultCode::NotFound);
        }
        currentPath_ = desc.relativePath;
        currentOffset_ = desc.offset;
        currentCount_ = desc.byteCount;
        live_ = true;
        cancelled_ = false;
        ++reads;
        output = MakeTicket(1, generation_);
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult Poll(Asset::ByteReadTicket ticket,
                             Asset::ByteReadCompletion& output) override {
        if (!Valid(ticket)) {
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        }
        if (delayed) {
            output = {};
            return Core::RuntimeResult::Success();
        }
        if (cancelled_) {
            output.state = Asset::ByteReadState::Cancelled;
            output.result = Fail(Core::RuntimeResultCode::Cancelled);
            output.bytes = {};
            return Core::RuntimeResult::Success();
        }
        const auto& entry = files.at(currentPath_);
        if (entry.failIo) {
            output.state = Asset::ByteReadState::Failed;
            output.result = Fail(Core::RuntimeResultCode::IoFailure);
            output.bytes = {};
            return Core::RuntimeResult::Success();
        }
        if (currentOffset_ > entry.bytes.size()) {
            output.state = Asset::ByteReadState::Failed;
            output.result = Fail(Core::RuntimeResultCode::IoFailure);
            output.bytes = {};
            return Core::RuntimeResult::Success();
        }
        const std::size_t available = entry.bytes.size() - static_cast<std::size_t>(currentOffset_);
        std::size_t deliver = std::min<std::size_t>(available, currentCount_);
        if (entry.truncate && deliver > 0) {
            --deliver;
        }
        scratch_.assign(entry.bytes.begin() + static_cast<std::ptrdiff_t>(currentOffset_),
                        entry.bytes.begin() +
                            static_cast<std::ptrdiff_t>(currentOffset_ + deliver));
        if (deliver < currentCount_) {
            output.state = Asset::ByteReadState::Failed;
            output.result = Fail(Core::RuntimeResultCode::IoFailure);
            output.bytes = {scratch_.data(), scratch_.size()};
            return Core::RuntimeResult::Success();
        }
        output.state = Asset::ByteReadState::Ready;
        output.result = Core::RuntimeResult::Success();
        output.bytes = {scratch_.data(), scratch_.size()};
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult Cancel(Asset::ByteReadTicket ticket) override {
        if (!Valid(ticket)) {
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        }
        cancelled_ = true;
        ++cancels;
        return Core::RuntimeResult::Success();
    }

    Core::RuntimeResult Release(Asset::ByteReadTicket ticket) override {
        if (!Valid(ticket)) {
            return Fail(Core::RuntimeResultCode::InvalidArgument);
        }
        live_ = false;
        scratch_.clear();
        ++generation_;
        ++releases;
        return Core::RuntimeResult::Success();
    }

private:
    static Core::RuntimeResult Fail(Core::RuntimeResultCode code) {
        return Core::RuntimeResult::Failure(code, "Mock.MaterialIO", "Mock IO error.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    bool Valid(Asset::ByteReadTicket ticket) const noexcept {
        return live_ && Owns(ticket) && ticket.Value() == 1 && ticket.Generation() == generation_;
    }

    std::uint64_t generation_ = 1;
    bool live_ = false;
    bool cancelled_ = false;
    std::string currentPath_;
    std::uint64_t currentOffset_ = 0;
    std::uint32_t currentCount_ = 0;
    std::vector<std::uint8_t> scratch_;
};

std::vector<std::uint8_t> MakeTestFilamatBytes(std::size_t size, std::uint8_t seed) {
    std::vector<std::uint8_t> out(size);
    for (std::size_t i = 0; i < size; ++i) {
        out[i] = static_cast<std::uint8_t>((i * 31u + seed) & 0xFFu);
    }
    return out;
}

Asset::ContentKey MakeKey(std::uint8_t tag) {
    Asset::ContentKey key{};
    key.bytes[0] = tag;
    key.bytes[31] = static_cast<std::uint8_t>(tag ^ 0xA5u);
    return key;
}

Asset::CookedMaterialPackageDesc MakeDesc(const char* path, const std::vector<std::uint8_t>& bytes,
                                          std::uint8_t keyTag, std::uint32_t variant = 1,
                                          std::uint32_t layoutVersion = 1) {
    Asset::CookedMaterialPackageDesc desc{};
    desc.key = MakeKey(keyTag);
    desc.path = path;
    desc.byteSize = bytes.size();
    desc.digest = Asset::ComputeSha256({bytes.data(), bytes.size()});
    desc.materialVariant = variant;
    desc.layoutVersion = layoutVersion;
    return desc;
}
} // namespace

JET_TEST(
    "CookedMaterialPackageDesc validates portable Materials/*.filamat paths and rejects traversal or invalid metadata") {
    const auto validBytes = MakeTestFilamatBytes(128, 7);
    const auto validDesc = MakeDesc("Materials/UnlitColor.filamat", validBytes, 1, 1, 1);
    JET_CHECK(Asset::IsValidMaterialPackagePath("Materials/UnlitColor.filamat"));
    JET_CHECK(Asset::IsValidMaterialPackagePath("Materials/UnlitTextured.filamat"));
    JET_CHECK(Asset::IsValidMaterialPackagePath("Materials/Sub/Custom.filamat"));
    JET_CHECK(Asset::IsValidMaterialPackageDesc(validDesc));

    for (const char* badPath :
         {static_cast<const char*>(nullptr), "", "../Materials/UnlitColor.filamat",
          "Materials/../UnlitColor.filamat", "Materials/./UnlitColor.filamat",
          "Materials\\UnlitColor.filamat", "/Materials/UnlitColor.filamat",
          "C:/Materials/UnlitColor.filamat", "Materials//UnlitColor.filamat", "UnlitColor.filamat",
          "Shaders/UnlitColor.filamat", "Cooked/Materials/UnlitColor.filamat",
          "materials/UnlitColor.filamat", "Materials/UnlitColor", "Materials/UnlitColor.bin",
          "Materials/.filamat", "Materials/Sub/.filamat"}) {
        JET_CHECK(!Asset::IsValidMaterialPackagePath(badPath));
        auto badDesc = validDesc;
        badDesc.path = badPath;
        JET_CHECK(!Asset::IsValidMaterialPackageDesc(badDesc));
    }

    auto zeroSize = validDesc;
    zeroSize.byteSize = 0;
    JET_CHECK(!Asset::IsValidMaterialPackageDesc(zeroSize));

    auto zeroKey = validDesc;
    zeroKey.key = {};
    JET_CHECK(!Asset::IsValidMaterialPackageDesc(zeroKey));

    auto zeroDigest = validDesc;
    zeroDigest.digest = {};
    JET_CHECK(!Asset::IsValidMaterialPackageDesc(zeroDigest));

    auto zeroVariant = validDesc;
    zeroVariant.materialVariant = 0;
    JET_CHECK(!Asset::IsValidMaterialPackageDesc(zeroVariant));

    auto zeroLayout = validDesc;
    zeroLayout.layoutVersion = 0;
    JET_CHECK(!Asset::IsValidMaterialPackageDesc(zeroLayout));

    // SetProjectMaterialPackages and AssetSessionService::Initialize enforce bounds & uniqueness
    std::array<Asset::CookedMaterialPackageDesc, Asset::kMaxMaterialPackages + 1> tooMany{};
    Asset::ProjectContentDesc catalog{};
    JET_CHECK(Asset::SetProjectCatalog(nullptr, 0, nullptr, 0, catalog));
    JET_CHECK(!Asset::SetProjectMaterialPackages(tooMany.data(), tooMany.size(), catalog));
    JET_CHECK(!Asset::SetProjectMaterialPackages(nullptr, 1, catalog));

    std::array<Asset::CookedMaterialPackageDesc, 2> badList{validDesc, validDesc};
    JET_CHECK(Asset::SetProjectMaterialPackages(badList.data(), badList.size(), catalog));
    MockMaterialByteSource io;
    Asset::AssetSessionService dupService(&io, 100, &catalog);
    JET_CHECK(dupService.Initialize().Code() == Core::RuntimeResultCode::DataInvalid);

    badList[1].path = "../Materials/Escape.filamat";
    badList[1].key = MakeKey(2);
    Asset::AssetSessionService traversalService(&io, 101, &catalog);
    JET_CHECK(traversalService.Initialize().Code() == Core::RuntimeResultCode::DataInvalid);
}

JET_TEST("MaterialPackage metadata lookup respects scope state and preserves output on miss") {
    const auto colorBytes = MakeTestFilamatBytes(64, 11);
    const auto texBytes = MakeTestFilamatBytes(96, 22);
    std::array<Asset::CookedMaterialPackageDesc, 2> pkgs{
        MakeDesc("Materials/UnlitColor.filamat", colorBytes, 1, 1, 1),
        MakeDesc("Materials/UnlitTextured.filamat", texBytes, 2, 2, 1)};
    Asset::ProjectContentDesc catalog{};
    JET_CHECK(Asset::SetProjectCatalog(nullptr, 0, nullptr, 0, pkgs.data(), pkgs.size(), catalog));

    MockMaterialByteSource io;
    Asset::AssetSessionService service(&io, 200, &catalog);
    JET_CHECK(service.Initialize());
    Asset::AssetScope scope{};
    JET_CHECK(service.OpenScope(scope));
    auto access = service.Access(scope);

    Asset::CookedMaterialPackageDesc out{};
    JET_CHECK(access.MaterialPackage(pkgs[1].key, out));
    JET_CHECK(out.key == pkgs[1].key && out.byteSize == 96 && out.materialVariant == 2);
    JET_CHECK(std::strcmp(out.path, "Materials/UnlitTextured.filamat") == 0);

    out.materialVariant = 99;
    JET_CHECK(access.MaterialPackage(MakeKey(99), out).Code() == Core::RuntimeResultCode::NotFound);
    JET_CHECK(out.materialVariant == 99);

    JET_CHECK(service.BeginCloseScope(scope));
    JET_CHECK(access.MaterialPackage(pkgs[0].key, out).Code() ==
              Core::RuntimeResultCode::InvalidTransition);
    JET_CHECK(out.materialVariant == 99);
    JET_CHECK(service.CloseScope(scope) && service.Shutdown());
}

JET_TEST(
    "MaterialPackage async loading supports chunked reads, cache hits, release, and scope/shutdown cancellation") {
    const auto colorBytes = MakeTestFilamatBytes(100, 33);
    const auto pkg = MakeDesc("Materials/UnlitColor.filamat", colorBytes, 10, 1, 1);
    Asset::ProjectContentDesc catalog{};
    JET_CHECK(Asset::SetProjectCatalog(nullptr, 0, nullptr, 0, catalog));
    JET_CHECK(Asset::SetProjectMaterialPackages(&pkg, 1, catalog));

    MockMaterialByteSource io;
    io.files[pkg.path] = {colorBytes, false, false};

    Asset::AssetServiceLimits limits{};
    limits.content.readChunkBytes = 17; // 6 chunks: 17*5 + 15
    Asset::AssetSessionService service(&io, 300, &catalog, limits);
    JET_CHECK(service.Initialize());

    Asset::AssetScope a{}, b{};
    JET_CHECK(service.OpenScope(a) && service.OpenScope(b));
    auto accessA = service.Access(a);
    auto accessB = service.Access(b);

    Asset::AssetDemand demandA{};
    JET_CHECK(accessA.RequestMaterialPackage(pkg.key, demandA));
    for (int i = 0; i < 32; ++i) {
        JET_CHECK(service.Pump());
        Asset::MaterialPackageStatus st{};
        JET_CHECK(accessA.PollMaterialPackage(demandA, st));
        if (st.state == Asset::AssetRequestState::Ready) {
            JET_CHECK(st.descriptor.key == pkg.key && st.descriptor.byteSize == 100);
            JET_CHECK(st.bytes.data != nullptr && st.bytes.size == 100);
            JET_CHECK(std::memcmp(st.bytes.data, colorBytes.data(), 100) == 0);
            break;
        }
        JET_CHECK(st.state == Asset::AssetRequestState::Pending);
    }
    JET_CHECK(io.reads == 6 && service.Stats().readBytes == 100);

    // Cross-kind poll must reject mixing AssetId vs MaterialPackage demands
    Asset::AssetRequestStatus wrongPoll{};
    JET_CHECK(accessA.Poll(demandA, wrongPoll).Code() == Core::RuntimeResultCode::InvalidArgument);

    // Cache hit from second scope without re-reading IO
    Asset::AssetDemand demandB{};
    JET_CHECK(accessB.RequestMaterialPackage(pkg.key, demandB));
    Asset::MaterialPackageStatus stB{};
    JET_CHECK(accessB.PollMaterialPackage(demandB, stB) &&
              stB.state == Asset::AssetRequestState::Ready);
    JET_CHECK(stB.bytes.size == 100 && io.reads == 6 && service.Stats().cacheHits == 1);

    JET_CHECK(accessA.ReleaseMaterialPackage(demandA));
    JET_CHECK(accessB.Release(demandB));
    JET_CHECK(service.TrimCache());
    JET_CHECK(service.Stats().allocatedBytes == service.Stats().metadataBytes);

    // Scope close cancels in-flight IO and retains reservation until acknowledgement
    io.delayed = true;
    Asset::AssetDemand delayedDemand{};
    JET_CHECK(accessA.RequestMaterialPackage(pkg.key, delayedDemand));
    JET_CHECK(service.Pump());
    const auto reserved = service.Stats().allocatedBytes;
    JET_CHECK(reserved > service.Stats().metadataBytes);

    JET_CHECK(service.BeginCloseScope(a));
    Asset::MaterialPackageStatus cancelledStatus{};
    JET_CHECK(accessA.PollMaterialPackage(delayedDemand, cancelledStatus));
    JET_CHECK(cancelledStatus.state == Asset::AssetRequestState::Cancelled &&
              cancelledStatus.bytes.data == nullptr);
    JET_CHECK(service.CloseScope(a));
    JET_CHECK(io.cancels == 1 && service.Stats().pending == 1 &&
              service.Stats().allocatedBytes == reserved);

    io.delayed = false;
    JET_CHECK(service.Pump());
    JET_CHECK(service.Stats().pending == 0 &&
              service.Stats().allocatedBytes == service.Stats().metadataBytes);

    // Shutdown drains delayed cancellation cleanly
    io.delayed = true;
    Asset::AssetDemand shutdownDemand{};
    JET_CHECK(accessB.RequestMaterialPackage(pkg.key, shutdownDemand));
    JET_CHECK(service.Pump());
    JET_CHECK(service.BeginShutdown());
    io.delayed = false;
    JET_CHECK(service.Shutdown());
    JET_CHECK(service.Stats().allocatedBytes == service.Stats().metadataBytes);
}

JET_TEST(
    "MaterialPackage rejects SHA-256 digest mismatch, truncated reads, and enforces CPU budgets") {
    const auto goodBytes = MakeTestFilamatBytes(80, 44);
    auto pkg = MakeDesc("Materials/UnlitTextured.filamat", goodBytes, 20, 2, 1);
    const auto secondBytes = MakeTestFilamatBytes(80, 55);
    const auto secondPkg = MakeDesc("Materials/UnlitColor.filamat", secondBytes, 21, 1, 1);

    // 1. Corrupt byte -> SHA-256 mismatch -> DataInvalid
    {
        Asset::ProjectContentDesc catalog{};
        JET_CHECK(Asset::SetProjectCatalog(nullptr, 0, nullptr, 0, &pkg, 1, catalog));
        MockMaterialByteSource io;
        auto corruptBytes = goodBytes;
        corruptBytes[13] ^= 0xFFu;
        io.files[pkg.path] = {corruptBytes, false, false};

        Asset::AssetSessionService service(&io, 400, &catalog);
        JET_CHECK(service.Initialize());
        Asset::AssetScope scope{};
        JET_CHECK(service.OpenScope(scope));
        auto access = service.Access(scope);
        Asset::AssetDemand demand{};
        JET_CHECK(access.RequestMaterialPackage(pkg.key, demand));
        JET_CHECK(service.Pump());
        Asset::MaterialPackageStatus status{};
        JET_CHECK(access.PollMaterialPackage(demand, status));
        JET_CHECK(status.state == Asset::AssetRequestState::Failed);
        JET_CHECK(status.result.Code() == Core::RuntimeResultCode::DataInvalid);
        JET_CHECK(status.bytes.data == nullptr && status.bytes.size == 0);
        JET_CHECK(service.Stats().allocatedBytes == service.Stats().metadataBytes);
        JET_CHECK(service.Shutdown());
    }

    // 2. Truncated bytes -> IoFailure
    {
        Asset::ProjectContentDesc catalog{};
        JET_CHECK(Asset::SetProjectCatalog(nullptr, 0, nullptr, 0, &pkg, 1, catalog));
        MockMaterialByteSource io;
        io.files[pkg.path] = {goodBytes, false, true};

        Asset::AssetSessionService service(&io, 401, &catalog);
        JET_CHECK(service.Initialize());
        Asset::AssetScope scope{};
        JET_CHECK(service.OpenScope(scope));
        auto access = service.Access(scope);
        Asset::AssetDemand demand{};
        JET_CHECK(access.RequestMaterialPackage(pkg.key, demand));
        JET_CHECK(service.Pump());
        Asset::MaterialPackageStatus status{};
        JET_CHECK(access.PollMaterialPackage(demand, status));
        JET_CHECK(status.state == Asset::AssetRequestState::Failed);
        JET_CHECK(status.result.Code() == Core::RuntimeResultCode::IoFailure);
        JET_CHECK(status.bytes.data == nullptr && status.bytes.size == 0);
        JET_CHECK(service.Stats().allocatedBytes == service.Stats().metadataBytes);
        JET_CHECK(service.Shutdown());
    }

    // 3. Budget enforcement (maxPayloadBytes & maxCpuBytes eviction)
    {
        std::array<Asset::CookedMaterialPackageDesc, 2> pkgs{pkg, secondPkg};
        Asset::ProjectContentDesc catalog{};
        JET_CHECK(
            Asset::SetProjectCatalog(nullptr, 0, nullptr, 0, pkgs.data(), pkgs.size(), catalog));
        MockMaterialByteSource io;
        io.files[pkg.path] = {goodBytes, false, false};
        io.files[secondPkg.path] = {secondBytes, false, false};

        Asset::AssetServiceLimits tinyLimit{};
        tinyLimit.content.validation.maxPayloadBytes = 64;
        Asset::AssetSessionService capped(&io, 402, &catalog, tinyLimit);
        JET_CHECK(capped.Initialize());
        Asset::AssetScope scope{};
        JET_CHECK(capped.OpenScope(scope));
        Asset::AssetDemand d{};
        JET_CHECK(capped.Access(scope).RequestMaterialPackage(pkg.key, d).Code() ==
                  Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(capped.Shutdown());

        // Allow metadata + exactly 1 allocation granule (64KB on Windows / 4KB on Android)
        Asset::AssetSessionService probe(&io, 403, &catalog);
        JET_CHECK(probe.Initialize());
        const auto metadataBytes = probe.Stats().metadataBytes;
        JET_CHECK(probe.OpenScope(scope));
        Asset::AssetDemand first{};
        JET_CHECK(probe.Access(scope).RequestMaterialPackage(pkg.key, first));
        const auto oneGranule = probe.Stats().allocatedBytes - metadataBytes;
        JET_CHECK(probe.Shutdown());

        Asset::AssetServiceLimits oneSlot{};
        oneSlot.content.maxCpuBytes = metadataBytes + oneGranule;
        Asset::AssetSessionService tight(&io, 404, &catalog, oneSlot);
        JET_CHECK(tight.Initialize());
        JET_CHECK(tight.OpenScope(scope));
        auto access = tight.Access(scope);
        Asset::AssetDemand d1{}, d2{};
        JET_CHECK(access.RequestMaterialPackage(pkg.key, d1));
        JET_CHECK(tight.Pump());
        JET_CHECK(access.RequestMaterialPackage(secondPkg.key, d2).Code() ==
                  Core::RuntimeResultCode::CapacityExceeded);
        JET_CHECK(access.ReleaseMaterialPackage(d1));
        JET_CHECK(access.RequestMaterialPackage(secondPkg.key, d2));
        JET_CHECK(tight.Pump());
        Asset::MaterialPackageStatus s2{};
        JET_CHECK(access.PollMaterialPackage(d2, s2) &&
                  s2.state == Asset::AssetRequestState::Ready);
        JET_CHECK(std::memcmp(s2.bytes.data, secondBytes.data(), secondBytes.size()) == 0);
        JET_CHECK(tight.Shutdown());
    }

    // 4. Deferred preparation worker path
    {
        Asset::ProjectContentDesc catalog{};
        JET_CHECK(Asset::SetProjectCatalog(nullptr, 0, nullptr, 0, &pkg, 1, catalog));
        MockMaterialByteSource io;
        io.files[pkg.path] = {goodBytes, false, false};
        Asset::AssetSessionService service(&io, 405, &catalog);
        JET_CHECK(service.Initialize());
        Asset::AssetScope scope{};
        JET_CHECK(service.OpenScope(scope));
        auto access = service.Access(scope);
        Asset::AssetDemand d{};
        JET_CHECK(access.RequestMaterialPackage(pkg.key, d));
        JET_CHECK(service.Pump(true));
        Asset::AssetSessionService::PreparationWork work;
        JET_CHECK(service.CapturePreparation(work));
        Asset::AssetSessionService::Prepare(work);
        JET_CHECK(service.ApplyPreparation(work));
        Asset::MaterialPackageStatus st{};
        JET_CHECK(access.PollMaterialPackage(d, st) && st.state == Asset::AssetRequestState::Ready);
        JET_CHECK(st.bytes.size == goodBytes.size());
        JET_CHECK(service.Shutdown());
    }
}

JET_TEST("MaterialPackage path validation and shader container serialization") {
    JET_CHECK(Asset::IsValidMaterialPackagePath("Materials/PbrStandard.jetshd"));
    JET_CHECK(Asset::IsValidMaterialPackagePath("Materials/UnlitColor.filamat"));
    JET_CHECK(!Asset::IsValidMaterialPackagePath("Materials/../bad.jetshd"));
    JET_CHECK(!Asset::IsValidMaterialPackagePath("Materials//bad.jetshd"));
    JET_CHECK(!Asset::IsValidMaterialPackagePath("Materials\\bad.jetshd"));
    JET_CHECK(!Asset::IsValidMaterialPackagePath("Other/bad.jetshd"));
    JET_CHECK(!Asset::IsValidMaterialPackagePath("Materials/bad.bin"));

    // b) EncodeShaderPackageContainer + SelectShaderBackendSlice
    {
        auto makeTag = [](char a, char b, char c, char d) -> std::uint32_t {
            return static_cast<std::uint32_t>(static_cast<std::uint8_t>(a)) |
                   (static_cast<std::uint32_t>(static_cast<std::uint8_t>(b)) << 8u) |
                   (static_cast<std::uint32_t>(static_cast<std::uint8_t>(c)) << 16u) |
                   (static_cast<std::uint32_t>(static_cast<std::uint8_t>(d)) << 24u);
        };
        const std::uint32_t kFila = makeTag('F', 'I', 'L', 'A');
        const std::uint32_t kSpv1 = makeTag('S', 'P', 'V', '1');
        const std::uint32_t kDxil = makeTag('D', 'X', 'I', 'L');

        const std::vector<std::uint8_t> filaPayload = {0x11, 0x22, 0x33, 0x44, 0x55};
        const std::vector<std::uint8_t> spvPayload = {0xAA, 0xBB, 0xCC};
        const Asset::ShaderBackendChunkInput chunks[2] = {
            {kFila, filaPayload.data(), filaPayload.size()},
            {kSpv1, spvPayload.data(), spvPayload.size()},
        };

        std::vector<std::uint8_t> container;
        JET_CHECK(Asset::EncodeShaderPackageContainer(chunks, 2, container));
        JET_CHECK(container.size() == 16 + 2 * 16 + filaPayload.size() + spvPayload.size());

        // Select FILA
        Asset::ShaderBackendSlice slice{};
        JET_CHECK(Asset::SelectShaderBackendSlice(container.data(), container.size(), kFila, slice));
        JET_CHECK(slice.backendTag == kFila);
        JET_CHECK(slice.byteSize == filaPayload.size());
        JET_CHECK(std::memcmp(slice.bytes, filaPayload.data(), filaPayload.size()) == 0);

        // Select SPV1
        slice = {};
        JET_CHECK(Asset::SelectShaderBackendSlice(container.data(), container.size(), kSpv1, slice));
        JET_CHECK(slice.backendTag == kSpv1);
        JET_CHECK(slice.byteSize == spvPayload.size());
        JET_CHECK(std::memcmp(slice.bytes, spvPayload.data(), spvPayload.size()) == 0);

        // Request missing DXIL -> Unsupported
        auto missingRes = Asset::SelectShaderBackendSlice(container.data(), container.size(), kDxil, slice);
        JET_CHECK(!missingRes && missingRes.Code() == Core::RuntimeResultCode::Unsupported);

        // Truncated container -> DataInvalid
        auto truncRes = Asset::SelectShaderBackendSlice(container.data(), container.size() - 2, kFila, slice);
        JET_CHECK(!truncRes && truncRes.Code() == Core::RuntimeResultCode::DataInvalid);

        // Duplicate backendTag rejected
        const Asset::ShaderBackendChunkInput dupChunks[2] = {
            {kFila, filaPayload.data(), filaPayload.size()},
            {kFila, spvPayload.data(), spvPayload.size()},
        };
        std::vector<std::uint8_t> badContainer;
        JET_CHECK(!Asset::EncodeShaderPackageContainer(dupChunks, 2, badContainer));

        // Legacy raw .filamat ("SREV_TAM") fallback
        const std::vector<std::uint8_t> rawFilamat = {'S', 'R', 'E', 'V', '_', 'T', 'A', 'M', 0x01, 0x02};
        slice = {};
        JET_CHECK(Asset::SelectShaderBackendSlice(rawFilamat.data(), rawFilamat.size(), kFila, slice));
        JET_CHECK(slice.backendTag == kFila);
        JET_CHECK(slice.bytes == rawFilamat.data() && slice.byteSize == rawFilamat.size());

        auto nonFilaRaw = Asset::SelectShaderBackendSlice(rawFilamat.data(), rawFilamat.size(), kSpv1, slice);
        JET_CHECK(!nonFilaRaw && nonFilaRaw.Code() == Core::RuntimeResultCode::Unsupported);
    }
}
