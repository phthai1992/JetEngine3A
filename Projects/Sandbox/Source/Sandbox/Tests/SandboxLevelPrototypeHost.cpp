#include "HeadlessHost.h"
#include "CookedFixtureSource.h"
#include "../Private/SandboxLevelPrototypeRecords.h"
#include <fstream>
#include <iterator>
namespace JetEngine::Sandbox::LevelPrototype {
bool ReadPrototype(Records& out) {
    const char* root = std::getenv("JETENGINE_COOKED_FIXTURES");
    std::ifstream file(std::string(root ? root : "DerivedData/CookedFixtures") +
                           "/Sandbox/level-prototype.bin",
                       std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)), {});
    if (!Decode(bytes.data(), bytes.size(), out))
        return false;
    auto bad = bytes;
    bad[0] ^= 1;
    Records sentinel;
    sentinel.count = 99;
    if (Decode(bad.data(), bad.size(), sentinel) || sentinel.count != 99 ||
        Decode(bytes.data(), bytes.size() - 1, sentinel) || sentinel.count != 99)
        return false;
    return true;
}
bool RunSavedPopulationSmoke(EngineRuntime::IGameInstanceSource& source, Witness& witness) {
    Tests::CookedFixtureSource bytes;
    Tests::FixtureProjectRecords content("Sandbox");
    Tests::HeadlessHost host(source, 13001, &bytes, &content.descriptor);
    if (!host.Initialize({})) {
        (void)host.Shutdown();
        return false;
    }
    bool good = true;
    for (unsigned i = 0; i < 14 && good; ++i)
        good = static_cast<bool>(host.Tick(0.01, {}));
    const bool closed = static_cast<bool>(host.Shutdown());
    return good && closed && witness.complete && witness.loads == 5 && witness.unloads == 3;
}
}
