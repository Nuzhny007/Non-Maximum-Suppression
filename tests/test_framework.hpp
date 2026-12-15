#pragma once

#include <cmath>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace nms_test {

using TestFunction = void (*)();

struct TestCase
{
    const char* name;
    TestFunction function;
};

inline std::vector<TestCase>& registry()
{
    static std::vector<TestCase> cases;
    return cases;
}

struct Registrar
{
    Registrar(const char* name, TestFunction function)
    {
        registry().push_back({ name, function });
    }
};

inline int& failureCount()
{
    static int failures = 0;
    return failures;
}

inline void fail(const char* file, int line, const std::string& message)
{
    std::cerr << file << ":" << line << ": " << message << '\n';
    ++failureCount();
}

} // namespace nms_test

#define TEST_CASE(name)                                                        \
    static void name();                                                        \
    static const ::nms_test::Registrar name##_registrar(#name, name);          \
    static void name()

#define CHECK(condition)                                                       \
    do                                                                         \
    {                                                                          \
        if (!(condition))                                                      \
            ::nms_test::fail(__FILE__, __LINE__, "CHECK failed: " #condition); \
    } while (false)

#define CHECK_EQ(actual, expected)                                             \
    do                                                                         \
    {                                                                          \
        const auto& nms_test_actual = (actual);                                \
        const auto& nms_test_expected = (expected);                            \
        if (!(nms_test_actual == nms_test_expected))                           \
        {                                                                      \
            std::ostringstream nms_test_stream;                                \
            nms_test_stream << "CHECK_EQ failed: " #actual " == " #expected    \
                            << " (actual=" << nms_test_actual                  \
                            << ", expected=" << nms_test_expected << ")";      \
            ::nms_test::fail(__FILE__, __LINE__, nms_test_stream.str());      \
        }                                                                      \
    } while (false)

#define CHECK_NEAR(actual, expected, epsilon)                                  \
    do                                                                         \
    {                                                                          \
        const double nms_test_actual = static_cast<double>(actual);            \
        const double nms_test_expected = static_cast<double>(expected);        \
        if (!(std::fabs(nms_test_actual - nms_test_expected) <= (epsilon)))    \
        {                                                                      \
            std::ostringstream nms_test_stream;                                \
            nms_test_stream << "CHECK_NEAR failed: " #actual " ~= " #expected  \
                            << " (actual=" << nms_test_actual                  \
                            << ", expected=" << nms_test_expected              \
                            << ", epsilon=" << (epsilon) << ")";               \
            ::nms_test::fail(__FILE__, __LINE__, nms_test_stream.str());      \
        }                                                                      \
    } while (false)

#define CHECK_THROWS(expression, exception_type)                               \
    do                                                                         \
    {                                                                          \
        bool nms_test_caught = false;                                          \
        try                                                                    \
        {                                                                      \
            (void)(expression);                                                \
        }                                                                      \
        catch (const exception_type&)                                          \
        {                                                                      \
            nms_test_caught = true;                                            \
        }                                                                      \
        catch (...)                                                            \
        {                                                                      \
        }                                                                      \
        if (!nms_test_caught)                                                  \
            ::nms_test::fail(__FILE__, __LINE__,                               \
                             "CHECK_THROWS failed: " #expression " throws "     \
                             #exception_type);                                 \
    } while (false)
