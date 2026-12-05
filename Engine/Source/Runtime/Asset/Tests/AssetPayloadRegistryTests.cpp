#include "AssetPayloadRegistry.h"
#include "AssetTypeId.h"
#include "CookedPayload.h"
#include "TestFramework.h"
#include <array>
#include <cstring>
#include <vector>

namespace {
using namespace JetEngine;

void Write32(std::uint8_t* dst, std::uint32_t value) noexcept {
    dst[0] = static_cast<std::uint8_t>(value & 0xFFu);
    dst[1] = static_cast<std::uint8_t>((value >> 8u) & 0xFFu);
    dst[2] = static_cast<std::uint8_t>((value >> 16u) & 0xFFu);
    dst[3] = static_cast<std::uint8_t>((value >> 24u) & 0xFFu);
}

void Write64(std::uint8_t* dst, std::uint64_t value) noexcept {
    Write32(dst, static_cast<std::uint32_t>(value & 0xFFFFFFFFu));
    Write32(dst + 4, static_cast<std::uint32_t>((value >> 32u) & 0xFFFFFFFFu));
}

Core::RuntimeResult ValidateDummyCustomPayload(const Asset::CookedPayloadView& view,
                                               const Asset::CookedValidationLimits&) {
    if (view.chunkCount != 1 || view.chunks[0].tag != 0x41554431u || view.chunks[0].length != 4) {
        return Core::RuntimeResult::Failure(Core::RuntimeResultCode::DataInvalid,
                                            "Asset.Cooked.Custom", "Invalid custom payload.",
                                            Core::RuntimeResultSeverity::Recoverable);
    }
    return Core::RuntimeResult::Success();
}

} // namespace

JET_TEST("AssetTypeId_BidirectionalMapping") {
    using namespace JetEngine::Asset;
    constexpr AssetKind kinds[] = {AssetKind::Mesh,          AssetKind::Texture,
                                   AssetKind::Material,      AssetKind::WorldDocument,
                                   AssetKind::LevelDocument, AssetKind::ModelDocument,
                                   AssetKind::Environment};
    for (AssetKind kind : kinds) {
        const AssetTypeId typeId = ToAssetTypeId(kind);
        JET_CHECK(typeId.IsValid());
        AssetKind roundTrip = AssetKind::Mesh;
        JET_CHECK(FromAssetTypeId(typeId, roundTrip));
        JET_CHECK(roundTrip == kind);
    }
    AssetKind unused = AssetKind::Mesh;
    JET_CHECK(!FromAssetTypeId(AssetTypeId{}, unused));
    JET_CHECK(!FromAssetTypeId(MakeAssetTypeId('A', 'U', 'D', 'I'), unused));
}

JET_TEST("AssetPayloadRegistry_RegisterLookupAndBounds") {
    using namespace JetEngine::Asset;
    AssetPayloadRegistry registry;
    JET_CHECK(registry.Count() == 0);

    // Reject invalid typeId or null validator
    JET_CHECK(!registry.Register(AssetTypeId{}, &ValidateDummyCustomPayload));
    JET_CHECK(!registry.Register(MakeAssetTypeId('A', 'U', 'D', 'I'), nullptr));

    // Register up to kMaxAssetTypes
    for (std::size_t i = 0; i < kMaxAssetTypes; ++i) {
        const AssetTypeId tid{0x41410000u + static_cast<std::uint32_t>(i)};
        JET_CHECK(registry.Register(tid, &ValidateDummyCustomPayload));
        JET_CHECK(registry.Contains(tid));
        JET_CHECK(registry.Find(tid) == &ValidateDummyCustomPayload);
    }
    JET_CHECK(registry.Count() == kMaxAssetTypes);

    // Reject duplicate and capacity overflow
    JET_CHECK(!registry.Register(AssetTypeId{0x41410000u}, &ValidateDummyCustomPayload));
    const auto overflow = registry.Register(MakeAssetTypeId('O', 'V', 'F', 'L'),
                                            &ValidateDummyCustomPayload);
    JET_CHECK(!overflow);
    JET_CHECK(overflow.Code() == JetEngine::Core::RuntimeResultCode::CapacityExceeded);

    registry.Clear();
    JET_CHECK(registry.Count() == 0);
}

JET_TEST("AssetPayloadRegistry_DefaultBuiltInsAndCustomValidation") {
    using namespace JetEngine::Asset;
    const auto& defaults = DefaultAssetPayloadRegistry();
    JET_CHECK(defaults.Contains(kAssetTypeMesh));
    JET_CHECK(defaults.Contains(kAssetTypeTexture));
    JET_CHECK(defaults.Contains(kAssetTypeMaterial));
    JET_CHECK(defaults.Contains(kAssetTypeWorldDoc));
    JET_CHECK(defaults.Contains(kAssetTypeLevelDoc));
    JET_CHECK(defaults.Contains(kAssetTypeModelDoc));
    JET_CHECK(defaults.Contains(kAssetTypeEnvironment));

    // Validate a custom JETCOOK3 payload via a custom registry
    constexpr AssetTypeId kAudioType = MakeAssetTypeId('A', 'U', 'D', 'I');
    AssetPayloadRegistry customRegistry;
    JET_CHECK(customRegistry.Register(kAudioType, &ValidateDummyCustomPayload));

    std::vector<std::uint8_t> buf(96 + 32 + 4, 0);
    std::memcpy(buf.data(), "JETCOOK3", 8);
    Write32(buf.data() + 8, kCookedEnvelopeVersion3);
    Write32(buf.data() + 12, 96);
    AssetId assetId{};
    assetId.bytes[0] = 0x42;
    ContentKey contentKey{};
    contentKey.bytes[0] = 0x77;
    std::memcpy(buf.data() + 16, assetId.bytes.data(), 16);
    std::memcpy(buf.data() + 32, contentKey.bytes.data(), 32);
    Write64(buf.data() + 64, buf.size());
    Write64(buf.data() + 72, 96);
    Write32(buf.data() + 80, 1);
    Write32(buf.data() + 84, kAudioType.value);
    Write64(buf.data() + 88, 0);

    // Chunk 0 descriptor
    Write32(buf.data() + 96 + 0, 0x41554431u);
    Write32(buf.data() + 96 + 4, 1);
    Write64(buf.data() + 96 + 8, 96 + 32);
    Write64(buf.data() + 96 + 16, 4);
    Write32(buf.data() + 96 + 24, 4);
    Write32(buf.data() + 96 + 28, 0);
    buf[128] = 1;
    buf[129] = 2;
    buf[130] = 3;
    buf[131] = 4;

    CookedPayloadDesc desc{};
    desc.id = assetId;
    desc.key = contentKey;
    desc.digest = ComputeSha256({buf.data(), buf.size()});
    desc.byteSize = buf.size();
    desc.typeId = kAudioType;

    CookedPayloadView view{};
    const auto ok = ValidateCookedPayload({buf.data(), buf.size()}, desc, {}, customRegistry, view);
    JET_CHECK(ok);
    JET_CHECK(view.descriptor.typeId == kAudioType);

    // Unregistered type in default registry must fail
    CookedPayloadView rejected{};
    const auto fail = ValidateCookedPayload({buf.data(), buf.size()}, desc, {}, defaults, rejected);
    JET_CHECK(!fail);
}

JET_TEST("AssetPayloadRegistry_TypeTraitsAndDependencies") {
    using namespace JetEngine::Asset;
    const auto& defaults = DefaultAssetPayloadRegistry();
    
    // Test FindTypeIdByExtension
    JET_CHECK(defaults.FindTypeIdByExtension(".jetmesh") == kAssetTypeMesh);
    JET_CHECK(defaults.FindTypeIdByExtension(".jettex") == kAssetTypeTexture);
    JET_CHECK(defaults.FindTypeIdByExtension(".jetmat") == kAssetTypeMaterial);
    JET_CHECK(defaults.FindTypeIdByExtension(".jetworld") == kAssetTypeWorldDoc);
    JET_CHECK(defaults.FindTypeIdByExtension(".jetlevel") == kAssetTypeLevelDoc);
    JET_CHECK(defaults.FindTypeIdByExtension(".jetmodel") == kAssetTypeModelDoc);
    JET_CHECK(defaults.FindTypeIdByExtension(".jetenv") == kAssetTypeEnvironment);
    JET_CHECK(!defaults.FindTypeIdByExtension(".unknown").IsValid());

    // Test IsDependencyAllowed
    JET_CHECK(defaults.IsDependencyAllowed(kAssetTypeMesh, kAssetTypeMaterial));
    JET_CHECK(!defaults.IsDependencyAllowed(kAssetTypeMesh, kAssetTypeTexture));
    JET_CHECK(defaults.IsDependencyAllowed(kAssetTypeWorldDoc, kAssetTypeLevelDoc));
    JET_CHECK(!defaults.IsDependencyAllowed(kAssetTypeWorldDoc, kAssetTypeMesh));
    JET_CHECK(defaults.IsDependencyAllowed(kAssetTypeLevelDoc, kAssetTypeMesh));
    JET_CHECK(!defaults.IsDependencyAllowed(kAssetTypeLevelDoc, kAssetTypeWorldDoc));
    JET_CHECK(defaults.IsDependencyAllowed(kAssetTypeModelDoc, kAssetTypeMesh));
    JET_CHECK(defaults.IsDependencyAllowed(kAssetTypeModelDoc, kAssetTypeMaterial));
    JET_CHECK(!defaults.IsDependencyAllowed(kAssetTypeModelDoc, kAssetTypeTexture));
}
