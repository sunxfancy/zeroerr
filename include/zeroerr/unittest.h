#pragma once

// libc++ offers compatibility-only transitive includes through C++20.
// Suppress those while loading our explicit dependencies, then restore the
// caller's setting. This does not change standard-library types or ABI.
#pragma push_macro("_LIBCPP_REMOVE_TRANSITIVE_INCLUDES")
#ifndef _LIBCPP_REMOVE_TRANSITIVE_INCLUDES
#define _LIBCPP_REMOVE_TRANSITIVE_INCLUDES
#endif


#include "zeroerr/internal/config.h"
#include "zeroerr/assert.h"

#include "zeroerr/internal/time.h"
#include <iosfwd>
#include <initializer_list>
#include <new>
#include "zeroerr/string.h"
#include <utility>

ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH

#define ZEROERR_CREATE_TEST_FUNC(function, name, ...)                          \
    ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH                                      \
    static void                     function(zeroerr::TestContext*);           \
    static zeroerr::detail::regTest ZEROERR_NAMEGEN(_zeroerr_reg)(             \
        zeroerr::TestCase(name, __FILE__, __LINE__, function, {__VA_ARGS__})); \
    ZEROERR_SUPPRESS_COMMON_WARNINGS_POP;                                      \
    static void function(ZEROERR_UNUSED(zeroerr::TestContext* _ZEROERR_TEST_CONTEXT))

#define TEST_CASE(...) \
    ZEROERR_EXPAND(ZEROERR_CREATE_TEST_FUNC(ZEROERR_NAMEGEN(_zeroerr_testcase), __VA_ARGS__))

#define ZEROERR_CREATE_SUB_CASE(name, ...)                                           \
    zeroerr::SubCase(name, __FILE__, __LINE__, _ZEROERR_TEST_CONTEXT, {__VA_ARGS__}) \
        << [=](ZEROERR_UNUSED(zeroerr::TestContext * _ZEROERR_TEST_CONTEXT)) mutable

// The caller supplies the lambda body, so no diagnostic pragma may follow
// the lambda declarator (GCC rejects it before the opening brace).
#define SUB_CASE(...) ZEROERR_EXPAND(ZEROERR_CREATE_SUB_CASE(__VA_ARGS__))

#define ZEROERR_CREATE_TEST_CLASS(fixture, classname, funcname, name, ...)                   \
    class classname : public fixture {                                                       \
    public:                                                                                  \
        void funcname(zeroerr::TestContext*);                                                \
        void runFixture(zeroerr::TestContext* ctx) {                                         \
            try {                                                                            \
                zeroerr::detail::FixtureHook<                                                \
                    sizeof(zeroerrDetectSetUp<classname>(0)) == 1>::setup(this);             \
                funcname(ctx);                                                               \
            } catch (...) {                                                                  \
                zeroerr::detail::FixtureHook<                                                \
                    sizeof(zeroerrDetectTearDown<classname>(0)) == 1>::teardown(this);       \
                throw;                                                                       \
            }                                                                                \
            zeroerr::detail::FixtureHook<                                                    \
                sizeof(zeroerrDetectTearDown<classname>(0)) == 1>::teardown(this);           \
        }                                                                                    \
        template <typename F>                                                                \
        void invokeSetUp() {                                                                 \
            static_cast<F*>(this)->SetUp();                                                  \
        }                                                                                    \
        template <typename F>                                                                \
        void invokeTearDown() {                                                              \
            static_cast<F*>(this)->TearDown();                                               \
        }                                                                                    \
                                                                                             \
    private:                                                                                 \
        template <typename U>                                                                \
        static char (&zeroerrDetectSetUp(decltype(&U::SetUp)*))[1];                          \
        template <typename U>                                                                \
        static char (&zeroerrDetectSetUp(...))[2];                                           \
        template <typename U>                                                                \
        static char (&zeroerrDetectTearDown(decltype(&U::TearDown)*))[1];                    \
        template <typename U>                                                                \
        static char (&zeroerrDetectTearDown(...))[2];                                        \
    };                                                                                       \
    static void ZEROERR_CAT(call_, funcname)(zeroerr::TestContext * _ZEROERR_TEST_CONTEXT) { \
        classname instance;                                                                  \
        instance.runFixture(_ZEROERR_TEST_CONTEXT);                                          \
    }                                                                                        \
    static zeroerr::detail::regTest ZEROERR_NAMEGEN(_zeroerr_reg)(                           \
        zeroerr::TestCase(name, __FILE__, __LINE__, ZEROERR_CAT(call_, funcname),            \
                          {__VA_ARGS__}));                                                   \
    inline void classname::funcname(ZEROERR_UNUSED(zeroerr::TestContext* _ZEROERR_TEST_CONTEXT))

#define TEST_CASE_FIXTURE(fixture, ...)                                                                      \
    ZEROERR_EXPAND(ZEROERR_CREATE_TEST_CLASS(fixture, ZEROERR_NAMEGEN(ZEROERR_CAT(fixture, _zeroerr_class)), \
                                             ZEROERR_NAMEGEN(ZEROERR_CAT(fixture, _zeroerr_test_method)),    \
                                             __VA_ARGS__))


#define ZEROERR_HAVE_SAME_OUTPUT _ZEROERR_TEST_CONTEXT->save_output();

#ifndef ZEROERR_DISABLE_BDD
#define SCENARIO(...) TEST_CASE("Scenario: " __VA_ARGS__)
#define GIVEN(...)    SUB_CASE("given: " __VA_ARGS__)
#define WHEN(...)     SUB_CASE("when: " __VA_ARGS__)
#define THEN(...)     SUB_CASE("then: " __VA_ARGS__)
#endif

namespace zeroerr {

class IReporter;
// Test metadata and argument lists own their elements. Empty lists do not allocate.
template <class T>
class TestList {
    T* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;

    explicit TestList(std::size_t capacity) : capacity_(capacity) {
        if (!capacity) return;
        if (capacity > std::size_t(-1) / sizeof(T)) throw std::bad_array_new_length();
#if defined(__cpp_aligned_new)
        data_ = static_cast<T*>(::operator new(sizeof(T) * capacity, std::align_val_t(alignof(T))));
#else
        static_assert(alignof(T) <= alignof(std::max_align_t), "Over-aligned tests require C++17");
        data_ = static_cast<T*>(::operator new(sizeof(T) * capacity));
#endif
    }

public:
    using value_type = T;
    TestList() = default;
    TestList(std::initializer_list<T> values) : TestList(values.size()) {
        for (const auto& value : values) push_back(value);
    }
    TestList(const TestList& other) : TestList(other.size()) {
        for (const auto& value : other) push_back(value);
    }
    // Accept existing vectors of decorators and command-line arguments.
    template <class Range, typename std::enable_if<
        std::is_same<typename Range::value_type, T>::value, int>::type = 0>
    TestList(const Range& values) : TestList(values.size()) {
        for (const auto& value : values) push_back(value);
    }
    TestList(TestList&& other) noexcept { swap(other); }
    TestList& operator=(TestList other) noexcept {
        swap(other);
        return *this;
    }
    ~TestList() {
        clear();
#if defined(__cpp_aligned_new)
        ::operator delete(data_, std::align_val_t(alignof(T)));
#else
        ::operator delete(data_);
#endif
    }
    void swap(TestList& other) noexcept {
        std::swap(data_, other.data_);
        std::swap(size_, other.size_);
        std::swap(capacity_, other.capacity_);
    }
    void clear() noexcept {
        while (size_) data_[--size_].~T();
    }
    void reserve(std::size_t capacity) {
        if (capacity <= capacity_) return;
        TestList next(capacity);
        for (auto& value : *this) next.push_back(std::move_if_noexcept(value));
        swap(next);
    }
    template <class... Args>
    T& emplace_back(Args&&... args) {
        if (size_ == capacity_) {
            // Materialize arguments before relocating any referenced elements.
            T value(std::forward<Args>(args)...);
            if (size_ > std::size_t(-1) / 2) throw std::bad_array_new_length();
            reserve(size_ ? size_ * 2 : 1);
            return emplace_back(std::move_if_noexcept(value));
        }
        ::new (static_cast<void*>(data_ + size_)) T(std::forward<Args>(args)...);
        return data_[size_++];
    }
    void push_back(const T& value) { emplace_back(value); }
    void push_back(T&& value) { emplace_back(std::move(value)); }
    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }
    T* begin() noexcept { return data_; }
    const T* begin() const noexcept { return data_; }
    T* end() noexcept { return size_ ? data_ + size_ : data_; }
    const T* end() const noexcept { return size_ ? data_ + size_ : data_; }
    T& operator[](std::size_t i) { return data_[i]; }
    const T& operator[](std::size_t i) const { return data_[i]; }
};

namespace detail {
[[noreturn]] void emptyTestCallback();
}

// Plain test functions need no allocation. Capturing callbacks are owned and
// cloned on copy so mutable state is never accidentally shared between tests.
template <class... Args>
class TestCallback {
    using Function = void (*)(Args...);
    struct Target {
        virtual ~Target() = default;
        virtual Target* clone() const = 0;
        virtual void invoke(Args... args) = 0;
    };
    template <class F>
    struct Capture final : Target {
        F fn;
        explicit Capture(const F& f) : fn(f) {}
        Target* clone() const override { return new Capture(fn); }
        void invoke(Args... args) override { fn(args...); }
    };
    Function function_ = nullptr;
    Target* target_ = nullptr;

public:
    TestCallback() = default;
    TestCallback(Function fn) noexcept : function_(fn) {}
    template <class F, class = decltype(std::declval<F&>()(std::declval<Args>()...))>
    TestCallback(F fn) : target_(new Capture<F>(fn)) {}
    TestCallback(const TestCallback& other)
        : function_(other.function_), target_(other.target_ ? other.target_->clone() : nullptr) {}
    TestCallback(TestCallback&& other) noexcept : function_(other.function_), target_(other.target_) {
        other.function_ = nullptr;
        other.target_ = nullptr;
    }
    TestCallback& operator=(TestCallback other) noexcept {
        std::swap(function_, other.function_);
        std::swap(target_, other.target_);
        return *this;
    }
    ~TestCallback() { delete target_; }
    explicit operator bool() const noexcept { return function_ || target_; }
    void operator()(Args... args) const {
        if (function_) function_(args...);
        else if (target_) target_->invoke(args...);
        else detail::emptyTestCallback();
    }
};

struct TestCase;
class Decorator;

/**
 * @brief TestContext is a class that holds the test results and reporter context.
 * There are 8 different matrices that are used to store the test results.
 * * passed    : Number of passed tests
 * * warning   : Number of tests that passed with warning
 * * failed    : Number of failed tests
 * * skipped   : Number of skipped tests
 * * passed_as : Number of passed tests in assertion
 * * warning_as: Number of tests that passed with warning in assertion
 * * failed_as : Number of failed tests in assertion
 * * skipped_as: Number of skipped tests in assertion
 */
class TestContext {
public:
    unsigned passed     = 0;
    unsigned warning    = 0;
    unsigned failed     = 0;
    unsigned skipped    = 0;
    unsigned passed_as  = 0;
    unsigned warning_as = 0;
    unsigned failed_as  = 0;
    unsigned skipped_as = 0;

    Duration duration;

    IReporter& reporter;

    /**
     * @brief Add the subtest results to the matrices.
     * @param local The local test context that will be added to the global context.
     * @return int  0 if the test passed, 1 if the test passed with warning, 2 if the test failed.
     */
    int add(TestContext& local);

    /**
     * @brief Reset the matrices to 0.
     */
    void reset();

    /**
     * @brief Save the output of the test to the correct_output_path as a golden file.
     */
    void save_output();

    /**
     * @brief Construct a new Test Context object
     * @param reporter The reporter object that will be used to report the test results.
     */
    TestContext(IReporter& reporter) : reporter(reporter) {}
    ~TestContext() = default;
};

/**
 * @brief UnitTest is a class that holds the test configuration.
 * There are several options that can be set to configure the test.
 * * silent          : If true, the test will not print the test results.
 * * run_bench       : If true, the test will run the benchmark tests.
 * * run_fuzz        : If true, the test will run the fuzz tests.
 * * list_test_cases : If true, the test will list the test cases.
 * * list_format     : The format used when listing test cases ("console" or "plain").
 * * no_color        : If true, the test will not print the test results with color.
 * * log_to_report   : If true, the test will log the test results to the report.
 * * show_help       : If true, print the command line usage and exit.
 * * invalid_args    : If true, a command line argument could not be parsed.
 * * correct_output_path : The path that the golden files will be saved.
 * * reporter_name   : The name of the reporter that will be used to report the test results.
 * * binary          : The binary name that will be used to run the test.
 * * filters         : The filters that will be used to filter the test cases.
 */
struct UnitTest {
    /**
     * @brief Parse the arguments to configure the test.
     * @param argc The number of arguments.
     * @param argv The arguments.
     * @return UnitTest& The test configuration.
     */
    UnitTest& parseArgs(int argc, const char** argv);

    /**
     * @brief Run the test.
     * @return int 0 if the test passed.
     */
    int run();

    /**
     * @brief Run the test with the given filter.
     * @param tc The test case that will be run.
     * @return true If the test passed.
     * @return false If the test failed.
     */
    bool run_filter(const TestCase& tc);

    bool            silent          = false;
    bool            run_bench       = false;
    bool            run_fuzz        = false;
    bool            list_test_cases = false;
    zeroerr::String     list_format     = "console";
    bool            no_color        = false;
    bool            log_to_report   = false;
    bool            show_help       = false;
    bool            invalid_args    = false;
    zeroerr::String     correct_output_path;
    zeroerr::String     reporter_name = "console";
    zeroerr::String     binary;
    // Internal worker flags used by timeout and Windows death-test isolation.
    bool            timeout_worker = false;
    int             death_index    = -1;
    // Fresh output directory for optional Clang per-test raw profiles.
    zeroerr::String     coverage_output;
    // Run collection and analysis together, like the optional fuzz mode.
    bool            run_coverage = false;
    TestList<zeroerr::String> coverage_arguments;
    struct Filters* filters = nullptr;
};

/**
 * @brief TestCase is a class that holds the test case information.
 * There are several fields that are used to store the test case information.
 * * name : The name of the test case.
 * * file : The file that the test case is defined.
 * * line : The line that the test case is defined.
 * * func : The function that will be run to test the test case.
 * * subcases : The subcases that are defined in the test case.
 */
struct TestCase {
    zeroerr::String                       name;
    zeroerr::String                       file;
    unsigned                          line;
    TestCallback<TestContext*> func;
    TestList<TestCase*>            subcases;
    TestList<Decorator*>           decorators;
    /**
     * @brief Compare the test cases.
     * @param rhs The test case that will be compared.
     * @return true If the test case is less than the rhs, otherwise false.
     */
    bool operator<(const TestCase& rhs) const;

    /**
     * @brief Construct a new Test Case object
     * @param name The name of the test case.
     * @param file The file that the test case is defined.
     * @param line The line that the test case is defined.
     */
    TestCase(zeroerr::String name, zeroerr::String file, unsigned line, TestList<Decorator*> decorators)
        : name(name), file(file), line(line), decorators(std::move(decorators)) {}

    /**
     * @brief Construct a new Test Case object
     * @param name The name of the test case.
     * @param file The file that the test case is defined.
     * @param line The line that the test case is defined.
     * @param func The function that will be run to test the test case.
     * @param decorators The decorators that will be used to decorate the test case.
     */
    TestCase(zeroerr::String name, zeroerr::String file, unsigned line,
             TestCallback<TestContext*> func, TestList<Decorator*> decorators)
        : name(name), file(file), line(line), func(std::move(func)), decorators(std::move(decorators)) {}
};


/**
 * @brief SubCase is a class that holds the subcase information.
 */
struct SubCase : TestCase {
    SubCase(zeroerr::String name, zeroerr::String file, unsigned line, TestContext* context,
            TestList<Decorator*> decorators);
    ~SubCase() = default;
    TestContext* context;
    void         operator<<(TestCallback<TestContext*> op);
};


template <typename T>
struct TestedObjects {
    void           add(T&& obj) { objects.push_back(std::forward<T>(obj)); }
    TestList<T> objects;
};


/**
 * @brief IReporter is an interface that is used to report the test results.
 * You can create a new reporter by inheriting this class and implementing the virtual functions.
 * The following events will be called once it happens during testing.
 * * testStart     : called when the test starts.
 * * testCaseStart : called when the test case starts.
 * * testCaseEnd   : called when the test case ends.
 * * subCaseStart  : called when the subcase starts.
 * * subCaseEnd    : called when the subcase ends.
 * * testEnd       : called when the test ends.
 */
class IReporter {
public:
    virtual ~IReporter() = default;

    virtual zeroerr::String getName() const = 0;

    // There are a list of events
    virtual void testStart()                                           = 0;
    virtual void testCaseStart(const TestCase& tc, std::stringbuf& sb) = 0;
    virtual void testCaseEnd(const TestCase& tc, std::stringbuf& sb, const TestContext& ctx,
                             int type)                                 = 0;
    virtual void subCaseStart(const TestCase& tc, std::stringbuf& sb)  = 0;
    virtual void subCaseEnd(const TestCase& tc, std::stringbuf& sb, const TestContext& ctx,
                            int type)                                  = 0;
    virtual void testEnd(const TestContext& tc)                        = 0;

    /**
     * @brief Create the reporter object with the given name.
     * @param name The name of the reporter. Available reporters are: console, xml.
     * @param ut The unit test object that will be used to configure the test.
     */
    static IReporter* create(const zeroerr::String& name, UnitTest& ut);

    IReporter(UnitTest& ut) : ut(ut) {}

protected:
    UnitTest& ut;
};

/**
 * @brief TestType is a enum describe the type of the test case.
 */
enum TestType { test_case = 1, sub_case = 1 << 1, bench = 1 << 2, fuzz_test = 1 << 3 };

namespace detail {

/**
 * @brief regTest is a class that is used to register the test case.
 * It will be used as global variables and the constructor will be called to register the test case.
 */
struct regTest {
    explicit regTest(const TestCase& tc, TestType type = test_case);
};

/**
 * @brief regReporter is a class that is used to register the reporter.
 * It will be used as global variables and the constructor will be called to register the reporter.
 */
struct regReporter {
    explicit regReporter(IReporter*);
};
}  // namespace detail


/**
 * @brief CombinationalTest is a class that is used to cross test a few lists of arguments.
 * One example
 * ```cpp
 *   TestArgs<int> a{1, 2, 3};
 *   TestArgs<int> b{4, 5, 6};
 *   CombinationalTest test([&]{
 *       CHECK(targetFunc(a, b) == (a+b));
 *   });
 *   test(a, b);
 * ```
 *
 * This will test the targetFunc with all the combinations of a and b, e.g. (1,4), (1,5), (1,6),
 * (2,4), (2,5) ... etc.
 */
class CombinationalTest {
public:
    CombinationalTest(TestCallback<> func) : func(std::move(func)) {}
    TestCallback<> func;

    template <typename T>
    void operator()(T& arg) {
        arg.reset();
        for (size_t i = 0; i < arg.size(); ++i, ++arg) {
            func();
        }
    }

    template <typename T, typename... Args>
    void operator()(T& arg, Args&... args) {
        arg.reset();
        for (size_t i = 0; i < arg.size(); ++i, ++arg) {
            operator()(args...);
        }
    }
};


/**
 * @brief TestArgs is a class that is used to store the test arguments.
 */
template <typename T>
class TestArgs {
public:
    TestArgs(std::initializer_list<T> args) : args(args) {}
    TestList<T> args;

    operator T() const { return args[index]; }
    TestArgs& operator++() {
        index++;
        return *this;
    }
    size_t size() const { return args.size(); }
    void   reset() { index = 0; }

private:
    int index = 0;
};


class Decorator {
public:
    // Called when the test registered, return true can block the test registering
    virtual bool onStartup(const TestCase&) { return false; }

    // Called when the test executing, return true can block the test execution
    virtual bool onExecution(const TestCase&) { return false; }

    // Called on each assertion, return true can skip the assertion
    virtual bool onAssertion() { return false; }

    // Called when the test finished, return true means the test containing changes
    virtual bool onFinish(const TestCase&, TestContext&) { return false; }

    // Positive values request runner-enforced timeouts, in seconds.
    virtual float limitSeconds() const { return 0.f; }
};

Decorator* skip(bool isSkip = true);
Decorator* timeout(float timeout = 0.1f);  // in seconds
Decorator* may_fail(bool isMayFail = true);
Decorator* should_fail(bool isShouldFail = true);

namespace detail {
template <bool Enable>
struct FixtureHook {
    template <typename T>
    static void setup(T*) {}
    template <typename T>
    static void teardown(T*) {}
};

template <>
struct FixtureHook<true> {
    template <typename T>
    static void setup(T* fixture) {
        fixture->template invokeSetUp<T>();
    }
    template <typename T>
    static void teardown(T* fixture) {
        fixture->template invokeTearDown<T>();
    }
};

void setDeathTestState(const char* binary, int death_index);
void setActiveTestName(const char* name);
// Runs statement in a child process. Success means the child died and, when
// message_regex is non-empty, its captured stderr matched that regex.
bool runDeathTest(const TestCallback<>& statement, const char* message_regex,
                  zeroerr::String& diagnostic);
}  // namespace detail

}  // namespace zeroerr

#ifdef ZEROERR_NO_ASSERT
#define CHECK_DEATH(...)
#define CHECK_DEATH_MATCH(...)
#define REQUIRE_DEATH(...)
#define REQUIRE_DEATH_MATCH(...)
#define ASSERT_DEATH(...)
#define ASSERT_DEATH_MATCH(...)
#else
#define ZEROERR_DEATH_TEST(level, statement, regex)                                            \
    ZEROERR_FUNC_SCOPE_BEGIN {                                                                 \
        zeroerr::assert_info info{zeroerr::assert_level::ZEROERR_CAT(level, _l),               \
                                  zeroerr::assert_throw::no_throw, false};                     \
        zeroerr::AssertionData assertion_data(__FILE__, __LINE__, #statement, info);           \
        zeroerr::String        death_diagnostic;                                               \
        bool                   died =                                                          \
            zeroerr::detail::runDeathTest([&]() { statement; }, regex, death_diagnostic);      \
        assertion_data.passed  = died;                                                         \
        assertion_data.message = death_diagnostic;                                             \
        zeroerr::detail::context_helper<                                                       \
            decltype(_ZEROERR_TEST_CONTEXT),                                                   \
            std::is_same<decltype(_ZEROERR_TEST_CONTEXT),                                      \
                         const bool>::value>::setContext(assertion_data, _ZEROERR_TEST_CONTEXT); \
        ZEROERR_PRINT_ASSERT(!died, level, " Death test failed: {}", death_diagnostic);        \
        assertion_data();                                                                      \
        ZEROERR_FUNC_SCOPE_RET(died);                                                          \
    }                                                                                          \
    ZEROERR_FUNC_SCOPE_END

#define CHECK_DEATH(statement) ZEROERR_DEATH_TEST(ZEROERR_CHECK_LEVEL, statement, "")
#define CHECK_DEATH_MATCH(statement, regex) ZEROERR_DEATH_TEST(ZEROERR_CHECK_LEVEL, statement, regex)
#define REQUIRE_DEATH(statement) ZEROERR_DEATH_TEST(ZEROERR_ERROR, statement, "")
#define REQUIRE_DEATH_MATCH(statement, regex) ZEROERR_DEATH_TEST(ZEROERR_ERROR, statement, regex)
#define ASSERT_DEATH(statement) ZEROERR_DEATH_TEST(ZEROERR_FATAL, statement, "")
#define ASSERT_DEATH_MATCH(statement, regex) ZEROERR_DEATH_TEST(ZEROERR_FATAL, statement, regex)
#endif

ZEROERR_SUPPRESS_COMMON_WARNINGS_POP

#pragma pop_macro("_LIBCPP_REMOVE_TRANSITIVE_INCLUDES")
