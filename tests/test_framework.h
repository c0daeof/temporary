#ifndef NEURALWORLD_TEST_FRAMEWORK_H
#define NEURALWORLD_TEST_FRAMEWORK_H

#include <cstdio>
#include <string_view>
#include <vector>

namespace nwtest {

using TestFunction = void (*)();

struct TestCase {
    const char* name;
    TestFunction function;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> instance;
    return instance;
}

inline int& failure_count() {
    static int instance = 0;
    return instance;
}

struct Registrar {
    Registrar(const char* name, TestFunction function) {
        registry().push_back(TestCase{name, function});
    }
};

inline void report_failure(const char* file, int line, std::string_view expression) {
    std::fprintf(stderr, "%s:%d: check failed: %.*s\n", file, line,
                 static_cast<int>(expression.size()), expression.data());
    ++failure_count();
}

} // namespace nwtest

#define TEST(name)                                                            \
    static void name();                                                       \
    static ::nwtest::Registrar name##_registrar(#name, name);                 \
    static void name()

#define CHECK(condition)                                                      \
    do {                                                                      \
        if (!(condition)) {                                                   \
            ::nwtest::report_failure(__FILE__, __LINE__, #condition);         \
        }                                                                     \
    } while (false)

#define CHECK_EQ(actual, expected) CHECK((actual) == (expected))

#define CHECK_NE(actual, expected) CHECK((actual) != (expected))

#endif // NEURALWORLD_TEST_FRAMEWORK_H
