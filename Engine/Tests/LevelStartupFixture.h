#pragma once
#include "CookedFixtureSource.h"
#include "IGameInstanceSource.h"
#include "TestFramework.h"
#include <array>
namespace JetEngine::Tests {
struct FixtureLevelRecords final {
    std::array<std::string, 64> paths{};
    std::array<Asset::CookedFileDesc, 64> files{};
    std::array<Asset::CookedShaderVariant, Asset::kMaxShaderVariants> shaders{};
    Asset::ProjectContentDesc descriptor{};
    EngineRuntime::SourceBootOptions boot{};
    std::string root;
    explicit FixtureLevelRecords(const char* project, const char* world = "Default",
                                 const char* flavor = "") {
        const auto* env = std::getenv("JETENGINE_COOKED_FIXTURES");
        root = std::string(env ? env : "DerivedData/CookedFixtures") + "/LevelStreaming/" + project;
        if (*flavor)
            root += "/" + std::string(flavor);
        std::ifstream index(root + "/index.txt");
        std::string path, id, key, digest;
        unsigned kind;
        std::uint64_t size;
        std::size_t count = 0, shaderCount = 0;
        while (index >> path >> kind >> id >> key >> digest >> size) {
            JET_CHECK(count < 64);
            paths[count] = "Cooked/LevelStreaming/" + std::string(project) + "/" +
                           (*flavor ? std::string(flavor) + "/" : "") + path;
            auto& file = files[count];
            file.path = paths[count].c_str();
            JET_CHECK(Asset::TryParseAssetId(id, file.payload.id));
            JET_CHECK(Asset::TryParseContentKey(key, file.payload.key));
            JET_CHECK(Asset::TryParseContentKey(digest, file.payload.digest));
            file.payload.kind = static_cast<Asset::AssetKind>(kind);
            file.payload.byteSize = size;
            if (kind == 3) {
                std::ifstream input(root + "/" + path, std::ios::binary);
                std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(input),
                                                std::istreambuf_iterator<char>()};
                Asset::CookedPayloadView view;
                JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, file.payload,
                                                       {}, view));
                const auto* chunk = bytes.data() + view.chunks[0].offset;
                const bool isJmat = view.chunks[0].length >= 48 && std::memcmp(chunk, "JMAT", 4) == 0;
                const std::uint8_t variant = isJmat ? chunk[6] : chunk[8];
                if (variant >= 1 && variant <= 5) {
                    Asset::ContentKey shader;
                    std::copy_n(chunk + 16, 32, shader.bytes.begin());
                    bool found = false;
                    for (std::size_t s = 0; s < shaderCount; ++s)
                        if (shaders[s].key == shader)
                            found = true;
                    if (!found) {
                        JET_CHECK(shaderCount < shaders.size());
                        auto& entry = shaders[shaderCount++];
                        entry.key = shader;
                        entry.variant = variant;
                        entry.layoutKey = entry.variant;
                        entry.vertex = entry.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                        entry.fragment = entry.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                    }
                }
            }
            ++count;
        }
        JET_CHECK(count > 0);
        JET_CHECK(
            Asset::SetProjectCatalog(files.data(), count, shaders.data(), shaderCount, descriptor));
        std::ifstream startup(root + "/" + world + ".txt");
        startup >> id;
        std::ifstream mode(root + "/RootKind.txt");
        std::string kindName;
        mode >> kindName;
        if (kindName == "LevelDocument") {
            boot.rootKind = EngineRuntime::ContentRootKind::LevelDocument;
            JET_CHECK(Asset::TryParseAssetId(id, boot.level));
        } else {
            JET_CHECK(kindName.empty());
            JET_CHECK(Asset::TryParseAssetId(id, boot.world));
        }
        boot.policy = EngineRuntime::WorldStartupPolicy::Deferred;
        boot.catalog = &descriptor;
    }
};
}
