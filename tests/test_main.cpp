#include "test_framework.h"

#include <exception>
#include <iostream>

int main() {
    std::size_t failures = 0;
    std::size_t skipped = 0;
    for (const auto& test : epic::test::registry()) {
        try {
            test.function();
            std::cout << "[PASS] " << test.name << '\n';
        } catch (const epic::test::SkipTest& error) {
            ++skipped;
            std::cout << "[SKIP] " << test.name << ": " << error.what() << '\n';
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "[FAIL] " << test.name << ": " << error.what() << '\n';
        } catch (...) {
            ++failures;
            std::cerr << "[FAIL] " << test.name << ": unknown exception\n";
        }
    }
    const auto total = epic::test::registry().size();
    std::cout << total - failures - skipped << '/' << total << " tests passed";
    if (skipped != 0U) {
        std::cout << ", " << skipped << " skipped";
    }
    std::cout << '\n';
    return failures == 0 ? 0 : 1;
}
