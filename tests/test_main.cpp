#include "test_framework.hpp"

#include <exception>
#include <iostream>

int main()
{
    int passed = 0;
    int failed = 0;

    for (const nms_test::TestCase& testCase : nms_test::registry())
    {
        const int failuresBefore = nms_test::failureCount();
        try
        {
            testCase.function();
        }
        catch (const std::exception& exception)
        {
            nms_test::fail(__FILE__, __LINE__,
                           std::string("unexpected exception: ") + exception.what());
        }
        catch (...)
        {
            nms_test::fail(__FILE__, __LINE__, "unexpected unknown exception");
        }

        if (nms_test::failureCount() == failuresBefore)
        {
            ++passed;
            std::cout << "[PASS] " << testCase.name << '\n';
        }
        else
        {
            ++failed;
            std::cout << "[FAIL] " << testCase.name << '\n';
        }
    }

    std::cout << "\nTest cases: " << (passed + failed)
              << ", passed: " << passed
              << ", failed: " << failed
              << ", check failures: " << nms_test::failureCount() << '\n';
    return failed == 0 ? 0 : 1;
}
