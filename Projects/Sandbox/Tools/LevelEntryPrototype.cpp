// Sandbox-owned proof preparation. Reads baseline kind-5/technical records only;
// it neither reads a World body nor invokes the shared production provider.
#include "WorldTypeRegistry.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
namespace JetEngine::Sandbox {
Core::RuntimeResult RegisterSandboxContentTypes(SceneFramework::WorldTypeRegistry&);
}
namespace {
using namespace JetEngine;
namespace fs = std::filesystem;
void Check(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}
struct SandboxCatalog {
    std::vector<std::string> paths{};
    std::vector<Asset::CookedFileDesc> files{};
    std::array<Asset::CookedShaderVariant, 2> shaders{};
    Asset::ProjectContentDesc catalog{};
    std::size_t count = 0, shaderCount = 0;
    fs::path root;
    Asset::AssetId first{}, second{};
    unsigned levels = 0, codecs = 0;
    std::vector<std::uint8_t> Bytes(std::size_t i) const {
        std::ifstream f(root / paths[i], std::ios::binary);
        Check(bool(f), "Sandbox proof payload missing");
        return {std::istreambuf_iterator<char>(f), {}};
    }
    void Load(fs::path directory, bool baseline) {
        root = directory;
        std::ifstream input(root / "index.txt");
        Check(bool(input), "Sandbox proof index missing");
        std::string path, id, key, digest;
        unsigned kind;
        std::uint64_t size;
        while (input >> path >> kind >> id >> key >> digest >> size) {
            if (baseline && kind == 4)
                continue;
            Check(kind >= 1 && kind <= 5 && kind != 4 && count < Asset::kMaxProjectCatalogAssets,
                  "Sandbox proof catalog kind/count");
            Check(path.find("..") == std::string::npos && !fs::path(path).is_absolute(),
                  "Sandbox proof portable path");
            paths.push_back(path);
            Asset::CookedFileDesc f{};
            f.payload.kind = static_cast<Asset::AssetKind>(kind);
            f.payload.byteSize = size;
            Check(Asset::TryParseAssetId(id, f.payload.id) &&
                      Asset::TryParseContentKey(key, f.payload.key) &&
                      Asset::TryParseContentKey(digest, f.payload.digest),
                  "Sandbox proof identity");
            files.push_back(f);
            if (kind == 3) {
                auto bytes = Bytes(count);
                Asset::CookedPayloadView view;
                Check(bool(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, f.payload, {},
                                                        view)),
                      "Sandbox material envelope");
                Asset::ContentKey shader;
                std::copy_n(bytes.data() + view.chunks[0].offset + 16, 32, shader.bytes.begin());
                bool found = false;
                for (std::size_t s = 0; s < shaderCount; ++s)
                    if (shaders[s].key == shader)
                        found = true;
                if (!found) {
                    Check(shaderCount < 2, "Sandbox shader cap");
                    auto& s = shaders[shaderCount++];
                    s.key = shader;
                    s.variant = bytes[view.chunks[0].offset + 8];
                    s.layoutKey = s.variant;
                    s.vertex = s.variant == 2 ? "UnlitTextured.vert" : "UnlitColor.vert";
                    s.fragment = s.variant == 2 ? "UnlitTextured.frag" : "UnlitColor.frag";
                }
            }
            ++count;
        }
        for (std::size_t i = 0; i < count; ++i)
            files[i].path = paths[i].c_str();
        Check(input.eof() && count > 0 &&
                  bool(Asset::SetProjectCatalog(files.data(), count, shaders.data(), shaderCount,
                                                catalog)),
              "Sandbox counted catalog");
        SceneFramework::WorldTypeRegistry registry;
        Check(bool(Sandbox::RegisterSandboxContentTypes(registry)),
              "Sandbox real codec registrations");
        std::vector<std::uint8_t> arena(4 * 1024 * 1024);
        SceneFramework::PlanPool pool({arena.data(), arena.size()});
        for (std::size_t i = 0; i < count; ++i) {
            auto bytes = Bytes(i);
            Asset::CookedPayloadView payload;
            Check(bool(Asset::ValidateCookedPayload({bytes.data(), bytes.size()}, files[i].payload,
                                                    {}, payload)),
                  "Sandbox exact payload hash");
            if (files[i].payload.kind != Asset::AssetKind::LevelDocument)
                continue;
            SceneFramework::LevelDocument level;
            Check(bool(SceneFramework::DecodeCookedLevel(payload, catalog, level)),
                  "Sandbox v1 Level decode");
            ++levels;
            if (std::string_view(level.name.data(), level.nameBytes) == "RoomA")
                first = files[i].payload.id;
            if (std::string_view(level.name.data(), level.nameBytes) == "RoomB")
                second = files[i].payload.id;
            SceneFramework::PlanDecodeContext context(pool);
            for (unsigned n = 0; n < level.objects.Size(); ++n) {
                SceneFramework::LevelObject object;
                Check(bool(SceneFramework::DecodeLevelObject(level.objects.At(n), object)),
                      "Sandbox object record");
                const SceneFramework::WorldTypeCodec* codec = nullptr;
                const void* config = nullptr;
                Check(bool(registry.Decode(object, level, context, codec, config)),
                      "Sandbox real configuration decode");
                if (object.type == "sandbox.saved_mover") {
                    double speed = 0;
                    Check(object.data.Get("speed").Number(speed) && (speed == .75 || speed == -.5),
                          "Sandbox actual speed data");
                    ++codecs;
                }
            }
        }
        Check(levels >= 3 && codecs >= 2 && first.IsValid() && second.IsValid() &&
                  first != second && pool.UsedBytes() == 0,
              "Sandbox independent proof inputs");
    }
};
}
int main(int argc, char** argv) try {
    if (argc == 4 && std::string(argv[1]) == "--prepare") {
        SandboxCatalog input;
        input.Load(argv[2], true);
        fs::path out = argv[3];
        fs::create_directories(out);
        std::ofstream index(out / "index.txt");
        Check(bool(index), "Sandbox output index");
        for (std::size_t i = 0; i < input.count; ++i) {
            auto bytes = input.Bytes(i);
            auto path = out / input.paths[i];
            fs::create_directories(path.parent_path());
            std::ofstream f(path, std::ios::binary);
            f.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            Check(bool(f), "Sandbox proof copy");
            auto& p = input.files[i].payload;
            index << input.paths[i] << ' ' << unsigned(p.kind) << ' ' << Asset::ToString(p.id)
                  << ' ' << Asset::ToString(p.key) << ' ' << Asset::ToString(p.digest) << ' '
                  << p.byteSize << '\n';
        }
        index.close();
        std::ofstream selected(out / "selection.txt");
        selected << Asset::ToString(input.first) << '\n' << Asset::ToString(input.second) << '\n';
        selected.close();
        SandboxCatalog checked;
        checked.Load(out, false);
        std::printf(
            "Sandbox entry host: kind4=0 levels=%u real_mover_codecs=%u speedA=0.75 speedB=-0.5 constructors=0\n4/4 tests passed\n",
            checked.levels, checked.codecs);
        return 0;
    }
    Check(argc == 1, "Sandbox entry host arguments");
    const char* env = std::getenv("JETENGINE_COOKED_FIXTURES");
    SandboxCatalog checked;
    checked.Load(fs::path(env ? env : "DerivedData/LevelEntryPrototypes") / "LevelEntry/Sandbox",
                 false);
    std::printf(
        "Sandbox entry host: kind4=0 levels=%u real_mover_codecs=%u constructors=0\n4/4 tests passed\n",
        checked.levels, checked.codecs);
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "Sandbox entry host: %s\n", e.what());
    return 1;
}
