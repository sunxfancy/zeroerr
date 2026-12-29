# ZeroErr

[![Standard](https://img.shields.io/badge/C%2B%2B%2FCUDA-11%2F14%2F17%2F20-blue)](https://en.wikipedia.org/wiki/C%2B%2B#Standardization) [![download](https://img.shields.io/badge/-Download-brightgreen)](https://raw.githubusercontent.com/sunxfancy/zeroerr/master/zeroerr.hpp) [![Chinese-Readme](https://img.shields.io/badge/%E4%B8%AD%E6%96%87-Readme-blue)](./Readme.zh.md)
[![TryItOnline](https://img.shields.io/badge/TryItOnline-purple)](https://replit.com/@sunxfancy/ZeroErr-Demo#main.cpp)

Hope you get 0 errors and 0 warnings everyday!

![](./docs/fig/zeroerr.jpg)

ZeroErr is an assertion library, a lightweight unit testing framework, a structured logger, and a generic printer. The pieces share one interface, so they can be used separately or together.

[English documentation](https://sunxfancy.github.io/zeroerr/en/html/) | [项目文档](https://sunxfancy.github.io/zeroerr/zh/html/) | [Documentation index](docs/README.md) | [Logging benchmarks](./benchmark/log/README.md)

The project is still experimental. APIs may change. Production use is not recommended yet.

## Documentation

Start with the [documentation index](docs/README.md). The tutorial sequence is:

1. [Introduction](docs/pages/en/1.introduction.md)
2. [Get started](docs/pages/en/2.get-started.md)
3. [Assertions](docs/pages/en/3.assertion.md)
4. [Logging](docs/pages/en/4.log.md)
5. [Printing](docs/pages/en/5.print.md)
6. [Unit testing](docs/pages/en/6.unittest.md)
7. [Fuzz testing](docs/pages/en/7.fuzz.md)
8. [Per-test coverage](docs/pages/en/8.coverage.md)
9. [Combining the pieces](docs/pages/en/9.mix-functions.md)

Also see [header dependencies](docs/dependencies.md), [CI and releases](docs/releasing.en.md), and [contributing](Contributing.en.md).

## Quick start

Single header: define `ZEROERR_IMPLEMENTATION` in one source file, then include `zeroerr.hpp`.

```cpp
#define ZEROERR_IMPLEMENTATION
#include "zeroerr.hpp"

TEST_CASE("addition") {
    CHECK(1 + 1 == 2);
}
```

CMake: add this repository as a subdirectory and link `zeroerr`. Include modular headers such as `zeroerr/assert.h` when you only need part of the library.

```sh
cmake -DCMAKE_BUILD_TYPE=Release -B build -S .
cmake --build build
```

Optional modules such as fuzzing stay off until you define `ZEROERR_ENABLE_FUZZTEST` or include `zeroerr/fuzztest.h`. Details are in [Get started](docs/pages/en/2.get-started.md).

## Why ZeroErr

Catch2, doctest, Boost.Test, and cpputest already cover common unit tests. glog and spdlog are easy loggers. ZeroErr focuses on three gaps:

1. **Generic printing.** Containers, nested structures, and pointers print without handwritten formatters. Custom types can use `operator<<` or a `PrinterExt` rule.
2. **Combined assertions, logs, and tests.** A failed assertion can be recorded in the log and in the test report. Tests can also read structured log fields.
3. **Fuzzing and coverage on the same runner.** `FUZZ_TEST_CASE` uses built-in domains. Clang builds can collect per-test coverage with `--coverage`.

The [introduction](docs/pages/en/1.introduction.md) walks through those examples with screenshots.

## Features

- Include only the headers you need.
- Optional thread safety and several log flush policies, including bounded async writes.
- `dbg` for quick inspection of any expression.
- Color on the terminal, plain text in files.
- doctest-style `TEST_CASE`, fixtures, BDD macros, death tests, and timeouts.
- JSON, JUnit, TAP, and XML reporters.
- Built-in fuzz domains, shrinking, and corpus I/O. libFuzzer is optional.
- Optional Clang per-test function, region, and branch-outcome coverage.

`CHECK` failures are test errors by default and leave the current case. Define `ZEROERR_CHECK_AS_WARN` for both the library and its consumers to restore warning-only checks. `ZEROERR_CHECK_AS_ERROR` remains accepted and is the default policy.

## Build options

| Option | Default | Meaning |
| --- | --- | --- |
| `COLORFUL_OUTPUT` | `AUTO` | Color mode: `AUTO`, `ON`, or `OFF` |
| `ENABLE_THREAD_SAFE` | `ON` | Thread-safe logging and tests |
| `ENABLE_AUTO_INIT` | `ON` | Initialize runtime state at process start |
| `USE_MOLD` | `ON` | Use the mold linker when it is available |
| `BUILD_EXAMPLES` | `OFF` | Build examples |
| `BUILD_TEST` | `OFF` | Build the test suite |
| `BUILD_DOC` | `OFF` | Build Doxygen documentation |
| `ZEROERR_ENABLE_COVERAGE` | `OFF` | Clang per-test coverage |

## CppCon 24 talk

The design notes are in [this CppCon 24 talk](https://youtu.be/otSPZyXqY_M?si=LLSHh8gkfCiQk983).

[![](docs/fig/video-screenshot.png)](https://youtu.be/otSPZyXqY_M?si=LLSHh8gkfCiQk983)

## Logo

Thanks to the `tiv` tool: https://github.com/stefanhaustein/TerminalImageViewer
