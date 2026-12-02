#pragma once
#include "CookedFixtureSource.h"
#include "TestFramework.h"
namespace JetEngine::Tests {
// Test-only counted catalog loader. No Framework/game behavior or World body.
// Project-owned host tools separately prepare the immutable bytes and selection.
struct FixtureLevelEntryRecords final {
    std::array<std::string, 64> paths{};
    std::array<Asset::CookedFileDesc, 64> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::ProjectContentDesc catalog{};
    Asset::AssetId first{}, second{};
    explicit FixtureLevelEntryRecords(const char* project) {
        const char* env = std::getenv("JETENGINE_COOKED_FIXTURES");
        const std::string prefix = "LevelEntry/" + std::string(project) + "/";
        const std::string directory =
            std::string(env ? env : "DerivedData/LevelEntryPrototypes") + "/" + prefix;
        std::ifstream list(directory + "index.txt");
        JET_CHECK(list);
        std::string path, id, key, digest;
        unsigned kind;
        std::uint64_t size;
        std::size_t count = 0, recipes = 0;
        while (list >> path >> kind >> id >> key >> digest >> size) {
            JET_CHECK(count < 64 && kind >= 1 && kind <= 5 && kind != 4);
            paths[count] = "Cooked/" + prefix + path;
            auto& file = files[count];
            file.path = paths[count].c_str();
            file.payload.kind = static_cast<Asset::AssetKind>(kind);
            file.payload.byteSize = size;
            JET_CHECK(Asset::TryParseAssetId(id, file.payload.id) &&
                      Asset::TryParseContentKey(key, file.payload.key) &&
                      Asset::TryParseContentKey(digest, file.payload.digest));
            if (kind == 3) {
                std::ifstream input(directory + path, std::ios::binary);
                std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(input), {}};
                Asset::CookedPayloadView payload;
                JET_CHECK(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, file.payload,
                                                       {}, payload));
                const auto* chunk = bytes.data() + payload.chunks[0].offset;
                const bool isJmat = payload.chunks[0].length >= 48 && std::memcmp(chunk, "JMAT", 4) == 0;
                const std::uint8_t variant = isJmat ? chunk[6] : chunk[8];
                if (variant >= 1 && variant <= 2) {
                    Asset::ContentKey recipe;
                    std::copy_n(chunk + 16, 32, recipe.bytes.begin());
                    bool known = false;
                    for (std::size_t n = 0; n < recipes; ++n)
                        if (shaders[n].key == recipe)
                            known = true;
                    if (!known) {
                        JET_CHECK(recipes < 2);
                        auto& shader = shaders[recipes++];
                        shader.key = recipe;
                        shader.variant = variant;
                        shader.layoutKey = shader.variant;
                        shader.vertex = shader.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                        shader.fragment =
                            shader.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                    }
                }
            }
            ++count;
        }
        JET_CHECK(list.eof() && count &&
                  Asset::SetProjectCatalog(files.data(), count, shaders.data(), recipes, catalog));
        std::ifstream selection(directory + "selection.txt");
        selection >> id >> key;
        JET_CHECK(Asset::TryParseAssetId(id, first) && Asset::TryParseAssetId(key, second) &&
                  first != second);
    }
};
}
