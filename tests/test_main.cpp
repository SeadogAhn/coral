#include "test_framework.h"
#include <coral/coral.h>

int main(int argc, char* argv[]) {
    const std::string filter_suite = (argc > 1 && argv[1]) ? argv[1] : "";
    int passed = 0;
    int failed = 0;

    std::cout << "[Coral Test Runner] " << coral::build_info() << "\n";
    for (const auto& tc : coral::testing::registry()) {
        if (!filter_suite.empty() && tc.suite != filter_suite) {
            continue;
        }
        try {
            tc.body();
            std::cout << "  [ PASS ] " << tc.suite << "." << tc.name << "\n";
            ++passed;
        } catch (const std::exception& e) {
            std::cerr << "  [ FAIL ] " << tc.suite << "." << tc.name << "\n"
                      << "           " << e.what() << "\n";
            ++failed;
        } catch (...) {
            std::cerr << "  [ FAIL ] " << tc.suite << "." << tc.name
                      << " (unknown exception)\n";
            ++failed;
        }
    }

    std::cout << "[Summary] Passed: " << passed << ", Failed: " << failed << "\n";
    return (failed == 0) ? 0 : 1;
}
