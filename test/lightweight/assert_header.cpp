#include "zeroerr/assert.h"
#include "forbidden_headers.h"

#if defined(LOG) || defined(TEST_CASE)
#error "Including assert.h pulled in logging or unit tests"
#endif
#if defined(__GLIBCXX__) && (defined(_GLIBCXX_FUNCTIONAL) || defined(_GLIBCXX_MAP) || \
    defined(_GLIBCXX_VECTOR) || defined(_GLIBCXX_ATOMIC))
#error "Unexpected standard library dependency in assert.h"
#endif

#include <functional>
#include <memory>
#include <unordered_set>

struct Diagnostic {
    Diagnostic* operator&() = delete;
};

int main() {
    Diagnostic value;
    auto diagnostic = zeroerr::detail::makeDiagnosticValue(value);
    if (diagnostic.object != std::addressof(value)) return 1;
    std::unordered_set<zeroerr::String> messages{zeroerr::format("{}", 42)};
    if (messages.count("42") != 1) return 2;
    REQUIRE(messages.size() == 1);
    zeroerr::Printer printer;
    printer(std::function<void()>{});
    return printer.str().find("nullptr") == zeroerr::String::npos ? 3 : 0;
}
