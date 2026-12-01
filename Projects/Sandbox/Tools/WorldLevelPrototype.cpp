// Independent Sandbox host cooker. Runtime receives only bounded scalar bytes.
#include <toml++/toml.hpp>
#include "../Source/Sandbox/Private/SandboxLevelPrototypeRecords.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <vector>
#include <cstdlib>
using namespace JetEngine::Sandbox::LevelPrototype;
static_assert(TOML_LIB_MAJOR == 3 && TOML_LIB_MINOR == 4 && TOML_LIB_PATCH == 0 &&
                  TOML_ENABLE_UNRELEASED_FEATURES == 0 && TOML_EXCEPTIONS == 0,
              "Pinned TOML 1.0.");
int main(int argc, char** argv) {
    const char* input = argc == 4 && std::strcmp(argv[1], "--cook") == 0
                            ? argv[2]
                            : "Projects/Sandbox/Content/Fixtures/WorldLevelPrototype.toml";
    std::string output;
    if (argc == 4)
        output = argv[3];
    else if (auto* root = std::getenv("JETENGINE_COOKED_FIXTURES"))
        output = std::string(root) + "/Sandbox/level-prototype.bin";
    else
        output = "DerivedData/WorldLevelPrototypes/Sandbox.bin";
    if (argc != 1 && argc != 4)
        return 2;
    auto parsed = toml::parse_file(input);
    if (!parsed)
        return 3;
    if (parsed["format"].value_or(std::string_view{}) != "sandbox_population" ||
        parsed["version"].value_or(0) != 1)
        return 4;
    const auto* objects = parsed["objects"].as_array();
    if (!objects || objects->empty() || objects->size() > 8)
        return 5;
    std::vector<std::uint8_t> bytes;
    const char magic[] = "SBXPOP01";
    bytes.insert(bytes.end(), magic, magic + 8);
    auto u32 = [&](std::uint32_t v) {
        for (unsigned n = 0; n < 4; ++n)
            bytes.push_back(static_cast<std::uint8_t>(v >> (8 * n)));
    };
    auto f32 = [&](float v) {
        std::uint32_t bits;
        std::memcpy(&bits, &v, 4);
        u32(bits);
    };
    u32(static_cast<std::uint32_t>(objects->size()));
    std::array<std::uint32_t, 8> ids{};
    std::array<unsigned, 3> groups{};
    unsigned i = 0;
    for (const auto& value : *objects) {
        const auto* table = value.as_table();
        if (!table || table->size() != 4)
            return 6;
        auto id = (*table)["id"].value<std::int64_t>();
        auto room = (*table)["room"].value<std::int64_t>();
        auto speed = (*table)["speed"].value<double>();
        const auto* xyz = (*table)["translation"].as_array();
        if (!id || *id <= 0 || *id > UINT32_MAX || !room || *room < 0 || *room > 2 || !speed ||
            !std::isfinite(*speed) || std::abs(*speed) > 10 || !xyz || xyz->size() != 3)
            return 7;
        for (unsigned j = 0; j < i; ++j)
            if (ids[j] == *id)
                return 8;
        ids[i++] = static_cast<std::uint32_t>(*id);
        ++groups[*room];
        u32(static_cast<std::uint32_t>(*id));
        u32(static_cast<std::uint32_t>(*room));
        for (unsigned axis = 0; axis < 3; ++axis) {
            auto number = (*xyz)[axis].value<double>();
            if (!number || !std::isfinite(*number) || std::abs(*number) > 10000)
                return 9;
            f32(static_cast<float>(*number));
        }
        f32(static_cast<float>(*speed));
    }
    if (!groups[0] || !groups[1] || !groups[2])
        return 10;
    std::filesystem::create_directories(std::filesystem::path(output).parent_path());
    std::ifstream existing(output, std::ios::binary);
    std::vector<char> old((std::istreambuf_iterator<char>(existing)), {});
    if (old.size() != bytes.size() || std::memcmp(old.data(), bytes.data(), bytes.size()) != 0) {
        std::ofstream file(output, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        if (!file)
            return 11;
    }
    unsigned checks = 1;
    if (toml::parse("objects=[]\nversion=1\n"))
        ++checks;
    if (!toml::parse("version=1\nversion=2\n"))
        ++checks;
    if (!toml::parse(R"(name="\x41")"))
        ++checks;
    if (!toml::parse("data={\nkey=1,\n}\n"))
        ++checks;
    const char bad[] = {'x', '=', '"', char(0xff), '"'};
    if (!toml::parse(std::string_view(bad, sizeof(bad))))
        ++checks;
    if (bytes.size() == 12 + 24 * objects->size())
        ++checks;
    std::printf("%u/7 tests passed\n", checks);
    return checks == 7 ? 0 : 12;
}
