#include "TestFramework.h"

#include <exception>
#include <iostream>

int main() {
    int failed = 0;
    for (const auto& test : JetEngine::Tests::Registry()) {
        try { test.run(); std::cout << "[PASS] " << test.name << '\n'; }
        catch (const std::exception& error) { ++failed; std::cerr << "[FAIL] " << test.name << ": " << error.what() << '\n'; }
    }
    std::cout << (JetEngine::Tests::Registry().size() - failed) << '/' << JetEngine::Tests::Registry().size() << " tests passed\n";
    return failed == 0 ? 0 : 1;
}
