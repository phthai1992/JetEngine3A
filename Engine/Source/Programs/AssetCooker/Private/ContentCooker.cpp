#include "ContentCooker.h"

#include "AssetCookerRegistry.h"
#include "CookedEnvelopeWriter.h"
#include "ImportCommon.h"
#include "ProjectContent.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace JetEngine::AssetCooker {

namespace A = JetEngine::Asset;
namespace fs = std::filesystem;

Core::RuntimeResult CookContext::EnsureVariantKey(std::uint32_t variantId,
                                                  Asset::ContentKey& outKey) {
    const auto it = variantMaterialKey.find(variantId);
    if (it != variantMaterialKey.end()) {
        outKey = it->second;
        return Core::RuntimeResult::Success();
    }
    const std::string variantName = VariantNameForId(variantId);
    if (variantName.empty()) {
        return Fail(Core::RuntimeResultCode::InvalidArgument, "Unsupported material variant.");
    }
    Asset::ContentKey key{};
    if (!options->materialRoot.empty()) {
        CookedMaterialPackageRecord pkg{};
        Bytes filamatBytes;
        if (const auto r = LoadCompiledMaterialPackage(options->materialRoot, options->platform,
                                                       variantId, pkg, filamatBytes);
            !r) {
            return r;
        }
        key = pkg.key;
        emittedPackages.emplace(variantId, std::move(pkg));
        emittedPackageBytes.emplace(variantId, std::move(filamatBytes));
    } else {
        if (const auto r =
                ComputeShaderMaterialKey(options->shaderRoot, options->platform, variantId, key);
            !r) {
            return r;
        }
    }
    if (!options->shaderRoot.empty() && variantId <= 2u) {
        emittedShaders.emplace(variantId, CookedShaderRecord{key, variantId, 1u, variantId,
                                                             variantName + ".vert",
                                                             variantName + ".frag"});
    }
    variantMaterialKey.emplace(variantId, key);
    outKey = key;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CookProjectContent(const CookContentOptions& options,
                                       const AssetCookerRegistry& registry,
                                       CookContentReport& outReport) {
    if (options.platform != "Windows" && options.platform != "Android") {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Unsupported target platform (expected Windows or Android).");
    }
    if (!options.profile.empty() && options.profile != "Desktop" && options.profile != "Mobile") {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Unsupported target profile (expected Desktop or Mobile).");
    }
    if (options.projectRoot.empty() || options.outputDir.empty()) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "projectRoot and outputDir are required.");
    }
    if (options.materialRoot.empty() && options.shaderRoot.empty()) {
        return Fail(Core::RuntimeResultCode::InvalidArgument,
                    "Either --material-root or --shader-root is required.");
    }

    std::error_code ec;
    const fs::path projectRoot = fs::weakly_canonical(options.projectRoot, ec);
    if (ec || !fs::is_directory(projectRoot)) {
        return Fail(Core::RuntimeResultCode::NotFound, "Project root directory does not exist.");
    }
    const fs::path contentDir = projectRoot / "Content";
    if (!fs::is_directory(contentDir)) {
        return Fail(Core::RuntimeResultCode::NotFound,
                    "Project Content/ directory does not exist.");
    }

    // 1. Discover files whose extension is registered with a cooker handler under Content/
    std::map<std::string, std::vector<std::string>> buckets;
    std::set<std::string> seenFoldedPaths;

    for (const auto& entry : fs::recursive_directory_iterator(contentDir, ec)) {
        if (ec) {
            return Fail(Core::RuntimeResultCode::IoFailure,
                        "Failed to traverse Content/ directory.");
        }
        if (entry.is_symlink(ec)) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Symlinks under Content/ are forbidden.");
        }
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        const std::string ext = entry.path().extension().string();
        if (!registry.FindByExtension(ext)) {
            // Ignore .jetlevel, .jetmodel, .jetworld, raw .glb/.gltf/.png/.jpg/.hdr/.exr, etc.
            continue;
        }
        const std::string relPath =
            NormalizeSlashes(entry.path().lexically_relative(projectRoot).generic_u8string());
        if (!seenFoldedPaths.insert(ToLowerAscii(relPath)).second) {
            return Fail(Core::RuntimeResultCode::DataInvalid,
                        "Case-folding path collision under Content/: " + relPath);
        }
        buckets[ext].push_back(relPath);
    }

    for (auto& [ext, paths] : buckets) {
        std::sort(paths.begin(), paths.end());
    }

    std::size_t totalAssets = 0;
    for (const auto& [ext, paths] : buckets) {
        totalAssets += paths.size();
    }
    if (totalAssets > A::kMaxProjectCatalogAssets) {
        return Fail(Core::RuntimeResultCode::CapacityExceeded,
                    "Technical content catalog exceeds Asset::kMaxProjectCatalogAssets (16384).");
    }

    CookContext ctx;
    ctx.options = &options;
    ctx.projectRoot = projectRoot;
    ctx.cookedAssets.reserve(totalAssets);

    // 2. Cook each handler in registry order (texture -> material -> mesh -> env by default)
    for (const auto* handler : registry.OrderedHandlers()) {
        const auto it = buckets.find(handler->SourceExtension());
        if (it == buckets.end()) {
            continue;
        }
        for (const auto& relPath : it->second) {
            if (const auto r = handler->CookFile(relPath, ctx); !r) {
                return r;
            }
        }
    }

    // Sort outputs deterministically
    std::sort(ctx.cookedAssets.begin(), ctx.cookedAssets.end(),
              [](const CookedAssetRecord& a, const CookedAssetRecord& b) {
                  return a.relPath < b.relPath;
              });

    // 3. Write cooked .jec files and Materials/*.filamat
    const fs::path outDir = options.outputDir;
    fs::create_directories(outDir, ec);
    if (ec) {
        return Fail(Core::RuntimeResultCode::IoFailure, "Failed to create cook output directory.");
    }

    for (const auto& rec : ctx.cookedAssets) {
        if (const auto r = WriteFileBytesAtomic(outDir / fs::u8path(rec.relPath), rec.bytes); !r) {
            return r;
        }
    }
    for (const auto& [variantId, pkg] : ctx.emittedPackages) {
        if (const auto r =
                WriteFileBytes(outDir / fs::u8path(pkg.path), ctx.emittedPackageBytes.at(variantId));
            !r) {
            return r;
        }
    }

    // 4. Emit manifest.json and index.txt
    std::vector<CookedShaderRecord> shadersList;
    for (const auto& [_, sh] : ctx.emittedShaders) {
        shadersList.push_back(sh);
    }
    std::sort(shadersList.begin(), shadersList.end(),
              [](const CookedShaderRecord& a, const CookedShaderRecord& b) {
                  return a.key.bytes < b.key.bytes;
              });

    std::vector<CookedMaterialPackageRecord> packagesList;
    for (const auto& [_, pkg] : ctx.emittedPackages) {
        packagesList.push_back(pkg);
    }
    std::sort(packagesList.begin(), packagesList.end(),
              [](const CookedMaterialPackageRecord& a, const CookedMaterialPackageRecord& b) {
                  return a.key.bytes < b.key.bytes;
              });

    std::string indexText;
    std::string manifestText =
        "{\"SchemaVersion\":1,\"Profile\":\"cooker-v1-" + options.platform + "\",\"Assets\":[";
    for (std::size_t i = 0; i < ctx.cookedAssets.size(); ++i) {
        const auto& a = ctx.cookedAssets[i];
        indexText += a.relPath + " " + std::to_string(a.kind) + " " + A::ToString(a.id) + " " +
                     A::ToString(a.key) + " " + A::ToString(a.digest) + " " +
                     std::to_string(a.byteSize) + "\n";
        if (i != 0)
            manifestText += ",";
        manifestText += "{\"Id\":\"" + A::ToString(a.id) + "\",\"Kind\":" + std::to_string(a.kind) +
                        ",\"Key\":\"" + A::ToString(a.key) + "\",\"Digest\":\"" +
                        A::ToString(a.digest) + "\",\"Path\":\"" + a.relPath +
                        "\",\"ByteSize\":" + std::to_string(a.byteSize) + ",\"Dependencies\":[";
        for (std::size_t d = 0; d < a.dependencies.size(); ++d) {
            if (d != 0)
                manifestText += ",";
            manifestText += "\"" + A::ToString(a.dependencies[d]) + "\"";
        }
        manifestText += "]}";
    }
    manifestText += "],\"Shaders\":[";
    for (std::size_t s = 0; s < shadersList.size(); ++s) {
        const auto& sh = shadersList[s];
        if (s != 0)
            manifestText += ",";
        manifestText += "{\"Key\":\"" + A::ToString(sh.key) +
                        "\",\"LayoutKey\":" + std::to_string(sh.layoutKey) +
                        ",\"LayoutVersion\":" + std::to_string(sh.layoutVersion) +
                        ",\"Variant\":" + std::to_string(sh.variant) + ",\"Vertex\":\"" +
                        sh.vertex + "\",\"Fragment\":\"" + sh.fragment + "\"}";
    }
    manifestText += "],\"materialPackages\":[";
    for (std::size_t p = 0; p < packagesList.size(); ++p) {
        const auto& pkg = packagesList[p];
        if (p != 0)
            manifestText += ",";
        manifestText += "{\"key\":\"" + A::ToString(pkg.key) + "\",\"path\":\"" + pkg.path +
                        "\",\"byteSize\":" + std::to_string(pkg.byteSize) + ",\"digest\":\"" +
                        A::ToString(pkg.digest) +
                        "\",\"materialVariant\":" + std::to_string(pkg.materialVariant) +
                        ",\"layoutVersion\":" + std::to_string(pkg.layoutVersion) + "}";
    }
    manifestText += "]}\n";

    const fs::path manifestPath = outDir / "manifest.json";
    if (const auto r = WriteFileText(outDir / "index.txt", indexText); !r) {
        return r;
    }
    if (const auto r = WriteFileText(manifestPath, manifestText); !r) {
        return r;
    }

    for (const auto* handler : registry.OrderedHandlers()) {
        const auto it = buckets.find(handler->SourceExtension());
        if (it == buckets.end()) {
            continue;
        }
        if (handler->TypeId() == Asset::kAssetTypeTexture) {
            outReport.cookedTextures = it->second.size();
        } else if (handler->TypeId() == Asset::kAssetTypeMaterial) {
            outReport.cookedMaterials = it->second.size();
        } else if (handler->TypeId() == Asset::kAssetTypeMesh) {
            outReport.cookedMeshes = it->second.size();
        } else if (handler->TypeId() == Asset::kAssetTypeEnvironment) {
            outReport.cookedEnvironments = it->second.size();
        }
    }
    outReport.manifestPath = manifestPath;
    return Core::RuntimeResult::Success();
}

Core::RuntimeResult CookProjectContent(const CookContentOptions& options,
                                       CookContentReport& outReport) {
    return CookProjectContent(options, DefaultAssetCookerRegistry(), outReport);
}

} // namespace JetEngine::AssetCooker
