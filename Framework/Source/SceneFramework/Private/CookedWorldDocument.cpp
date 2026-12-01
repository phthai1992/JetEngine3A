#include "WorldDocument.h"
#include "DocumentValidation.h"
#include "ViewMatrices.h"
namespace JetEngine::SceneFramework {
Core::RuntimeResult DecodeWorldDocument(WorldValue value, WorldDocument& out) {
    using namespace Detail;
    std::int64_t schema = 0;
    if (value.Get("version").Integer(schema) && schema != 1)
        return DocumentError("World unsupported schema version " + std::to_string(schema),
                             Core::RuntimeResultCode::Unsupported);
    WorldDocument next;
    std::string_view format, name;
    if (!Fields(value, {"format", "version", "name", "persistentLevel"}, {"levels", "viewpoint"}) ||
        !value.Get("format").String(format) || format != "jetworld" ||
        !Version(value.Get("version")) || !Text(value.Get("name"), name, 128) ||
        !Id(value.Get("persistentLevel"), next.levels[0].asset))
        return DocumentError("World root format/version/name/persistentLevel");
    next.nameBytes = static_cast<std::uint32_t>(name.size());
    std::memcpy(next.name.data(), name.data(), name.size());
    std::strcpy(next.levels[0].key.data(), "persistent");
    next.levels[0].initial = true;
    next.count = 1;
    auto levels = value.Get("levels");
    if (levels && levels.Kind() != WorldValueKind::Array)
        return DocumentError("World levels array");
    if (levels.Size() > 15)
        return DocumentError("World <=16 slots", Core::RuntimeResultCode::CapacityExceeded);
    unsigned required = 1;
    for (std::uint32_t i = 0; i < levels.Size(); ++i) {
        auto slot = levels.At(i);
        std::string_view key, start;
        auto& dest = next.levels[next.count];
        if (!Fields(slot, {"key", "asset", "startup"}) || !Text(slot.Get("key"), key, 64) ||
            !Key(key) || key == "persistent" || !Id(slot.Get("asset"), dest.asset) ||
            !slot.Get("startup").String(start) || (start != "active" && start != "unloaded"))
            return DocumentError("World levels key/asset/startup");
        for (std::uint32_t k = 0; k < next.count; ++k)
            if (key == next.levels[k].key.data() || dest.asset == next.levels[k].asset)
                return DocumentError("World duplicate slot or Level AssetId");
        std::memcpy(dest.key.data(), key.data(), key.size());
        dest.initial = start == "active";
        if (dest.initial && ++required > 4)
            return DocumentError("World <=4 required initial Levels",
                                 Core::RuntimeResultCode::CapacityExceeded);
        ++next.count;
    }
    if (auto viewpoint = value.Get("viewpoint")) {
        auto& vp = next.viewpoint;
        std::string_view key;
        if (!Fields(viewpoint,
                    {"level", "object", "verticalFovRadians", "nearPlane", "farPlane"}) ||
            !Text(viewpoint.Get("level"), key, 64) || !Id(viewpoint.Get("object"), vp.object) ||
            !Float(viewpoint.Get("verticalFovRadians"), vp.verticalFovRadians) ||
            !Float(viewpoint.Get("nearPlane"), vp.nearPlane) ||
            !Float(viewpoint.Get("farPlane"), vp.farPlane) || vp.verticalFovRadians <= 0 ||
            vp.verticalFovRadians >= 3.14159265f || vp.nearPlane <= 0 ||
            vp.farPlane <= vp.nearPlane)
            return DocumentError("World viewpoint projection/object");
        vp.slot = next.count;
        for (std::uint32_t i = 0; i < next.count; ++i)
            if (key == next.levels[i].key.data())
                vp.slot = i;
        if (vp.slot == next.count || !next.levels[vp.slot].initial)
            return DocumentError("World viewpoint requires an initial Level");
        auto projection = Math::Mat4::Identity();
        auto checked = RenderCore::TryMakePerspective(vp.verticalFovRadians, 1, vp.nearPlane,
                                                      vp.farPlane, projection);
        if (!checked)
            return DocumentError("World viewpoint projection matrix");
        vp.present = true;
    }
    out = next;
    return Core::RuntimeResult::Success();
}
Core::RuntimeResult DecodeCookedWorld(const Asset::CookedPayloadView& candidate,
                                      const Asset::ProjectContentDesc& catalog,
                                      WorldDocument& out) {
    Asset::CookedPayloadView payload;
    auto verified = Detail::CheckedPayload(candidate, Asset::AssetKind::WorldDocument, payload);
    if (!verified)
        return verified;
    if (payload.descriptor.kind != Asset::AssetKind::WorldDocument || payload.chunkCount != 2)
        return DocumentError("World envelope kind/chunks");
    auto c = payload.chunks[0];
    WorldValue value;
    auto result = DecodeWorldValue(
        {payload.bytes.data + c.offset, static_cast<std::size_t>(c.length)}, value);
    if (!result)
        return result;
    WorldDocument next;
    result = DecodeWorldDocument(value, next);
    if (!result)
        return result;
    std::array<Asset::AssetId, 16> deps{};
    for (std::uint32_t i = 0; i < next.count; ++i)
        deps[i] = next.levels[i].asset;
    result = Detail::ExactDependencies(payload, catalog, deps.data(), next.count,
                                       Asset::AssetKind::LevelDocument);
    if (result)
        out = next;
    return result;
}
}
