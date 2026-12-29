#include "zeroerr/assert.h"
#include "zeroerr/log.h"
#include "zeroerr/unittest.h"

TEST_CASE("export.pass") {
    LOG("export log {value}", 7);
    CHECK(1 + 1 == 2);
}

TEST_CASE("export.fail") { CHECK(1 + 1 == 3); }

TEST_CASE("export.skip", zeroerr::skip()) { CHECK(false); }

TEST_CASE("export.sub") {
    SUB_CASE("inner") { CHECK(2 + 2 == 4); };
}
