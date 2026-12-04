#pragma once

#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// Tiny zero-dependency test framework.
//
// Usage:
//     TEST_CASE(resp_simple_string)
//     {
//         CHECK_EQ(resp::simple_string("OK"), std::string("+OK\r\n"));
//     }
//
// Each test registers itself at static-initialization time. test_main.cpp
// calls test::run_all(), which returns the number of failed tests.
namespace test
{

    struct failure : std::exception
    {
        explicit failure(std::string message_) : message(std::move(message_)) {}

        const char* what() const noexcept override { return message.c_str(); }

        std::string message;
    };

    using test_fn = std::function<void()>;

    struct test_case
    {
        std::string name;
        test_fn fn;
    };

    inline std::vector<test_case>& registry();

    struct registrar
    {
        registrar(const char* name, test_fn fn)
        {
            registry().push_back(test_case{name, std::move(fn)});
        }
    };

    inline std::vector<test_case>& registry()
    {
        static std::vector<test_case> tests;
        return tests;
    }

    template <typename T> std::string stringify(const T& value)
    {
        std::ostringstream oss;
        oss << value;
        return oss.str();
    }

    [[noreturn]] inline void fail(const std::string& message, const char* file, int line)
    {
        throw failure(std::string(file) + ":" + std::to_string(line) + ": " + message);
    }

    template <typename A, typename B>
    void check_eq(const A& actual,
                  const B& expected,
                  const char* actual_expr,
                  const char* expected_expr,
                  const char* file,
                  int line)
    {
        if (!(actual == expected))
        {
            fail(std::string("expected ") + actual_expr + " == " + expected_expr +
                     "\n  actual:   " + stringify(actual) + "\n  expected: " + stringify(expected),
                 file,
                 line);
        }
    }

    template <typename A, typename B>
    void check_ne(const A& actual,
                  const B& expected,
                  const char* actual_expr,
                  const char* expected_expr,
                  const char* file,
                  int line)
    {
        if (actual == expected)
        {
            fail(std::string("expected ") + actual_expr + " != " + expected_expr +
                     "\n  both: " + stringify(actual),
                 file,
                 line);
        }
    }

    inline int run_all()
    {
        int failed = 0;

        for (const test_case& tc : registry())
        {
            try
            {
                tc.fn();
                std::cout << "[ PASS ] " << tc.name << '\n';
            }
            catch (const failure& f)
            {
                failed++;
                std::cout << "[ FAIL ] " << tc.name << '\n' << f.what() << '\n';
            }
            catch (const std::exception& e)
            {
                failed++;
                std::cout << "[ FAIL ] " << tc.name << "\n  unexpected exception: " << e.what()
                          << '\n';
            }
            catch (...)
            {
                failed++;
                std::cout << "[ FAIL ] " << tc.name << "\n  unexpected unknown exception\n";
            }
        }

        const int total = static_cast<int>(registry().size());
        std::cout << "\n" << (total - failed) << "/" << total << " tests passed";

        if (failed > 0)
        {
            std::cout << " (" << failed << " failed)";
        }

        std::cout << '\n';

        return failed == 0 ? 0 : 1;
    }

} // namespace test

#define TEST_CASE(name)                                                                            \
    static void name();                                                                            \
    namespace                                                                                      \
    {                                                                                              \
        const ::test::registrar registrar_##name(#name, name);                                     \
    }                                                                                              \
    static void name()

#define CHECK(condition)                                                                           \
    do                                                                                             \
    {                                                                                              \
        if (!(condition))                                                                          \
        {                                                                                          \
            ::test::fail("check failed: " #condition, __FILE__, __LINE__);                         \
        }                                                                                          \
    } while (false)

#define CHECK_EQ(actual, expected)                                                                 \
    do                                                                                             \
    {                                                                                              \
        const auto& actual_value = (actual);                                                       \
        const auto& expected_value = (expected);                                                   \
        ::test::check_eq(actual_value, expected_value, #actual, #expected, __FILE__, __LINE__);    \
    } while (false)

#define CHECK_NE(actual, expected)                                                                 \
    do                                                                                             \
    {                                                                                              \
        const auto& actual_value = (actual);                                                       \
        const auto& expected_value = (expected);                                                   \
        ::test::check_ne(actual_value, expected_value, #actual, #expected, __FILE__, __LINE__);    \
    } while (false)

#define CHECK_THROWS_AS(expression, exception_type)                                                \
    do                                                                                             \
    {                                                                                              \
        bool caught = false;                                                                       \
        try                                                                                        \
        {                                                                                          \
            (void)(expression);                                                                    \
        }                                                                                          \
        catch (const exception_type&)                                                              \
        {                                                                                          \
            caught = true;                                                                         \
        }                                                                                          \
        catch (...)                                                                                \
        {                                                                                          \
        }                                                                                          \
        if (!caught)                                                                               \
        {                                                                                          \
            ::test::fail("expected " #exception_type " from " #expression, __FILE__, __LINE__);    \
        }                                                                                          \
    } while (false)
