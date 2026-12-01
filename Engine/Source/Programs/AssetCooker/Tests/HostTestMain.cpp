#include "TestFramework.h"

#include <exception>
#include <iostream>
#include <string>

int main(int argc, const char* const* argv) {
    if (argc == 3 && std::string(argv[1]) == "--child-probe") {
        for (const auto& probe : JetEngine::Tests::ChildProbes()) {
            if (probe.name == argv[2]) {
                probe.run();
                return 0;
            }
        }
        std::cerr << "Unknown isolated probe\n";
        return 2;
    }
    int failed = 0;
    for (const auto& test : JetEngine::Tests::Registry()) {
        try {
            test.run();
            std::cout << "[PASS] " << test.name << '\n';
        } catch (const std::exception& error) {
            ++failed;
            std::cerr << "[FAIL] " << test.name << ": " << error.what() << '\n';
        }
    }
    std::cout << (JetEngine::Tests::Registry().size() - failed) << '/'
              << JetEngine::Tests::Registry().size() << " tests passed\n";
    return failed == 0 ? 0 : 1;
}
