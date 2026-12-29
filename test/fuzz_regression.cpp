#ifndef ZEROERR_ENABLE_PFR
#define ZEROERR_ENABLE_PFR
#endif
#ifdef ZEROERR_FUZZ_REGRESSION_SINGLE_HEADER
#define ZEROERR_NO_MAIN
#define ZEROERR_DISABLE_AUTO_INIT
#define ZEROERR_IMPLEMENTATION
#define ZEROERR_ENABLE_FUZZTEST
#include "zeroerr.hpp"
#else
#include "zeroerr/fuzztest.h"
#endif

#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <forward_list>
#include <fstream>
#include <list>
#include <map>
#include <memory>
#if defined(__cplusplus) && __cplusplus >= 201703L
#include <optional>
#include <variant>
#endif
#include <set>
#include <stdexcept>
#include <tuple>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(_WIN32)
#include <direct.h>
#else
#include <sys/stat.h>
#endif

// Expected fuzzing contract
// 1. Run() executes the target even when libFuzzer is unavailable.
// 2. Omitting WithDomains uses Arbitrary domains derived from the target signature.
// 3. Run(n) invokes the target n times when there are at most n seeds.
// 4. Every seed is executed, including when there are more seeds than n.
// 5. WithDomains / WithSeeds / Run can be chained; generated values stay inside the domains.
// 6. The same (count, seed) pair reproduces the same input sequence.
// 7. MutateData and RunOneTime accept serialized corpus and ignore malformed bytes.
// 8. Parsed InRange / ElementOf corpus stays inside the declared domain.
// 9. Exceptions thrown by the target propagate out of Run.
// 10. ReadCorpusFromDir loads serialized values from a corpus directory.
// 11. Function pointers and mutable lambdas are valid fuzz targets.
// 12. A failing input is recorded, written to disk, and shrunk.
// 13. Aggregate structs, enums, optional values, and smart pointers can be fuzzed.
// 14. Corpus directories can be written, reloaded, and replayed.
// 15. IR objects round-trip through the binary serializer.
// 16. Function references and ref-qualified call operators are valid fuzz targets.
// 17. Default Arbitrary domains cover arrays, nested strings, enums, and zero-argument targets.
// 18. Map, Filter, OneOf, Just, ArrayOf, and VariantOf stay inside their declared domains.
// 19. Long mutation and generation runs remain stable for nested containers.
// 20. Parsed and mutated corpora stay inside the domain after malformed input.

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template <class F>
static void throws(F action, const char* message) {
    try {
        action();
    } catch (...) {
        return;
    }
    throw std::runtime_error(message);
}

static void make_dir(const char* path) {
#if defined(_WIN32)
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
}

static void write_file(const std::string& path, const std::string& contents) {
    std::ofstream out(path.c_str(), std::ios::binary);
    if (!out) throw std::runtime_error("Failed to write corpus file");
    out << contents;
}

static void default_domains_and_run_count() {
    int calls = 0;
    int last  = 0;
    zeroerr::FuzzFunction(
        [&](int value) {
            ++calls;
            last = value;
        },
        nullptr)
        .Run(12, 7);
    require(calls == 12, "Default Arbitrary domains must execute Run(n) exactly n times");
    (void)last;

    calls = 0;
    zeroerr::FuzzFunction(
        [&](int left, std::string right) {
            ++calls;
            require(right.size() <= 100, "Default string domain stays within Arbitrary bounds");
            (void)left;
        },
        nullptr)
        .Run(8, 11);
    require(calls == 8, "Multi-argument default domains must execute");
}

static void explicit_domains_seeds_and_chain() {
    std::vector<int> seen;
    auto items = zeroerr::ContainerOf<std::vector<int>>(zeroerr::InRange<int>(0, 9));
    items.WithMaxSize(4);
    auto fuzz = zeroerr::FuzzFunction(
                    [&](int value, std::vector<int> generated) {
                        require(value >= 3 && value <= 5, "InRange values stay inside bounds");
                        require(generated.size() <= 4, "Container max size is respected");
                        for (size_t i = 0; i < generated.size(); ++i)
                            require(generated[i] >= 0 && generated[i] <= 9, "Inner domain bounds");
                        seen.push_back(value);
                    },
                    nullptr)
                    .WithDomains(zeroerr::InRange<int>(3, 5), items);
    fuzz.WithSeeds({{3, {1, 2}}, {5, {9}}});
    fuzz.Run(10, 21);
    require(seen.size() == 10, "Chained Run(10) executes 10 times when there are 2 seeds");
    bool saw_three = false, saw_five = false;
    for (size_t i = 0; i < seen.size(); ++i) {
        saw_three |= seen[i] == 3;
        saw_five |= seen[i] == 5;
    }
    require(saw_three && saw_five, "Every seed value must be executed");

    seen.clear();
    zeroerr::FuzzFunction([&](int value) { seen.push_back(value); }, nullptr)
        .WithDomains(zeroerr::InRange<int>(0, 100))
        .WithSeeds({{1}, {2}, {3}})
        .Run(2, 5);
    require(seen.size() == 3, "All seeds run even when Run(n) is smaller than the seed list");
    require(seen[0] == 1 && seen[1] == 2 && seen[2] == 3, "Seeds execute in the given order");
}

static void reproducibility() {
    std::vector<int> first, second, other;
    auto collect = [](std::vector<int>& out) {
        return [&out](int value) { out.push_back(value); };
    };
    zeroerr::FuzzFunction(collect(first), nullptr)
        .WithDomains(zeroerr::InRange<int>(0, 1000))
        .Run(16, 99);
    zeroerr::FuzzFunction(collect(second), nullptr)
        .WithDomains(zeroerr::InRange<int>(0, 1000))
        .Run(16, 99);
    zeroerr::FuzzFunction(collect(other), nullptr)
        .WithDomains(zeroerr::InRange<int>(0, 1000))
        .Run(16, 100);
    require(first == second, "The same seed must reproduce the same fuzz sequence");
    require(first.size() == 16, "Reproducible runs still honor the requested count");
    require(first != other, "Different seeds should be able to produce different sequences");
}

static void corpus_mutation_and_malformed_input() {
    int calls     = 0;
    int last      = 0;
    auto fuzz     = zeroerr::FuzzFunction([&](int value) {
                                          ++calls;
                                          last = value;
                                          require(value >= 0 && value <= 10, "Mutated values stay in range");
                                      },
                                      nullptr)
                    .WithDomains(zeroerr::InRange<int>(0, 10));
    const uint8_t garbage[] = {0xff, 0x00, 0x7b, 0x01};
    fuzz.RunOneTime(garbage, sizeof(garbage));
    require(calls == 1, "Malformed input still produces one in-domain execution");

    zeroerr::IRObject seed;
    seed.SetScalar(4);
    const zeroerr::String encoded = zeroerr::IRObject::ToString(seed);
    const zeroerr::String mutated =
        fuzz.MutateData(reinterpret_cast<const uint8_t*>(encoded.data()), encoded.size(), 512, 3);
    require(!mutated.empty(), "MutateData returns a serialized corpus");
    fuzz.RunOneTime(reinterpret_cast<const uint8_t*>(mutated.data()), mutated.size());
    require(calls == 2, "Mutated corpus can be executed");
    require(last >= 0 && last <= 10, "Executed mutation stays inside the domain");

    const zeroerr::String tiny =
        fuzz.MutateData(reinterpret_cast<const uint8_t*>(encoded.data()), encoded.size(), 1, 4);
    require(tiny.size() <= 1, "MutateData respects max_size");
}

static void parsed_corpus_stays_in_domain() {
    zeroerr::Rng rng(1);
    zeroerr::InRange<int> range(2, 6);
    zeroerr::IRObject too_big;
    too_big.SetScalar(50);
    int parsed = range.GetValue(range.ParseCorpus(too_big));
    require(parsed >= 2 && parsed <= 6, "Parsed InRange corpus is clamped into bounds");

    zeroerr::ElementOf<int> elements({2, 4, 6});
    zeroerr::IRObject bad_index;
    bad_index.SetScalar(99);
    int item = elements.GetValue(elements.ParseCorpus(bad_index));
    require(item == 2 || item == 4 || item == 6, "Parsed ElementOf corpus stays in the element set");
    for (int i = 0; i < 20; ++i) {
        uint64_t corpus = elements.GetRandomCorpus(rng);
        elements.Mutate(rng, corpus, i % 2 == 0);
        item = elements.GetValue(corpus);
        require(item == 2 || item == 4 || item == 6, "Mutated ElementOf corpus stays valid");
    }
}

static void failures_propagate_and_callables_work() {
    throws(
        [] {
            zeroerr::FuzzFunction([](int) { throw std::runtime_error("fuzz boom"); }, nullptr)
                .WithDomains(zeroerr::InRange<int>(0, 1))
                .Run(1, 1);
        },
        "Target exceptions must propagate out of Run");

    int calls = 0;
    struct Counter {
        int* calls;
        void operator()(int value) {
            ++*calls;
            require(value >= 0 && value <= 3, "Function object domain");
        }
    };
    Counter counter{&calls};
    zeroerr::FuzzFunction(counter, nullptr).WithDomains(zeroerr::InRange<int>(0, 3)).Run(4, 2);
    require(calls == 4, "Function objects are valid fuzz targets");

    calls     = 0;
    auto plus = [&](int value) mutable {
        ++calls;
        require(value == 1 || value == 2, "Mutable lambda domain");
    };
    zeroerr::FuzzFunction(plus, nullptr)
        .WithDomains(zeroerr::ElementOf<int>({1, 2}))
        .Run(5, 8);
    require(calls == 5, "Mutable lambdas are valid fuzz targets");
}

static int free_function_calls = 0;
static void free_target(int value) {
    ++free_function_calls;
    require(value >= -2 && value <= 2, "Free function domain");
}

static void function_pointers_and_maps() {
    free_function_calls = 0;
    zeroerr::FuzzFunction(free_target, nullptr).WithDomains(zeroerr::InRange<int>(-2, 2)).Run(6, 4);
    require(free_function_calls == 6, "Function pointers are valid fuzz targets");

    int calls = 0;
    auto maps = zeroerr::ContainerOf<std::map<int, std::string>>(
        zeroerr::PairOf(zeroerr::InRange<int>(0, 8), zeroerr::Arbitrary<std::string>()));
    maps.WithMaxSize(3);
    zeroerr::FuzzFunction(
        [&](std::map<int, std::string> values) {
            ++calls;
            require(values.size() <= 3, "Map size bound");
        },
        nullptr)
        .WithDomains(maps)
        .Run(7, 6);
    require(calls == 7, "Associative container domains execute");
}

struct Point {
    int x;
    int y;
};

enum Shade { Light = 1, Dark = 2 };

static void failure_corpus_is_saved_and_shrunk() {
    const char* dir = "fuzz_failure_regression";
    make_dir(dir);
    auto items = zeroerr::ContainerOf<std::vector<int>>(zeroerr::InRange<int>(0, 9));
    items.WithMaxSize(8);
    throws(
        [&] {
            zeroerr::FuzzFunction(
                [](std::vector<int> values) {
                    if (values.size() >= 2) throw std::runtime_error("too many items");
                },
                nullptr)
                .WithDomains(items)
                .WithSeeds({{{1, 2, 3, 4, 5}}})
                .WithFailureDir(dir)
                .Run(1, 3);
        },
        "A failing fuzz target must still throw");
    require(!zeroerr::LastFuzzFailureCorpus().empty(), "Failing corpus is recorded");
    std::vector<zeroerr::String> files = zeroerr::ListCorpusFiles(dir);
    require(!files.empty(), "Failing corpus is written to the failure directory");
    zeroerr::IRObject parsed = zeroerr::IRObject::FromString(zeroerr::LastFuzzFailureCorpus());
    auto shrunk = zeroerr::IRObject::ToCorpus<std::tuple<std::vector<int>>>(parsed);
    require(std::get<0>(shrunk).size() == 2,
            "Shrink reduces a failing vector to the smallest failing size");
}

static void aggregate_enum_optional_and_pointers() {
#if ZEROERR_CXX_STANDARD >= 14
    zeroerr::Rng rng(4);
    auto point_domain = zeroerr::AggregateOf<Point, zeroerr::InRange<int>, zeroerr::InRange<int>>(
        zeroerr::InRange<int>(0, 3), zeroerr::InRange<int>(4, 6));
    Point point = point_domain.GetValue(point_domain.GetRandomCorpus(rng));
    require(point.x >= 0 && point.x <= 3 && point.y >= 4 && point.y <= 6, "Struct aggregate bounds");
    auto restored = point_domain.FromValue(point);
    Point again   = point_domain.GetValue(restored);
    require(again.x == point.x && again.y == point.y, "Struct aggregate round trip");

    int calls = 0;
    zeroerr::FuzzFunction(
        [&](Point value) {
            ++calls;
            require(value.x >= 0 && value.x <= 3, "Fuzzed struct field");
        },
        nullptr)
        .WithDomains(point_domain)
        .Run(5, 9);
    require(calls == 5, "Struct domains execute");
#else
    int calls = 0;
#endif

#if ZEROERR_CXX_STANDARD >= 17
    calls = 0;
    zeroerr::FuzzFunction(
        [&](Shade shade, std::optional<int> maybe, std::unique_ptr<int> ptr) {
            ++calls;
            require(shade == Light || shade == Dark, "Enum domain");
            if (maybe) require(*maybe >= 0 && *maybe <= 2, "Optional payload");
            if (ptr) require(*ptr >= 0 && *ptr <= 2, "Pointer payload");
        },
        nullptr)
        .WithDomains(zeroerr::ElementOf<Shade>({Light, Dark}),
                     zeroerr::OptionalOf(zeroerr::InRange<int>(0, 2)),
                     zeroerr::SmartPointerOf<std::unique_ptr<int>>(zeroerr::InRange<int>(0, 2)))
        .Run(8, 2);
    require(calls == 8, "Enum, optional, and pointer domains execute");
#else
    calls = 0;
    zeroerr::FuzzFunction(
        [&](Shade shade, std::unique_ptr<int> ptr) {
            ++calls;
            require(shade == Light || shade == Dark, "Enum domain");
            if (ptr) require(*ptr >= 0 && *ptr <= 2, "Pointer payload");
        },
        nullptr)
        .WithDomains(zeroerr::ElementOf<Shade>({Light, Dark}),
                     zeroerr::SmartPointerOf<std::unique_ptr<int>>(zeroerr::InRange<int>(0, 2)))
        .Run(8, 2);
    require(calls == 8, "Enum and pointer domains execute");
#endif
}

static void corpus_directories_round_trip() {
    const char* dir = "fuzz_write_corpus_regression";
    make_dir(dir);
    zeroerr::WriteCorpusToDir(dir, std::vector<int>{3, 8});
    std::vector<int> loaded = zeroerr::ReadCorpusFromDir<int>(dir);
    require(loaded.size() == 2, "WriteCorpusToDir stores every value");

    std::vector<int> seen;
    zeroerr::FuzzFunction([&](int value) { seen.push_back(value); }, nullptr)
        .WithDomains(zeroerr::InRange<int>(0, 10))
        .WithCorpusDir(dir)
        .Run(2, 1);
    bool saw_three = false, saw_eight = false;
    for (size_t i = 0; i < seen.size(); ++i) {
        saw_three |= seen[i] == 3;
        saw_eight |= seen[i] == 8;
    }
    require(saw_three && saw_eight, "WithCorpusDir replays stored corpus values");
}

static void binary_ir_round_trip() {
    zeroerr::IRObject original = zeroerr::IRObject::FromCorpus(
        std::make_pair(7, std::string("payload-bytes")));
    std::vector<uint8_t> binary = zeroerr::IRObject::ToBinary(original);
    require(!binary.empty(), "ToBinary writes a payload");
    zeroerr::IRObject restored = zeroerr::IRObject::FromBinary(binary);
    auto value = zeroerr::IRObject::ToCorpus<std::pair<int, std::string>>(restored);
    require(value.first == 7 && value.second == "payload-bytes", "Binary IR round trip");
}

static int ref_function_calls = 0;
static void ref_target(int value) {
    ++ref_function_calls;
    require(value >= 1 && value <= 2, "Function reference domain");
}

struct RefQualifiedTarget {
    int* calls;
    void operator()(int value) const& {
        ++*calls;
        require(value == 4 || value == 5, "Const ref-qualified target");
    }
};

static void more_callable_targets() {
    ref_function_calls = 0;
    void (&fn)(int)    = ref_target;
    zeroerr::FuzzFunction(fn, nullptr).WithDomains(zeroerr::InRange<int>(1, 2)).Run(4, 5);
    require(ref_function_calls == 4, "Function references are valid fuzz targets");

    int calls = 0;
    const RefQualifiedTarget target{&calls};
    zeroerr::FuzzFunction(target, nullptr)
        .WithDomains(zeroerr::ElementOf<int>({4, 5}))
        .Run(3, 6);
    require(calls == 3, "Const ref-qualified call operators are valid fuzz targets");
}

static void read_corpus_from_dir() {
    const char* dir = "fuzz_corpus_regression";
    make_dir(dir);
    write_file(std::string(dir) + "/a.ir", "5");
    write_file(std::string(dir) + "/b.ir", "9");
    std::vector<int> values = zeroerr::ReadCorpusFromDir<int>(dir);
    require(values.size() == 2, "ReadCorpusFromDir loads every corpus file");
    bool saw_five = false, saw_nine = false;
    for (size_t i = 0; i < values.size(); ++i) {
        saw_five |= values[i] == 5;
        saw_nine |= values[i] == 9;
    }
    require(saw_five && saw_nine, "ReadCorpusFromDir parses serialized integers");
}

template <class Domain>
static void mutate_stays_stable(Domain& domain, unsigned seed, int rounds) {
    zeroerr::Rng rng(seed);
    typename Domain::CorpusType corpus = domain.GetRandomCorpus(rng);
    for (int i = 0; i < rounds; ++i) {
        domain.Mutate(rng, corpus, i % 3 == 0);
        typename Domain::ValueType value = domain.GetValue(corpus);
        (void)value;
        zeroerr::IRObject serialized = domain.SerializeCorpus(corpus);
        typename Domain::CorpusType parsed = domain.ParseCorpus(serialized);
        (void)domain.GetValue(parsed);
    }
}

static void default_type_coverage() {
    int calls = 0;
    zeroerr::FuzzFunction([&]() { ++calls; }, nullptr).Run(6, 3);
    require(calls == 6, "Zero-argument fuzz targets execute");

    calls = 0;
    zeroerr::FuzzFunction(
        [&](bool flag, char ch, unsigned char byte, short short_value, float real, double wide) {
            ++calls;
            require(byte <= 255, "Unsigned byte domain");
            require(std::isfinite(real) && std::isfinite(wide),
                    "Floating Arbitrary values stay finite");
            (void)flag;
            (void)ch;
            (void)short_value;
        },
        nullptr)
        .Run(12, 8);
    require(calls == 12, "Default scalar domains execute");

    calls = 0;
    zeroerr::FuzzFunction(
        [&](std::array<int, 3> values, std::vector<std::string> texts,
            std::forward_list<int> items, std::deque<int> queue) {
            ++calls;
            require(values.size() == 3, "Array domain keeps a fixed length");
            require(texts.size() <= 100, "Nested string container respects default size");
            (void)items;
            (void)queue;
        },
        nullptr)
        .Run(10, 4);
    require(calls == 10, "Array, nested string, forward_list, and deque domains execute");

    calls = 0;
    zeroerr::FuzzFunction(
        [&](Shade shade) {
            ++calls;
            require(shade == Light || shade == Dark, "ElementOf enum domain");
        },
        nullptr)
        .WithDomains(zeroerr::ElementOf<Shade>({Light, Dark}))
        .Run(8, 5);
    require(calls == 8, "Enum domains execute through ElementOf");

    zeroerr::Rng rng(21);
    zeroerr::Arbitrary<int> ints;
    bool saw_negative = false, saw_wide = false;
    for (int i = 0; i < 400; ++i) {
        const int value = ints.GetRandomValue(rng);
        saw_negative |= value < 0;
        saw_wide |= value > 1000 || value < -1000;
    }
    require(saw_negative && saw_wide, "Arbitrary integers cover negatives and wide values");

    zeroerr::Arbitrary<double> reals;
    bool saw_fraction = false, saw_negative_real = false;
    for (int i = 0; i < 400; ++i) {
        const double value = reals.GetRandomValue(rng);
        require(std::isfinite(value), "Arbitrary floating values stay finite");
        saw_fraction |= value != static_cast<double>(static_cast<long long>(value));
        saw_negative_real |= value < 0;
    }
    require(saw_fraction && saw_negative_real,
            "Arbitrary floating values cover fractions and negatives");
}

static void combinator_domains_stay_in_bounds() {
    int calls = 0;
    zeroerr::FuzzFunction(
        [&](int value) {
            ++calls;
            require(value == 42, "Just emits only the constant");
        },
        nullptr)
        .WithDomains(zeroerr::Just(42))
        .Run(5, 1);
    require(calls == 5, "Just domain executes");

    calls = 0;
    zeroerr::FuzzFunction(
        [&](std::string text) {
            ++calls;
            require(text.size() == 1 && text[0] >= '1' && text[0] <= '9',
                    "Mapped decimal strings stay in range");
        },
        nullptr)
        .WithDomains(zeroerr::Map(zeroerr::InRange<int>(1, 9),
                                  [](int value) { return std::to_string(value); }))
        .Run(8, 2);
    require(calls == 8, "Map domain executes");

    calls = 0;
    zeroerr::FuzzFunction(
        [&](int value) {
            ++calls;
            require(value % 2 == 0 && value >= 0 && value <= 20, "Filter keeps even values");
        },
        nullptr)
        .WithDomains(zeroerr::Filter(zeroerr::InRange<int>(0, 20),
                                     [](int value) { return value % 2 == 0; }))
        .Run(10, 3);
    require(calls == 10, "Filter domain executes");

    calls = 0;
    zeroerr::FuzzFunction(
        [&](int value) {
            ++calls;
            require((value >= 0 && value <= 1) || (value >= 10 && value <= 11),
                    "OneOf stays inside the union of domains");
        },
        nullptr)
        .WithDomains(zeroerr::OneOf(zeroerr::InRange<int>(0, 1), zeroerr::InRange<int>(10, 11)))
        .Run(16, 4);
    require(calls == 16, "OneOf domain executes");

    calls = 0;
    zeroerr::FuzzFunction(
        [&](int value) {
            ++calls;
            require(value >= 1, "Positive integers stay positive");
        },
        nullptr)
        .WithDomains(zeroerr::Positive<int>())
        .Run(8, 6);
    require(calls == 8, "Positive domain executes");

    calls = 0;
    zeroerr::FuzzFunction(
        [&](std::array<int, 2> values) {
            ++calls;
            require(values[0] >= 3 && values[0] <= 5 && values[1] >= 3 && values[1] <= 5,
                    "ArrayOf values stay in the inner domain");
        },
        nullptr)
        .WithDomains(zeroerr::ArrayOf<2>(zeroerr::InRange<int>(3, 5)))
        .Run(7, 7);
    require(calls == 7, "ArrayOf domain executes");

#if ZEROERR_CXX_STANDARD >= 17
    calls = 0;
    zeroerr::FuzzFunction(
        [&](std::variant<int, std::string> value) {
            ++calls;
            require(value.index() == 0 || value.index() == 1, "Variant index stays valid");
            if (value.index() == 0) require(std::get<0>(value) >= 0 && std::get<0>(value) <= 3,
                                            "Variant integer alternative");
        },
        nullptr)
        .WithDomains(
            zeroerr::VariantOf(zeroerr::InRange<int>(0, 3), zeroerr::Arbitrary<std::string>()))
        .Run(12, 9);
    require(calls == 12, "VariantOf domain executes");
#endif

    throws(
        [] {
            zeroerr::Rng rng(1);
            auto impossible =
                zeroerr::Filter(zeroerr::InRange<int>(0, 1), [](int) { return false; });
            (void)impossible.GetRandomCorpus(rng);
        },
        "An unsatisfiable Filter must fail instead of looping forever");
}

static void long_running_generation_is_stable() {
    auto nested = zeroerr::ContainerOf<std::vector<std::vector<std::string>>>(
        zeroerr::ContainerOf<std::vector<std::string>>(zeroerr::Arbitrary<std::string>()));
    nested.WithMaxSize(4);
    mutate_stays_stable(nested, 11, 200);

    auto maps = zeroerr::ContainerOf<std::map<int, std::string>>(
        zeroerr::PairOf(zeroerr::InRange<int>(-20, 20), zeroerr::Arbitrary<std::string>()));
    maps.WithMaxSize(5);
    mutate_stays_stable(maps, 12, 200);

    auto arrays = zeroerr::ArrayOf<4>(zeroerr::InRange<int>(-8, 8));
    mutate_stays_stable(arrays, 13, 200);

    int calls = 0;
    auto items = zeroerr::ContainerOf<std::list<int>>(zeroerr::InRange<int>(-50, 50));
    items.WithMaxSize(8);
    zeroerr::FuzzFunction(
        [&](std::list<int> values, std::set<int> unique, std::unordered_map<int, int> table) {
            ++calls;
            require(values.size() <= 8, "List size bound");
            (void)unique;
            (void)table;
        },
        nullptr)
        .WithDomains(items, zeroerr::ContainerOf<std::set<int>>(zeroerr::InRange<int>(0, 30)),
                     zeroerr::ContainerOf<std::unordered_map<int, int>>(
                         zeroerr::PairOf(zeroerr::Arbitrary<int>(), zeroerr::Arbitrary<int>())))
        .Run(250, 17);
    require(calls == 250, "Long nested-container fuzz runs stay stable");

    const uint8_t garbage[] = {0x00, 0xff, 0x7b, 0x22, 0x5c, 0x01};
    auto fuzz = zeroerr::FuzzFunction([](std::vector<std::string>) {}, nullptr)
                    .WithDomains(zeroerr::ContainerOf<std::vector<std::string>>(
                        zeroerr::Arbitrary<std::string>()));
    for (int i = 0; i < 20; ++i) fuzz.RunOneTime(garbage, sizeof(garbage));
}

static void assertion_failures_record_corpus() {
    throws(
        [] {
            zeroerr::FuzzFunction([](int value) { REQUIRE(value < 0); }, nullptr)
                .WithDomains(zeroerr::InRange<int>(3, 5))
                .Run(4, 2);
        },
        "Failing assertions must stop the fuzz run");
    require(!zeroerr::LastFuzzFailureCorpus().empty(),
            "Assertion failures record the failing corpus");
}

static void shrinking_moves_integers_toward_origin() {
    zeroerr::Rng rng(3);
    zeroerr::InRange<int> range(-20, 20);
    int value = 16;
    for (int i = 0; i < 8; ++i) {
        const int before = value < 0 ? -value : value;
        range.Mutate(rng, value, true);
        const int after = value < 0 ? -value : value;
        require(value >= -20 && value <= 20, "Shrunk InRange values stay inside bounds");
        require(after <= before, "Shrinking moves InRange integers toward zero");
    }
    require(value == 0, "Repeated integer shrinking reaches zero");
}

int main() {
    try {
        default_domains_and_run_count();
        explicit_domains_seeds_and_chain();
        reproducibility();
        corpus_mutation_and_malformed_input();
        parsed_corpus_stays_in_domain();
        failures_propagate_and_callables_work();
        function_pointers_and_maps();
        read_corpus_from_dir();
        failure_corpus_is_saved_and_shrunk();
        aggregate_enum_optional_and_pointers();
        corpus_directories_round_trip();
        binary_ir_round_trip();
        more_callable_targets();
        default_type_coverage();
        combinator_domains_stay_in_bounds();
        long_running_generation_is_stable();
        assertion_failures_record_corpus();
        shrinking_moves_integers_toward_origin();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    return 0;
}
