#ifdef ZEROERR_FUZZ_REGRESSION_SINGLE_HEADER
#define ZEROERR_NO_MAIN
#define ZEROERR_DISABLE_AUTO_INIT
#define ZEROERR_IMPLEMENTATION
#define ZEROERR_ENABLE_FUZZTEST
#include "zeroerr.hpp"
#else
#include "zeroerr/fuzztest.h"
#endif

#include <cstdio>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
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
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
    return 0;
}
