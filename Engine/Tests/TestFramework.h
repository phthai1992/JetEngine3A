#pragma once

#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace JetEngine::Tests {

struct TestCase final {
    std::string name;
    std::function<void()> run;
};
inline std::vector<TestCase>& Registry() {
    static std::vector<TestCase> tests;
    return tests;
}
struct Registration final {
    Registration(const char* name, std::function<void()> run) {
        Registry().push_back({name, std::move(run)});
    }
};

// Isolated native failure oracles are launched explicitly by the validation
// harness. They are never counted as ordinary unit cases or run in-process.
struct ChildProbe final {
    std::string name;
    std::function<void()> run;
};
inline std::vector<ChildProbe>& ChildProbes() {
    static std::vector<ChildProbe> probes;
    return probes;
}
struct ChildRegistration final {
    ChildRegistration(const char* name, std::function<void()> run) {
        ChildProbes().push_back({name, std::move(run)});
    }
};

inline void Check(bool condition, const char* expression, const char* file, int line) {
    if (!condition) {
        throw std::runtime_error(std::string(file) + ':' + std::to_string(line) +
                                 " CHECK failed: " + expression);
    }
}

} // namespace JetEngine::Tests

#define JET_TEST_JOIN_INNER(a, b) a##b
#define JET_TEST_JOIN(a, b) JET_TEST_JOIN_INNER(a, b)
#define JET_TEST(name)                                                                             \
    static void JET_TEST_JOIN(Test_, __LINE__)();                                                  \
    static ::JetEngine::Tests::Registration JET_TEST_JOIN(Register_, __LINE__)(                    \
        name, JET_TEST_JOIN(Test_, __LINE__));                                                     \
    static void JET_TEST_JOIN(Test_, __LINE__)()
#define JET_CHECK(expression)                                                                      \
    ::JetEngine::Tests::Check(!!(expression), #expression, __FILE__, __LINE__)

#define JET_CHILD_PROBE(name)                                                                      \
    static void JET_TEST_JOIN(Child_, __LINE__)();                                                 \
    static ::JetEngine::Tests::ChildRegistration JET_TEST_JOIN(RegisterChild_, __LINE__)(          \
        name, JET_TEST_JOIN(Child_, __LINE__));                                                    \
    static void JET_TEST_JOIN(Child_, __LINE__)()
