#include "../Private/SandboxComponents.h"
#include "WorldTypeRegistry.h"
#include "TestFramework.h"
#include <vector>
#include <cstring>
namespace JetEngine::Sandbox {
Core::RuntimeResult RegisterSandboxContentTypes(SceneFramework::WorldTypeRegistry&);
JET_TEST(
    "Sandbox real component codec validates pure bounded configuration and matching metadata") {
    SceneFramework::WorldTypeRegistry registry;
    JET_CHECK(RegisterSandboxContentTypes(registry));
    auto* codec = registry.FindComponent("sandbox.health", 1);
    JET_CHECK(codec && codec->type == &SandboxHealthComponent::StaticClass() &&
              registry.FindComponent("jet.camera", 1));
    auto storage = std::make_unique<std::uint8_t[]>(64 * 1024);
    SceneFramework::PlanPool pool({storage.get(), 64 * 1024});
    for (double number : {0, 1, 10000, 10001}) {
        // Canonical single-field DVAL table. Custom numeric values are decoded
        // by the real project descriptor; no construct callback is invoked.
        std::vector<std::uint8_t> data{6};
        auto u32 = [&](unsigned n) {
            for (unsigned i = 0; i < 4; ++i)
                data.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
        };
        u32(1);
        const std::string field = "maximum";
        u32(static_cast<unsigned>(field.size()));
        data.insert(data.end(), field.begin(), field.end());
        data.push_back(2);
        std::uint64_t bits = static_cast<std::uint64_t>(number);
        for (unsigned i = 0; i < 8; ++i)
            data.push_back(static_cast<std::uint8_t>(bits >> (8 * i)));
        SceneFramework::WorldValue value;
        JET_CHECK(SceneFramework::DecodeWorldValue({data.data(), data.size()}, value));
        SceneFramework::LevelComponent source;
        source.key = "custom";
        source.type = "sandbox.health";
        source.dataVersion = 1;
        source.data = value;
        SceneFramework::LevelDocument level;
        {
            SceneFramework::PlanDecodeContext context(pool);
            const SceneFramework::ComponentTypeCodec* found = nullptr;
            const void* config = nullptr;
            auto r = registry.Decode(source, level, context, found, config);
            const bool valid = number >= 1 && number <= 10000;
            JET_CHECK(bool(r) == valid);
            if (valid)
                JET_CHECK(found == codec &&
                          *static_cast<const int*>(config) == static_cast<int>(number));
            source.hasScene = true;
            JET_CHECK(!registry.Decode(source, level, context, found, config));
        }
        JET_CHECK(pool.UsedBytes() == 0);
    }
}
}
