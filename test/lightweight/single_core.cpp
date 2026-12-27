// clang-format off: the guard must run after the library include.
#include "zeroerr.hpp"
#define ZEROERR_TEST_CORE_USES_MEMORY
#include "forbidden_headers.h"
// clang-format on


#ifdef BENCHMARK
#error Benchmark must be explicitly enabled
#endif
#ifdef FUZZ_TEST_CASE
#error Fuzz tests must be explicitly enabled
#endif
int other_printer_size();
TEST_CASE("default core printing and logging") {
    zeroerr::Printer print;
    print.isCompact  = true;
    print.line_break = "";
    CHECK(print(1, "hello").str() == "1 \"hello\"");
    CHECK(zeroerr::format("{} {}", 12, "value") == "12 value");
    CHECK(other_printer_size() == sizeof(zeroerr::Printer));
    LOG("lightweight {value}", 7);
    INFO("context", 12);
    CHECK(1 == 1);
}

#include "../smart_character_pointer_cases.h"

TEST_CASE("comparison macros preserve evaluation in the single header") {
    int left = 0, right = 0;
    REQUIRE_EQ(++left, ++right);
    REQUIRE_EQ(left, 1);
    REQUIRE_EQ(right, 1);
    REQUIRE_NE(left, right + 1);
    REQUIRE_LT(left, right + 1);
    REQUIRE_LE(left, right);
    REQUIRE_GT(left + 1, right);
    REQUIRE_GE(left, right);
}

// Applications can still include standard headers after ZeroErr.
#include <functional>
#include <map>
#include <vector>

TEST_CASE("structured log fields remain sorted, searchable and independently owned") {
    zeroerr::LogInfo info(__FILE__, __func__, "{z} {a}", "test", __LINE__, 0, zeroerr::LOG_l);
    zeroerr::LogMessageImpl<int, int> message(42, 7);
    message.info = &info;
    const zeroerr::LogMessage& base = message;
    auto fields = base.getData();
    REQUIRE(fields.size() == 2);
    REQUIRE(fields.begin()->first == "a");
    REQUIRE(fields.at("z") == "42");
    REQUIRE(fields.find("missing") == fields.end());
    REQUIRE(*static_cast<int*>(base.getRawLog("a")) == 7);
    auto copy = fields;
    copy["a"] = "new";
    std::map<zeroerr::String, zeroerr::String> standard = fields;
    REQUIRE(standard.at("a") == "7");
}

TEST_CASE("test callbacks copy captured state and accept decorator vectors") {
    int calls = 0;
    int state = 0;
    std::vector<zeroerr::Decorator*> decorators{zeroerr::skip()};
    zeroerr::TestCase original("copy", __FILE__, __LINE__,
        [state, &calls](zeroerr::TestContext*) mutable { calls = ++state; }, decorators);
    auto copy = original;
    REQUIRE(copy.decorators.size() == 1);
    REQUIRE(copy.decorators[0] == decorators[0]);
    original.func(nullptr);
    original.func(nullptr);
    REQUIRE(calls == 2);
    copy.func(nullptr);
    REQUIRE(calls == 1);
    zeroerr::TestArgs<int> values{1, 2, 3};
    zeroerr::CombinationalTest combinations([&]() { calls += int(values); });
    combinations(values);
    REQUIRE(calls == 7);
    zeroerr::TestedObjects<zeroerr::String> objects;
    objects.add("one");
    objects.objects.push_back(objects.objects[0]);
    REQUIRE(objects.objects[1] == "one");
}

#include <tuple>

TEST_CASE("logging retains mixed arguments and supports user tuples") {
    auto pair = std::make_tuple(2, 3);
    zeroerr::LogInfo info(__FILE__, __func__, "{id} {pair} {text}", "test", __LINE__, 0, zeroerr::LOG_l);
    zeroerr::LogMessageImpl<int, decltype(pair), zeroerr::String> original(1, pair, "saved");
    original.info = &info;
    auto moved = std::move(original);
    REQUIRE(moved.str() == "1 (2, 3) saved");
    REQUIRE(moved.getData().at("pair") == "(2, 3)");
    REQUIRE(std::get<1>(*static_cast<decltype(pair)*>(moved.getRawLog("pair"))) == 3);
    zeroerr::LogMessageImpl<> empty;
    zeroerr::LogInfo literal(__FILE__, __func__, "literal {braces}", "test", __LINE__, 0, zeroerr::LOG_l);
    empty.info = &literal;
    REQUIRE(empty.str() == "literal {braces}");
}

TEST_CASE("debug expressions select the last argument") {
    int n = 2;
    zeroerr::get_last("skip", 1, n) = 7;
    REQUIRE(n == 7);
    REQUIRE(dbg(1, 2, n) == 7);
}

#ifdef __linux__
#include <cerrno>
TEST_CASE("debugger detection preserves errno") {
    errno = EDOM;
    (void)isDebuggerActive();
    const int saved = errno;
    REQUIRE(saved == EDOM);
}
#endif
