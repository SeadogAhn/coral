#ifndef CORAL_TEST_FRAMEWORK_H
#define CORAL_TEST_FRAMEWORK_H

#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace coral::testing {

struct test_case_t {
    std::string suite;
    std::string name;
    std::function<void()> body;
};

inline std::vector<test_case_t>& registry() {
    static std::vector<test_case_t> cases;
    return cases;
}

struct registrar {
    registrar(const char* suite, const char* name, std::function<void()> fn) {
        registry().push_back(test_case_t{suite, name, std::move(fn)});
    }
};

class assertion_failure : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline void fail_at(const char* file, int line, const std::string& msg) {
    std::ostringstream oss;
    oss << file << ":" << line << " -> " << msg;
    throw assertion_failure(oss.str());
}

} // namespace coral::testing

#define CORAL_TEST(suite, name)                                                       \
    static void coral_test_##suite##_##name();                                        \
    static ::coral::testing::registrar coral_reg_##suite##_##name(                    \
        #suite, #name, &coral_test_##suite##_##name);                                 \
    static void coral_test_##suite##_##name()

#define CORAL_EXPECT_TRUE(expr)                                                       \
    do {                                                                              \
        if (!(expr)) {                                                                \
            ::coral::testing::fail_at(__FILE__, __LINE__,                             \
                                      std::string("Expected true: ") + #expr);        \
        }                                                                             \
    } while (0)

#define CORAL_EXPECT_FALSE(expr) CORAL_EXPECT_TRUE(!(expr))

#define CORAL_EXPECT_EQ(lhs, rhs)                                                     \
    do {                                                                              \
        const auto& _l = (lhs);                                                       \
        const auto& _r = (rhs);                                                       \
        if (!(_l == _r)) {                                                            \
            std::ostringstream _oss;                                                  \
            _oss << "Expected (" << #lhs << " == " << #rhs << ")";                    \
            ::coral::testing::fail_at(__FILE__, __LINE__, _oss.str());                \
        }                                                                             \
    } while (0)

#define CORAL_EXPECT_NEAR(lhs, rhs, tol)                                              \
    do {                                                                              \
        const double _dl = static_cast<double>(lhs);                                  \
        const double _dr = static_cast<double>(rhs);                                  \
        if (std::fabs(_dl - _dr) > static_cast<double>(tol)) {                        \
            std::ostringstream _oss;                                                  \
            _oss << "Expected |" << _dl << " - " << _dr << "| <= " << (tol);          \
            ::coral::testing::fail_at(__FILE__, __LINE__, _oss.str());                \
        }                                                                             \
    } while (0)

#define CORAL_EXPECT_THROWS(stmt, ex_type)                                            \
    do {                                                                              \
        bool _caught = false;                                                         \
        try {                                                                         \
            stmt;                                                                     \
        } catch (const ex_type&) {                                                    \
            _caught = true;                                                           \
        } catch (...) {                                                               \
        }                                                                             \
        if (!_caught) {                                                               \
            ::coral::testing::fail_at(__FILE__, __LINE__,                             \
                                      std::string("Expected exception ") + #ex_type); \
        }                                                                             \
    } while (0)

#endif // CORAL_TEST_FRAMEWORK_H
