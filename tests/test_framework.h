#pragma once

#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace epic::test {

class TestFailure : public std::runtime_error {
public:
    explicit TestFailure(const std::string& message) : std::runtime_error(message) {}
};

class SkipTest : public std::runtime_error {
public:
    explicit SkipTest(const std::string& message) : std::runtime_error(message) {}
};

struct TestCase {
    std::string name;
    std::function<void()> function;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar {
    Registrar(const std::string_view name, std::function<void()> function) {
        registry().push_back({std::string(name), std::move(function)});
    }
};

inline void check(const bool condition, const char* expression, const char* file, const int line) {
    if (!condition) {
        throw TestFailure(std::string(file) + ":" + std::to_string(line) + ": check failed: " + expression);
    }
}

} // namespace epic::test

#define EPIC_TEST_JOIN_IMPL(a, b) a##b
#define EPIC_TEST_JOIN(a, b) EPIC_TEST_JOIN_IMPL(a, b)
#define EPIC_TEST_CASE_IMPL(name, counter)                                                     \
    static void EPIC_TEST_JOIN(epic_test_function_, counter)();                                \
    static ::epic::test::Registrar EPIC_TEST_JOIN(epic_test_registrar_, counter)(              \
        name, EPIC_TEST_JOIN(epic_test_function_, counter));                                   \
    static void EPIC_TEST_JOIN(epic_test_function_, counter)()
#define TEST_CASE(name) EPIC_TEST_CASE_IMPL(name, __COUNTER__)
#define CHECK(expression) ::epic::test::check(static_cast<bool>(expression), #expression, __FILE__, __LINE__)
#define CHECK_THROWS(expression)                                                                \
    do {                                                                                        \
        bool epic_caught = false;                                                               \
        try {                                                                                   \
            static_cast<void>(expression);                                                      \
        } catch (const std::exception&) {                                                       \
            epic_caught = true;                                                                 \
        }                                                                                       \
        CHECK(epic_caught);                                                                     \
    } while (false)
#define CHECK_THROWS_AS(expression, exception_type)                                             \
    do {                                                                                        \
        bool epic_caught = false;                                                               \
        try {                                                                                   \
            static_cast<void>(expression);                                                      \
        } catch (const exception_type&) {                                                       \
            epic_caught = true;                                                                 \
        }                                                                                       \
        CHECK(epic_caught);                                                                     \
    } while (false)
