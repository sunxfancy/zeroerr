# Header dependencies and optional modules

Chinese version: [dependencies.zh.md](https://github.com/sunxfancy/zeroerr/blob/dev/docs/dependencies.zh.md).

A normal translation unit may include `zeroerr.hpp` (or modular `zeroerr.h`) without defining `ZEROERR_IMPLEMENTATION`. Assertions, logging, printing and unit tests are available by default. Core text storage uses `zeroerr::String`; `Printer::os` is a `zeroerr::StringBuffer`.

Default consumer headers avoid `<cstdio>`, `<cstring>`, `<cerrno>`, `<map>`, `<vector>`, `<functional>`, `<atomic>`, `<tuple>` and the implementations of `<string>`, `<ostream>`, `<iostream>`, `<sstream>`, `<chrono>`, `<regex>`, `<mutex>` or `<complex>`. This is not a promise of no standard library: core declarations still use lightweight facilities including type traits, utilities and exceptions. `<iosfwd>` supplies forward declarations for the reporter interface. Transitive dependencies can differ by standard-library vendor; `test/lightweight/forbidden_headers.h` checks the supported header guards to catch regressions.

Define the following macros before including the umbrella header to enable optional modules:

- `ZEROERR_ENABLE_BENCHMARK`: benchmarking (including its table rendering implementation).
- `ZEROERR_ENABLE_FUZZTEST`: fuzz testing, domains and serialization. `Run` uses the built-in domain driver; libFuzzer is optional. Struct domains additionally need `ZEROERR_ENABLE_PFR` and C++14 or later.
- `ZEROERR_ENABLE_TABLE`: tables.
- `ZEROERR_ENABLE_STD_ADAPTER`: standard stream insertion and common manipulators. This explicitly includes string and stream headers.

With modular headers, explicitly include `zeroerr/benchmark.h`, `zeroerr/fuzztest.h`, `zeroerr/table.h` or `zeroerr/std_adapter.h` instead. Enable optional modules consistently where their definitions are needed, including the single implementation translation unit. Defining `ZEROERR_IMPLEMENTATION` alone does not enable optional modules.

## Selecting individual headers

Use `<zeroerr/assert.h>`, `<zeroerr/print.h>` or `<zeroerr/format.h>` directly
when you only need that functionality. These headers do not request logging or
the test runner. Include `<functional>` for your own uses of `std::function` and
`<memory>` for standard smart pointers. The String hash specialization only
needs the declaration of `std::hash` from `<typeindex>`. The diagnostic printer
uses the compiler's address-of builtin when available and falls back to
`std::addressof` from `<memory>` otherwise.

## Runtime boundary

Linux and macOS debugger detection is implemented in `src/console.cpp`.
A caller-defined `IS_DEBUGGER_ACTIVE()` still takes precedence in its translation
unit. String serialization delegates byte copying to `src/serialization.cpp`.
Applications using C library facilities should include their own headers.
Optional modules can still pull these headers in through standard library dependencies.

Exactly one translation unit may define `ZEROERR_IMPLEMENTATION` before including `zeroerr.hpp`, or the application can link the compiled library. This implementation is allowed to include standard-library runtime facilities: streams and strings for test capture, reports and file output; regex for test filtering; chrono for timing; mutex for synchronization; and standard exceptions for error reporting. These dependencies are intentionally confined to implementation sources. Optional fuzz/benchmark/table modules may add further dependencies when explicitly enabled.

## Compatibility and migration

### Logging and test registration

The default umbrella headers still enable logging and the test runner.
Implementation files can use the standard containers and callbacks. Consumers
should include the headers for any standard types they use themselves. Rebuild
the library and all consumers together because these public types changed ABI.

- `LogStream` keeps its mutex and atomic tail in private implementation state.
  Thread-safe builds keep the tail atomic. Stream and lane locks protect
  block publication. Rebuild the library and its consumers when changing this layout.
- `LogMessageImpl::args` now stores arguments inline by index. Callers using
  `std::get` directly on that member should use `getRawLog` or `getData` for
  named fields instead. To print or log a `std::tuple`, include `<tuple>` in
  the application. Both include orders work. Fuzz testing still needs `<tuple>`.
- `LogInfo::names` and `LogMessage::getData()` use `LogFields<int>` and
  `LogFields<String>`. They support ordered read-only iteration, `find`, `count`,
  `at`, `operator[]`, `size` and `empty`. Inserting a key can invalidate pointers,
  iterators and references. A custom `LogMessage` subclass must change its
  override's return type. Callers can use `auto fields = message.getData();` or
  copy into a `std::map<zeroerr::String, zeroerr::String>` after including `<map>`.
- Test arguments, tested objects, decorators, subcases and coverage arguments
  use `TestList<T>`. It owns the elements and provides iteration, indexing,
  `size`, `empty`, `clear`, `reserve`, `push_back` and `emplace_back`. Existing
  decorator vectors can still be passed to test constructors.
- `TestCallback<TestContext*>` and `TestCallback<>` accept plain functions and
  copyable callables including capturing lambdas. Copying a callback copies
  its captured state. Empty invocation throws `std::bad_function_call`.

These types cover the operations used by ZeroErr. Code relying on other
standard container members or binding references to the old types needs to
adapt. Optional modules such as fuzzing can still include the standard headers.

### Text and timing

Common assertion, log, test and formatting call syntax is retained. String results and stored names/messages now use `zeroerr::String`, which provides `data()`, `size()`, `c_str()`, concatenation and common search operations. Conversions to and from compatible owning string types are templates; applications using `std::string` must include `<string>` themselves. This is a source migration for explicitly typed callbacks, containers and reference bindings, and an ABI change: rebuild all library consumers together.

`Printer` captures into its own `StringBuffer` by default. `Printer(stream)` still attaches a supplied stream with `write` and `flush` methods; the caller includes that stream's headers. The legacy `use_stringstream` flag now indicates capture mode. Extensions using `P.os << value` work for core supported values. Include `zeroerr/std_adapter.h` for standard stream-only custom types and common manipulators. `StringBuffer` is not a complete `std::ostream`: native `std::ostream&` APIs need an explicit temporary stream and then a buffer write; locale and all standard formatting flags are not emulated.

Public timing fields use `zeroerr::Duration` (seconds, with `count()`) and `zeroerr::Timestamp` (nanoseconds). Code explicitly naming their former chrono types must adapt. Core type definitions do not depend on which standard headers the application included first.

## Verification

`cmake -S test/lightweight -B build-lightweight`, followed by a build and CTest, checks modular and single-header consumers, include order, internal string behavior, XML reporting and explicitly enabled optional modules. The runtime translation unit is deliberately outside the forbidden-header check.

For libc++ versions with compatibility transitive includes, core headers temporarily set `_LIBCPP_REMOVE_TRANSITIVE_INCLUDES` while loading their explicit standard dependencies, then restore the caller's setting with `push_macro`/`pop_macro`. This suppresses incidental compatibility includes without changing library types or the caller's configuration.

## Header compile-time benchmark

Run from the repository root with Python 3 and GCC, Clang or MSVC (developer shell).
The default compiler is `CXX` or `c++`. Pass a single executable name or path.

```sh
python3 scripts/benchmark-headers.py
python3 scripts/benchmark-headers.py --compiler g++ --units 10 --rounds 5 --json headers.json
python3 scripts/benchmark-headers.py --minimal --headers zeroerr/assert.h zeroerr/log.h
python3 scripts/benchmark-headers.py --single-header --json headers-hpp.json
python3 scripts/benchmark-headers.py --single-header --previous build/previous.hpp --rounds 5
python3 scripts/benchmark-headers.py --std 20 --minimal --previous build/previous.hpp --rounds 5
python3 scripts/benchmark-headers.py --all
```

The default run compiles five independent C++17 files that sort and sum a vector.
It measures the same sources without ZeroErr, with `<zeroerr.h>` from `include/`,
and with the repository's `<zeroerr.hpp>`. Regenerate the latter after modular
header edits if comparing the same revision. Each include follows the standard
headers so shared dependencies are already present. Use `--minimal` for a function
returning an integer with no other includes. `--all` adds each public header
directly under `include/zeroerr/` as a separate case.

Each case warms up once on one file. Three measured rounds rotate the starting
case and compile every file serially to an object with optimization off and
ccache disabled. **batch ms** is the median wall time for the whole batch,
including compiler startup. **delta ms** and **change** compare this median
with the baseline median. **ms/unit added** divides the difference by the file
count. Prefer this absolute cost when the baseline is small. JSON output includes
each round's batch time so you can check variability.

By default only consumer includes are measured. Use `--single-header` to compare
the baseline, ordinary `zeroerr.hpp` includes, and the same batch with
`ZEROERR_IMPLEMENTATION` defined in the first file only. The implementation
file's time is reported separately and already included in the last batch.
Its cost is spread across the file count in **ms/unit added**. Use the ordinary
include row to estimate the cost of adding another consumer.

For a before/after comparison, save a copy of the original amalgamation
(e.g. `cp zeroerr.hpp build/previous.hpp`) before editing and regenerating it.
Pass that path to `--previous`. Add `--single-header` for implementation timing. Both revisions run in the
same rotation. The previous revision is labeled `previous.hpp` and all deltas
are relative to the shared baseline without ZeroErr.

All modes exclude linking and explicit calls to ZeroErr APIs.
Overlapping dependencies make individual header costs non-additive. Parallelism,
precompiled headers and the existing includes in your project affect actual
build times.
