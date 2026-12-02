#pragma once
#include "MeshSections.h"
#include "WorldTypeRegistry.h"
namespace JetEngine::SceneFramework::Host {
using MeshSectionsVisitor = Core::RuntimeResult (*)(void* ctx, const Asset::MeshSectionsView&);
using MeshSectionsProvider = Core::RuntimeResult (*)(void* user, const Asset::AssetId& meshId,
                                                     void* ctx, MeshSectionsVisitor visit);
using CookedPayloadVisitor = Core::RuntimeResult (*)(void* ctx, const Asset::CookedPayloadView&);
using CookedPayloadProvider = Core::RuntimeResult (*)(void* user, const Asset::AssetId& id,
                                                      Asset::AssetKind expectedKind, void* ctx,
                                                      CookedPayloadVisitor visit);
// Pure owner-thread preflight shares production PreparedLevel validation and
// charged storage. Retains no configuration, constructs no gameplay, preserves
// output on failure. Catalog/registry/pool are call borrows.
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView&,
                                         const Asset::ProjectContentDesc&, const WorldTypeRegistry&,
                                         PlanPool&, const GameFramework::PlayLimits&,
                                         GameFramework::CompositionRequirements&);
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView&,
                                         const Asset::ProjectContentDesc&, const WorldTypeRegistry&,
                                         PlanPool&, const GameFramework::PlayLimits&,
                                         GameFramework::CompositionRequirements&,
                                         MeshSectionsProvider, void* user);
Core::RuntimeResult PreflightCookedLevel(const Asset::CookedPayloadView&,
                                         const Asset::ProjectContentDesc&, const WorldTypeRegistry&,
                                         PlanPool&, const GameFramework::PlayLimits&,
                                         GameFramework::CompositionRequirements&,
                                         MeshSectionsProvider, void* user, CookedPayloadProvider,
                                         void* assetUser);
}
// Filesystem implementation is available only to explicit host tool targets.
#if defined(JETENGINE_HOST_CONTENT_CHECK)
#include "SceneComponent.h"
#include "WorldDocument.h"
#include "ViewMatrices.h"
#include "EntityTransform.h"
#include <fstream>
#include <vector>
#include <array>
#include <algorithm>
#include <iostream>
#include <cstdlib>
#include <set>
namespace JetEngine::SceneFramework::Host {
// Host-only binary/catalog preflight. Uses the production semantic decoder and
// codec registry; never invokes a registered gameplay construction function.
inline Core::RuntimeResult CheckCookedContent(const std::string& root,
                                              const WorldTypeRegistry& registry,
                                              bool levelRootsOnly = false) {
    std::vector<Asset::CookedFileDesc> files;
    std::vector<std::string> paths;
    std::array<Asset::CookedShaderVariant, Asset::kMaxShaderVariants> shaders{};
    std::set<std::array<std::uint8_t, 16>> seenIds;
    std::size_t count = 0, shaderCount = 0;
    std::ifstream index(root + "/index.txt");
    std::string path, id, key, digest;
    unsigned kind;
    std::uint64_t bytes;
    if (!index)
        return DocumentError("Content checker index missing", Core::RuntimeResultCode::NotFound);
    while (index >> path >> kind >> id >> key >> digest >> bytes) {
        if (count >= Asset::kMaxProjectCatalogAssets || !Asset::IsPortableCookedPath(path.c_str()))
            return DocumentError("Content checker catalog bounds");
        Asset::CookedFileDesc file{};
        file.payload.kind = static_cast<Asset::AssetKind>(kind);
        file.payload.byteSize = bytes;
        if (!Asset::TryParseAssetId(id, file.payload.id) ||
            !Asset::TryParseContentKey(key, file.payload.key) ||
            !Asset::TryParseContentKey(digest, file.payload.digest))
            return DocumentError("Content checker catalog identity");
        if (!seenIds.insert(file.payload.id.bytes).second)
            return DocumentError("Content checker duplicate AssetId");
        paths.push_back(std::move(path));
        files.push_back(file);
        ++count;
    }
    for (std::size_t i = 0; i < count; ++i)
        files[i].path = paths[i].c_str();
    auto read = [&](std::size_t n, std::vector<std::uint8_t>& storage,
                    Asset::CookedPayloadView& view) {
        const auto& d = files[n].payload;
        if (d.byteSize > Asset::CookedValidationLimits{}.maxPayloadBytes ||
            ((d.kind == Asset::AssetKind::WorldDocument ||
              d.kind == Asset::AssetKind::LevelDocument) &&
             d.byteSize > 1024 * 1024))
            return DocumentError("Content checker payload cap",
                                 Core::RuntimeResultCode::CapacityExceeded);
        std::ifstream input(root + "/" + paths[n], std::ios::binary | std::ios::ate);
        if (!input || input.tellg() != static_cast<std::streamoff>(d.byteSize))
            return DocumentError("Content checker missing/stale bytes");
        input.seekg(0);
        storage.resize(static_cast<std::size_t>(d.byteSize));
        input.read(reinterpret_cast<char*>(storage.data()),
                   static_cast<std::streamsize>(storage.size()));
        if (!input)
            return DocumentError("Content checker IO", Core::RuntimeResultCode::IoFailure);
        return Asset::ValidateCookedPayload({storage.data(), storage.size()}, d, {}, view);
    };
    for (std::size_t i = 0; i < count; ++i)
        if (files[i].payload.kind == Asset::AssetKind::Material) {
            std::vector<std::uint8_t> data;
            Asset::CookedPayloadView view;
            auto r = read(i, data, view);
            if (!r)
                return r;
            auto* row = data.data() + view.chunks[0].offset;
            Asset::ContentKey shader;
            std::copy_n(row + 16, 32, shader.bytes.begin());
            bool exists = false;
            for (std::size_t j = 0; j < shaderCount; ++j)
                exists |= shaders[j].key == shader;
            if (exists)
                continue;
            if (shaderCount == Asset::kMaxShaderVariants)
                return DocumentError("Content checker shader cap");
            auto& entry = shaders[shaderCount++];
            entry.key = shader;
            entry.variant = row[8];
            entry.layoutKey = entry.variant;
            entry.vertex = entry.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
            entry.fragment = entry.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
        }
    Asset::ProjectContentDesc catalog;
    auto r = Asset::SetProjectCatalog(files.data(), count, shaders.data(), shaderCount, catalog);
    if (!r)
        return r;
    auto poolBytes = std::make_unique<std::uint8_t[]>(4 * 1024 * 1024);
    PlanPool pool({poolBytes.get(), 4 * 1024 * 1024});
    unsigned levels = 0, worlds = 0, objects = 0, components = 0;
    struct LevelInfo {
        Asset::AssetId id{};
        std::uint32_t count = 0, components = 0;
        std::uint64_t native = 0;
        std::array<Asset::AssetId, 2048> locals{};
        std::array<bool, 2048> invertible{};
    };
    auto levelInfo = std::make_unique<LevelInfo[]>(64);
    struct MeshReadState {
        const std::string& root;
        const Asset::CookedFileDesc* files;
        std::size_t count;
    };
    MeshReadState meshReadState{root, files.data(), count};
    auto meshProvider = +[](void* user, const Asset::AssetId& meshId, void* ctx,
                            MeshSectionsVisitor visit) -> Core::RuntimeResult {
        auto* s = static_cast<const MeshReadState*>(user);
        for (std::size_t k = 0; k < s->count; ++k) {
            const auto& d = s->files[k].payload;
            if (d.id != meshId)
                continue;
            if (d.kind != Asset::AssetKind::Mesh)
                return DocumentError("Content checker sectioned mesh kind");
            if (d.byteSize > Asset::CookedValidationLimits{}.maxPayloadBytes)
                return DocumentError("Content checker mesh cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
            std::ifstream in(s->root + "/" + s->files[k].path, std::ios::binary | std::ios::ate);
            if (!in || in.tellg() != static_cast<std::streamoff>(d.byteSize))
                return DocumentError("Content checker missing/stale mesh bytes");
            in.seekg(0);
            std::vector<std::uint8_t> bytes(static_cast<std::size_t>(d.byteSize));
            if (!bytes.empty() && !in.read(reinterpret_cast<char*>(bytes.data()),
                                           static_cast<std::streamsize>(bytes.size())))
                return DocumentError("Content checker mesh IO", Core::RuntimeResultCode::IoFailure);
            Asset::CookedPayloadView view;
            auto r = Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, d, {}, view);
            if (!r)
                return r;
            Asset::MeshSectionsView sections;
            r = Asset::DecodeMeshSections(view, sections);
            if (!r)
                return r;
            return visit(ctx, sections);
        }
        return DocumentError("Content checker missing sectioned mesh");
    };
    auto assetProvider =
        +[](void* user, const Asset::AssetId& assetId, Asset::AssetKind expectedKind, void* ctx,
            CookedPayloadVisitor visit) -> Core::RuntimeResult {
        auto* s = static_cast<const MeshReadState*>(user);
        for (std::size_t k = 0; k < s->count; ++k) {
            const auto& d = s->files[k].payload;
            if (d.id != assetId)
                continue;
            if (d.kind != expectedKind)
                return DocumentError("Content checker asset kind mismatch");
            if (d.byteSize > Asset::CookedValidationLimits{}.maxPayloadBytes)
                return DocumentError("Content checker asset cap",
                                     Core::RuntimeResultCode::CapacityExceeded);
            std::ifstream in(s->root + "/" + s->files[k].path, std::ios::binary | std::ios::ate);
            if (!in || in.tellg() != static_cast<std::streamoff>(d.byteSize))
                return DocumentError("Content checker missing/stale asset bytes");
            in.seekg(0);
            std::vector<std::uint8_t> bytes(static_cast<std::size_t>(d.byteSize));
            if (!bytes.empty() && !in.read(reinterpret_cast<char*>(bytes.data()),
                                           static_cast<std::streamsize>(bytes.size())))
                return DocumentError("Content checker asset IO",
                                     Core::RuntimeResultCode::IoFailure);
            Asset::CookedPayloadView view;
            auto r = Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, d, {}, view);
            if (!r)
                return r;
            return visit(ctx, view);
        }
        return DocumentError("Content checker missing asset payload");
    };
    for (std::size_t i = 0; i < count; ++i) {
        std::vector<std::uint8_t> data;
        Asset::CookedPayloadView view;
        r = read(i, data, view);
        if (!r)
            return r;
        if (files[i].payload.kind != Asset::AssetKind::LevelDocument)
            continue;
        if (levels == 64)
            return DocumentError("Content checker Level bound");
        LevelDocument level;
        r = DecodeCookedLevel(view, catalog, level);
        if (!r)
            return r;
        GameFramework::CompositionRequirements requirements;
        GameFramework::PlayLimits limits;
        r = PreflightCookedLevel(view, catalog, registry, pool, limits, requirements, meshProvider,
                                 &meshReadState, assetProvider, &meshReadState);
        if (!r)
            return r;
        auto& info = levelInfo[levels++];
        info.id = files[i].payload.id;
        info.count = level.objects.Size();
        info.components = requirements.owners + requirements.components;
        info.native = requirements.ownerBytes + requirements.componentBytes +
                      requirements.owners * sizeof(GameFramework::SceneComponent);
        components += requirements.components;
        if (info.count > 2048)
            return DocumentError("Content checker object limit",
                                 Core::RuntimeResultCode::CapacityExceeded);
        for (unsigned n = 0; n < level.objects.Size(); ++n) {
            LevelObject object;
            r = DecodeLevelObject(level.objects.At(n), object, level.semanticVersion);
            if (!r)
                return r;
            info.locals[n] = object.localId;
            Math::Mat4 inverse = Math::Mat4::Identity();
            info.invertible[n] = bool(RenderCore::TryMakeViewFromWorld(
                World::ToWorldMatrix(object.spawn.transform), inverse));
            ++objects;
        }
    }
    for (std::size_t i = 0; i < count; ++i)
        if (files[i].payload.kind == Asset::AssetKind::WorldDocument) {
            std::vector<std::uint8_t> data;
            Asset::CookedPayloadView view;
            r = read(i, data, view);
            if (!r)
                return r;
            WorldDocument world;
            r = DecodeCookedWorld(view, catalog, world);
            if (!r)
                return r;
            ++worlds;
            std::uint64_t native = 0;
            unsigned total = 0, totalComponents = 0, required = 0;
            for (unsigned s = 0; s < world.count; ++s)
                if (world.levels[s].initial) {
                    ++required;
                    auto found =
                        std::find_if(levelInfo.get(), levelInfo.get() + levels,
                                     [&](const auto& l) { return l.id == world.levels[s].asset; });
                    if (found == levelInfo.get() + levels)
                        return DocumentError("Content checker required Level missing");
                    total += found->count;
                    totalComponents += found->components;
                    native += found->native;
                    if (world.viewpoint.present && world.viewpoint.slot == s &&
                        std::find(found->locals.begin(), found->locals.begin() + found->count,
                                  world.viewpoint.object) == found->locals.begin() + found->count)
                        return DocumentError("Content checker viewpoint local UUID missing");
                    if (world.viewpoint.present && world.viewpoint.slot == s) {
                        auto position =
                            std::find(found->locals.begin(), found->locals.begin() + found->count,
                                      world.viewpoint.object) -
                            found->locals.begin();
                        if (!found->invertible[position])
                            return DocumentError("Content checker singular viewpoint");
                    }
                }
            if (required > 4 || total > 2048 || totalComponents > 8192 || native > 8 * 1024 * 1024)
                return DocumentError("Content checker World aggregate admission",
                                     Core::RuntimeResultCode::CapacityExceeded);
        }
    // Every included Level may be selected as a main screen. Only its direct
    // required set contributes; additive opening metadata is not recursive.
    for (std::size_t i = 0; i < count; ++i)
        if (files[i].payload.kind == Asset::AssetKind::LevelDocument) {
            std::vector<std::uint8_t> data;
            Asset::CookedPayloadView view;
            r = read(i, data, view);
            if (!r)
                return r;
            LevelDocument main;
            r = DecodeCookedLevel(view, catalog, main);
            if (!r)
                return r;
            auto own =
                std::find_if(levelInfo.get(), levelInfo.get() + levels,
                             [&](const auto& info) { return info.id == files[i].payload.id; });
            if (own == levelInfo.get() + levels)
                return DocumentError("Content checker main Level missing");
            std::uint64_t native = own->native;
            unsigned total = own->count, totalComponents = own->components;
            for (unsigned j = 0; j < main.initialStreamingCount; ++j) {
                auto found =
                    std::find_if(levelInfo.get(), levelInfo.get() + levels, [&](const auto& info) {
                        return info.id == main.initialStreamingLevels[j];
                    });
                if (found == levelInfo.get() + levels)
                    return DocumentError("Content checker initial Level missing");
                native += found->native;
                total += found->count;
                totalComponents += found->components;
            }
            if (total > 2048 || totalComponents > 8192 || native > 8 * 1024 * 1024)
                return DocumentError("Content checker Level opening aggregate admission",
                                     Core::RuntimeResultCode::CapacityExceeded);
        }
    if (levelRootsOnly && worlds)
        return DocumentError("Level-root checker rejects cooked World wrappers");
    if (!levels || pool.UsedBytes())
        return DocumentError("Content checker empty or retained configuration");
    std::cout << "[PASS] real-codec cooked preflight;worlds=" << worlds << ";levels=" << levels
              << ";objects=" << objects << ";components=" << components << ";catalog=" << count
              << ";planPeak=" << pool.PeakBytes() << ";gameplayConstructors=0\n1/1 tests passed\n";
    return Core::RuntimeResult::Success();
}
}

#endif // JETENGINE_HOST_CONTENT_CHECK
