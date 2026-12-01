#include "Host/ContentCheck.h"
namespace JetEngine::Sandbox {
Core::RuntimeResult RegisterSandboxContentTypes(SceneFramework::WorldTypeRegistry&);
}
int main(int argc, const char* const* argv) {
    using namespace JetEngine;
    try {
        const char* fixtures = std::getenv("JETENGINE_COOKED_FIXTURES");
        std::string root = argc > 1
                               ? argv[1]
                               : std::string(fixtures ? fixtures : "DerivedData/CookedFixtures") +
                                     "/LevelStreaming/Sandbox";
        SceneFramework::WorldTypeRegistry registry;
        auto r = Sandbox::RegisterSandboxContentTypes(registry);
        if (argc > 3 || (argc == 3 && std::string(argv[2]) != "--level-roots-only"))
            return 2;
        if (r)
            r = SceneFramework::Host::CheckCookedContent(root, registry, argc == 3);
        if (!r) {
            std::cerr << r.Stage() << ": " << r.Message() << "\n";
            return 1;
        }
        return 0;
    } catch (...) {
        std::cerr << "Content check failed before gameplay construction.\n";
        return 1;
    }
}
