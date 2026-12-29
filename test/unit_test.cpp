#include <iostream>
#define ZEROERR_ENABLE_PFR
#include "zeroerr/std_adapter.h"
#include "zeroerr/assert.h"
#include "zeroerr/dbg.h"
#include "zeroerr/log.h"
#include "zeroerr/print.h"
#include "zeroerr/unittest.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
#include <string>
#include <thread>

using namespace zeroerr;

class A {
public:
    int add(int a, int b) {
        k = a + b;
        return k;
    }
    int k = 0;
};

void B(A* a, int b) {
    if (b == 5) return;
    if (a->k != b) a->k = b;
}


TestedObjects<A> collectA;


TEST_CASE("test class A") {
    A a;
    CHECK(a.add(1, 2) == 3);

    collectA.add(std::move(a));
}


TEST_CASE("test function B", should_fail()) {
    std::cerr << "sizeof(A): " << collectA.objects.size() << std::endl;
    for (auto& a : collectA.objects) {
        for (int b : {1, 2, 5}) {
            A a_copy = a;
            B(&a_copy, b);
            CHECK(a_copy.k == b);
        }
    }
}


TEST_CASE("assert match") {
    auto p = start_with("test");
    std::cerr << "🏁 p: " << p->match("test your string") << std::endl;
    CHECK(start_with("test")->match("test your string"));
}

TEST_CASE("assert combine matcher") {
    auto p = start_with("test") || start_with("check");

    dbg(p->match("test your string"));
    dbg(p->match("check your string"));
}


TEST_CASE("assert in if", should_fail()) {
    int a = 0;
    if (CHECK(a == 1)) {
        std::cerr << "a == 1" << std::endl;
    }
}

int f() {
    throw std::runtime_error("error");
}

int g() {
    return 0;
}


TEST_CASE("check exception", should_fail()) {
    REQUIRE_THROWS(f());
    CHECK_THROWS(g());
}


class test_fixture {
public:
    test_fixture() { std::cerr << "test_fixture()" << std::endl; }
    ~test_fixture() { std::cerr << "~test_fixture()" << std::endl; }

    int getK() { return 1; }
};

TEST_CASE_FIXTURE(test_fixture, "test fixture") { dbg(getK()); }


TEST_CASE("test sub cases", should_fail()) {
    SUB_CASE("sub case 1") { CHECK(1 == 1); };
    SUB_CASE("sub case 2") { CHECK(1 == 2); };
    SUB_CASE("sub case 3") { CHECK(2 == 2); };
}


TEST_CASE("match ostream") {
    // match output can be done in the following workflow
    // 1. user mark the test case which are comparing output use 'have_same_output'
    // 2. If the output is not exist, the result has been used as a correct verifier.
    // 3. If the output is exist, compare with it and report error if output is not match.
    std::cerr << "a = 100" << std::endl;

    ZEROERR_HAVE_SAME_OUTPUT;
}


TEST_CASE("traditional check macro", should_fail()) {
    int a = 1;
    int b = 2;
    CHECK_EQ(a, b);
}

// Regression: CHECK/REQUIRE with no message args must expand on Windows/clang
// (ZEROERR_PRINT_ASSERT previously required a pattern and failed with empty __VA_ARGS__).
TEST_CASE("assert empty message va_args") {
    std::string s = "x";
    CHECK(true);
    CHECK(!s.empty());
    REQUIRE(!s.empty());
    CHECK_EQ(s.empty(), false);
    CHECK(s.size() == 1, " expected size 1");
}

TEST_CASE("parsing arguments") {
    int argc = 2;
    const char* argvs[4][2] = {
        {"test", "-v"},
        {"test", "-q"},
        {"test", "--verbose"},
        {"test", "--quiet"},
    };

    zeroerr::UnitTest ut;

    ut.parseArgs(argc, argvs[0]);
    CHECK_EQ(ut.silent, false);

    ut.parseArgs(argc, argvs[1]);
    CHECK_EQ(ut.silent, true);

    ut.parseArgs(argc, argvs[2]);
    CHECK_EQ(ut.silent, false);

    ut.parseArgs(argc, argvs[3]);
    CHECK_EQ(ut.silent, true);
}

TEST_CASE("parsing filter arguments") {
    // Regression: --testcase-exclude= used to be swallowed by the --testcase
    // prefix check and parsed as an include filter, so exclusions never worked.
    const char* argv[] = {
        "test",
        "--testcase=^cli\\.keep$",
        "--testcase-exclude=^cli\\.skip.*",
        "--file=^.*\\.cpp$",
        "--file-exclude=^.*generated.*$",
    };

    zeroerr::UnitTest ut;
    ut.parseArgs(5, argv);

    // Name include filter applies.
    CHECK(ut.run_filter(zeroerr::TestCase("cli.keep", "src/main.cpp", 10, {})));
    CHECK(!ut.run_filter(zeroerr::TestCase("other.case", "src/main.cpp", 10, {})));
    // Name exclude filter actually excludes (bug: it used to be parsed as an
    // include filter with the bogus pattern "exclude=^cli\.skip", failing every
    // regex_match and silently filtering out all tests).
    CHECK(!ut.run_filter(zeroerr::TestCase("cli.skip.me", "src/main.cpp", 10, {})));
    // File include/exclude filters.
    CHECK(!ut.run_filter(zeroerr::TestCase("cli.keep", "src/generated.cpp", 10, {})));
    CHECK(!ut.run_filter(zeroerr::TestCase("cli.keep", "src/main.h", 10, {})));
}

TEST_CASE("parsing list and help options") {
    const char* argv[] = {"test", "--list-test-cases", "--list-format=plain", "--help"};
    zeroerr::UnitTest ut;
    ut.parseArgs(4, argv);
    CHECK(ut.list_test_cases);
    CHECK(ut.list_format == "plain");
    CHECK(ut.show_help);

    const char* argv_json[] = {"test", "--list-test-cases", "--list-format=json",
                               "--reporters=json", "--out=report.json"};
    zeroerr::UnitTest ut_json;
    ut_json.parseArgs(5, argv_json);
    CHECK(ut_json.list_test_cases);
    CHECK(ut_json.list_format == "json");
    CHECK(ut_json.reporter_name == "json");
    CHECK(ut_json.report_output == "report.json");

    const char* argv2[] = {"test", "-h"};
    zeroerr::UnitTest ut2;
    ut2.parseArgs(2, argv2);
    CHECK(ut2.show_help);

    const char* argv3[] = {"test", "-l"};
    zeroerr::UnitTest ut3;
    ut3.parseArgs(2, argv3);
    CHECK(ut3.list_test_cases);
}

TEST_CASE("parsing invalid arguments") {
    const char* argv[] = {"test", "--testcase=[unclosed"};
    zeroerr::UnitTest ut;
    ut.parseArgs(2, argv);
    CHECK(ut.invalid_args);

    const char* argv2[] = {"test", "--list-format="};
    zeroerr::UnitTest ut2;
    ut2.parseArgs(2, argv2);
    CHECK_EQ(ut2.invalid_args, false);
    CHECK_EQ(ut2.list_format, "");

    const char* argv3[] = {"test", "--out="};
    zeroerr::UnitTest ut3;
    ut3.parseArgs(2, argv3);
    CHECK(ut3.invalid_args);
}

enum class TestColor { Red, Green, Blue };

TEST_CASE("enum class in CHECK", should_fail()) {
    // Regression: enum class used to fail to compile in CHECK because the
    // printer fell back to `os << enum`, which has no operator<<. It now
    // prints the underlying numeric value.
    TestColor c = TestColor::Green;
    REQUIRE(c == TestColor::Red);
}

TEST_CASE("enum class in CHECK passes") {
    TestColor c = TestColor::Green;
    CHECK(c == TestColor::Green);
    CHECK(static_cast<int>(c) == 1);
}

TEST_CASE("smart pointers in CHECK") {
    std::unique_ptr<int> up(new int(7));
    CHECK(up != nullptr);
    CHECK(up);  // explicit operator bool must be honored

    std::shared_ptr<int> sp(new int(7));
    CHECK(sp != nullptr);
    CHECK(sp);
    CHECK(sp == sp);

    std::shared_ptr<int> empty;
    CHECK(!empty);
}

TEST_CASE("shared_ptr null in CHECK", should_fail()) {
    // Regression: CHECK(sp) used to pass silently for a null shared_ptr
    // because the explicit operator bool was not detected.
    std::shared_ptr<int> empty;
    REQUIRE(empty);
}

TEST_CASE("unique_ptr null in CHECK", should_fail()) {
    // Regression: CHECK(up) used to fail to compile (unique_ptr is not
    // copyable and the printer took its arguments by value).
    std::unique_ptr<int> up;
    REQUIRE(up);
}

TEST_CASE("LOG with move-only type") {
    std::unique_ptr<int> up(new int(42));
    LOG("up = {p}", std::move(up));
}

struct Node
{
    int val;
    const Node* next;
    bool operator==(const Node& other) const {
        return val == other.val && next == other.next;
    }
};

TEST_CASE("assertion", should_fail()) {
    // reference 

    int a = 1;
    const int &b = a;

    CHECK(b == 1);

    const Node n1{1, nullptr};
    Node n2{2, &n1};

    CHECK(n2 == n1);

    CHECK(n2.val == 0 AND n1.val == 0);
}

TEST_CASE("range", should_fail()) {
    float a = 2.5;
    CHECK(0.5 <= a < 3.0);
    CHECK(0.5 <= a <= 1.0);
}

static int targetFunc(int a, int b) {
    if (a == 3 && b == 5) return 7;
    return a + b;
}


TEST_CASE("combinational test args", should_fail()) {
    TestArgs<int> a{1, 2, 3};
    TestArgs<int> b{4, 5, 6};

    CombinationalTest test([&]{
        CHECK(targetFunc(a, b) == (a+b));
    });
    test(a, b);
}

TEST_CASE("check 0", should_fail()) {
    CHECK(0 == 1);
}


SCENARIO("vectors can be sized and resized", should_fail()) {
    GIVEN("A vector with some items") {
        std::vector<int> v(5);

        REQUIRE(v.size() == 5);
        REQUIRE(v.capacity() >= 5);

        WHEN("the size is increased") {
            v.resize(10);

            THEN("the size and capacity change") {
                CHECK(v.size() == 20);
                CHECK(v.capacity() >= 10);
            };
        };
        
        WHEN("the size is reduced") {
            v.resize(0);

            THEN("the size changes but not capacity") {
                CHECK(v.size() == 0);
                CHECK(v.capacity() >= 5);
            };
        };

        WHEN("more capacity is reserved") {
            v.reserve(10);

            THEN("the capacity changes but not the size") {
                CHECK(v.size() == 5);
                CHECK(v.capacity() >= 10);
            };
        };

        WHEN("less capacity is reserved") {
            v.reserve(0);

            THEN("neither size nor capacity are changed") {
                CHECK(v.size() == 10);
                CHECK(v.capacity() >= 5);
            };
        };
    };
}


TEST_CASE("Test may fail", may_fail()) {
    CHECK(0 == 1);
}

TEST_CASE("Test should fail", should_fail()) {
    REQUIRE(0 == 1);
}

TEST_CASE("Test skip", skip()) {
    CHECK(0 == 1);
}

TEST_CASE("Test timeout", timeout(0.50f)) {
    std::this_thread::sleep_for(std::chrono::duration<double>(0.05));
}

TEST_CASE("Test timeout exceeded", should_fail(), timeout(0.05f)) {
    std::this_thread::sleep_for(std::chrono::duration<double>(0.40));
}

static int g_fixture_teardown = 0;

struct AutoFixture {
protected:
    int value = 0;
    void SetUp() { value = 17; }
    void TearDown() { g_fixture_teardown = value; }
};

TEST_CASE_FIXTURE(AutoFixture, "fixture auto setup") { REQUIRE(value == 17); }

TEST_CASE("fixture teardown ran") { REQUIRE(g_fixture_teardown == 17); }

static void die_with_abort() { std::abort(); }

static void die_with_message() {
    std::fputs("zeroerr-death-marker\n", stderr);
    std::abort();
}

TEST_CASE("death abort") { REQUIRE_DEATH(die_with_abort()); }

TEST_CASE("death message match") { REQUIRE_DEATH_MATCH(die_with_message(), "zeroerr-death-marker"); }

TEST_CASE("death survives", should_fail()) { REQUIRE_DEATH((void)0); }

