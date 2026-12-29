#pragma once

#include "zeroerr/internal/config.h"
#include "zeroerr/unittest.h"

#include "zeroerr/domains/aggregate_of.h"
#include "zeroerr/domains/arbitrary.h"
#include "zeroerr/domains/combinators.h"
#include "zeroerr/domains/container_of.h"
#include "zeroerr/domains/element_of.h"
#include "zeroerr/domains/in_range.h"
#include "zeroerr/internal/rng.h"

#include "zeroerr/internal/fuzz_signal.h"
#include "zeroerr/string.h"
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <functional>
#include <iterator>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH

#define ZEROERR_CREATE_FUZZ_TEST_FUNC(function, name, ...)                                  \
    ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH                                                   \
    static void                     function(zeroerr::TestContext*);                        \
    static zeroerr::detail::regTest ZEROERR_NAMEGEN(_zeroerr_reg)(                          \
        {name, __FILE__, __LINE__, function, {__VA_ARGS__}}, zeroerr::TestType::fuzz_test); \
    ZEROERR_SUPPRESS_COMMON_WARNINGS_POP                                                    \
    static void function(ZEROERR_UNUSED(zeroerr::TestContext* _ZEROERR_TEST_CONTEXT))

#define FUZZ_TEST_CASE(...) \
    ZEROERR_CREATE_FUZZ_TEST_FUNC(ZEROERR_NAMEGEN(_zeroerr_testcase), __VA_ARGS__)

#define FUZZ_FUNC(func) zeroerr::FuzzFunction(func, _ZEROERR_TEST_CONTEXT)


namespace zeroerr {

std::vector<zeroerr::String> ListCorpusFiles(const zeroerr::String& dir);
zeroerr::String&             LastFuzzFailureCorpusStorage();

inline const zeroerr::String& LastFuzzFailureCorpus() { return LastFuzzFailureCorpusStorage(); }

namespace detail {

/**
 * @brief FunctionDecomposition is a meta function to decompose the function type.
 *        The ValueType and numOfArgs will be the result of the decomposition.
 */
template <typename... Args>
struct FunctionDecomposition {
    static constexpr size_t numOfArgs = sizeof...(Args);
    using ValueType                   = std::tuple<Args...>;
};

template <typename... Args>
FunctionDecomposition<typename std::decay<Args>::type...> FunctionDecompositionImpl(
    void (*)(Args...));

template <typename... Args>
FunctionDecomposition<typename std::decay<Args>::type...> FunctionDecompositionImpl(
    void (&)(Args...));

template <typename... Args>
FunctionDecomposition<typename std::decay<Args>::type...> FunctionDecompositionImpl(
    std::function<void(Args...)>);


template <typename T>
struct memfun_type {
    using type = void;
};

#define ZEROERR_MEMFUN_DECOMP(cvref)                                                               \
    template <typename Ret, typename Class, typename... Args>                                      \
    struct memfun_type<Ret (Class::*)(Args...) cvref> {                                            \
        using ret_type = FunctionDecomposition<typename std::decay<Args>::type...>;                \
    }

ZEROERR_MEMFUN_DECOMP();
ZEROERR_MEMFUN_DECOMP(const);
ZEROERR_MEMFUN_DECOMP(&);
ZEROERR_MEMFUN_DECOMP(const&);
ZEROERR_MEMFUN_DECOMP(&&);
ZEROERR_MEMFUN_DECOMP(const&&);
#if defined(__cpp_noexcept_function_type)
ZEROERR_MEMFUN_DECOMP(noexcept);
ZEROERR_MEMFUN_DECOMP(const noexcept);
ZEROERR_MEMFUN_DECOMP(& noexcept);
ZEROERR_MEMFUN_DECOMP(const& noexcept);
ZEROERR_MEMFUN_DECOMP(&& noexcept);
ZEROERR_MEMFUN_DECOMP(const&& noexcept);
#endif
#undef ZEROERR_MEMFUN_DECOMP

template <typename F>
typename memfun_type<decltype(&F::operator())>::ret_type FunctionDecompositionImpl(F);


template <typename T>
using FunctionDecompositionT = decltype(FunctionDecompositionImpl(std::declval<T>()));

template <typename Element>
struct is_fuzz_scalar {
    enum {
        value = std::is_integral<Element>::value || std::is_floating_point<Element>::value ||
                std::is_enum<Element>::value
    };
};

template <typename T, bool HasOne>
struct single_scalar_tuple_element {
    enum { value = 0 };
};

template <typename T>
struct single_scalar_tuple_element<T, true> {
    enum { value = is_fuzz_scalar<typename std::tuple_element<0, T>::type>::value };
};

template <typename T, bool IsTuple = is_specialization<T, std::tuple>::value>
struct is_single_scalar_tuple {
    enum { value = 0 };
};

template <typename T>
struct is_single_scalar_tuple<T, true> {
    enum {
        value = std::tuple_size<T>::value == 1 &&
                single_scalar_tuple_element<T, (std::tuple_size<T>::value == 1)>::value
    };
};

}  // namespace detail


/**
 * @brief FuzzTest is a template class to create a fuzz test for the target function.
 * @tparam TargetFunction The target function to fuzz.
 * @tparam FuncType is the decomposition result of the target function.
 */
template <typename TargetFunction,
          typename FuncType = detail::FunctionDecompositionT<TargetFunction>>
struct FuzzTest;

template <typename TargetFunction, typename FuncType, typename Domain,
          typename Base = FuzzTest<TargetFunction, FuncType>>
struct FuzzTestWithDomain;

struct IFuzzTest {
    virtual void            Run(int count = 1000, int seed = 0)          = 0;
    virtual void            RunOneTime(const uint8_t* data, size_t size) = 0;
    virtual zeroerr::String MutateData(const uint8_t* data, size_t size, size_t max_size,
                                       unsigned int seed)                = 0;

    int  count = 0, max_count = 0;
    bool should_stop() { return count >= max_count; }
};



// The details are described in the declaration of the class.
template <typename TargetFunction, typename FuncType>
struct FuzzTest {
    using ValueType = typename FuncType::ValueType;
    FuzzTest(TargetFunction func, TestContext* context) : func(func), context(context) {}
    FuzzTest(const FuzzTest& other)
        : func(other.func),
          context(other.context),
          seeds(other.seeds),
          corpus_dir(other.corpus_dir),
          failure_dir(other.failure_dir),
          max_len(other.max_len),
          timeout(other.timeout) {}
    FuzzTest(FuzzTest&& other)
        : func(std::move(other.func)),
          context(other.context),
          seeds(std::move(other.seeds)),
          corpus_dir(std::move(other.corpus_dir)),
          failure_dir(std::move(other.failure_dir)),
          max_len(other.max_len),
          timeout(other.timeout) {}

    template <typename... T>
    using FuzzTestWithDomainType =
        FuzzTestWithDomain<TargetFunction, FuncType,
                           AggregateOf<std::tuple<typename T::ValueType...>, T...>>;

    /**
     * @tparam T The domain type to use.
     */
    template <typename... T>
    FuzzTestWithDomainType<T...> WithDomains(
        AggregateOf<std::tuple<typename T::ValueType...>, T...> domain) & {
        static_assert(sizeof...(T) == FuncType::numOfArgs,
                      "WithDomains must provide one domain for each fuzz target argument");
        return FuzzTestWithDomainType<T...>(*this, domain);
    }

    template <typename... T>
    FuzzTestWithDomainType<T...> WithDomains(
        AggregateOf<std::tuple<typename T::ValueType...>, T...> domain) && {
        static_assert(sizeof...(T) == FuncType::numOfArgs,
                      "WithDomains must provide one domain for each fuzz target argument");
        return FuzzTestWithDomainType<T...>(std::move(*this), domain);
    }

    /**
     * @tparam T The domain type to use.
     * This function will decompose the domain type and use tuple to represent the list of domains.
     * The previous function is matched in this call.
     */
    template <typename... T>
    FuzzTestWithDomainType<typename std::decay<T>::type...> WithDomains(T&&... domains) & {
        static_assert(sizeof...(T) == FuncType::numOfArgs,
                      "WithDomains must provide one domain for each fuzz target argument");
        return WithDomains(TupleOf(
            static_cast<typename std::decay<T>::type>(std::forward<T>(domains))...));
    }

    template <typename... T>
    FuzzTestWithDomainType<typename std::decay<T>::type...> WithDomains(T&&... domains) && {
        static_assert(sizeof...(T) == FuncType::numOfArgs,
                      "WithDomains must provide one domain for each fuzz target argument");
        return std::move(*this).WithDomains(TupleOf(
            static_cast<typename std::decay<T>::type>(std::forward<T>(domains))...));
    }

    FuzzTest& WithSeeds(std::vector<ValueType> _seeds) {
        this->seeds.insert(this->seeds.end(), _seeds.begin(), _seeds.end());
        return *this;
    }

    FuzzTest& WithCorpusDir(zeroerr::String dir) {
        corpus_dir = std::move(dir);
        return *this;
    }

    FuzzTest& WithFailureDir(zeroerr::String dir) {
        failure_dir = std::move(dir);
        return *this;
    }

    FuzzTest& WithMaxLen(int len) {
        max_len = len;
        return *this;
    }

    FuzzTest& WithTimeout(int seconds) {
        timeout = seconds;
        return *this;
    }

    template <unsigned... I>
    void RunWithDefaultDomains(int count, int seed, detail::seq<I...>) {
        WithDomains(Arbitrary<typename std::tuple_element<I, ValueType>::type>()...)
            .WithSeeds(this->seeds)
            .WithCorpusDir(this->corpus_dir)
            .WithFailureDir(this->failure_dir)
            .WithMaxLen(this->max_len)
            .WithTimeout(this->timeout)
            .Run(count, seed);
    }

    // Create Arbitrary domains from the target signature when none were provided.
    // This stays non-virtual so constructing a fuzz target does not instantiate
    // Arbitrary domains for types that will be replaced by WithDomains().
    void Run(int count = 1000, int seed = 0) {
        RunWithDefaultDomains(count, seed, detail::gen_seq<FuncType::numOfArgs>{});
    }
    void            RunOneTime(const uint8_t*, size_t) {}
    zeroerr::String MutateData(const uint8_t*, size_t, size_t, unsigned int) { return ""; }

    TargetFunction         func;
    TestContext*           context;
    std::vector<ValueType> seeds;
    zeroerr::String        corpus_dir;
    zeroerr::String        failure_dir;
    int                    max_len = 500;
    int                    timeout = 1200;
};

extern void RunFuzzTest(IFuzzTest& fuzz_test, int seed = 0, int runs = 1000, int max_len = 0,
                        int timeout = 1200, int len_control = 100,
                        const char* corpus_dir = nullptr);


/**
 * @brief FuzzTestWithDomain implements the Base class with the domain passed into.
 * @tparam TargetFunction The target function to fuzz.
 * @tparam FuncType is the decomposition result of the target function.
 * @tparam Domain The domain to use.
 * @tparam Base The base class to inherit from.
 */
template <typename TargetFunction, typename FuncType, typename Domain, typename Base>
struct FuzzTestWithDomain : public Base, public IFuzzTest {
    FuzzTestWithDomain(const Base& ft, const Domain& domain) : Base(ft), m_domain(domain) {}
    FuzzTestWithDomain(Base&& ft, const Domain& domain)
        : Base(std::move(ft)), m_domain(domain) {}

    FuzzTestWithDomain& WithSeeds(std::vector<typename Base::ValueType> _seeds) {
        Base::WithSeeds(std::move(_seeds));
        return *this;
    }

    FuzzTestWithDomain& WithCorpusDir(zeroerr::String dir) {
        Base::WithCorpusDir(std::move(dir));
        return *this;
    }

    FuzzTestWithDomain& WithFailureDir(zeroerr::String dir) {
        Base::WithFailureDir(std::move(dir));
        return *this;
    }

    FuzzTestWithDomain& WithMaxLen(int len) {
        Base::WithMaxLen(len);
        return *this;
    }

    FuzzTestWithDomain& WithTimeout(int seconds) {
        Base::WithTimeout(seconds);
        return *this;
    }

    typename Domain::CorpusType GetRandomCorpus(Rng& rng) {
        if (!Base::seeds.empty() && rng.bounded(2) == 0) {
            return m_domain.FromValue(
                Base::seeds[rng.bounded(static_cast<uint32_t>(Base::seeds.size()))]);
        }
        return m_domain.GetRandomCorpus(rng);
    }

    typename Domain::CorpusType TryParse(const zeroerr::String& input, Rng& rng) {
        try {
            IRObject obj = IRObject::FromString(input);
            if (obj.type == IRObject::Type::Undefined) return GetRandomCorpus(rng);
            return m_domain.ParseCorpus(obj);
        } catch (...) {
            return GetRandomCorpus(rng);
        }
    }

    typename Domain::CorpusType LoadCorpusInput(const zeroerr::String& input, Rng& rng) {
        try {
            IRObject obj = IRObject::FromString(input);
            if (obj.type == IRObject::Type::Undefined) return GetRandomCorpus(rng);
            try {
                return m_domain.ParseCorpus(obj);
            } catch (...) {
                return CorpusFromValueIR(obj);
            }
        } catch (...) {
            return GetRandomCorpus(rng);
        }
    }

    template <typename T = typename Domain::ValueType>
    typename std::enable_if<detail::is_single_scalar_tuple<T>::value,
                            typename Domain::CorpusType>::type
    CorpusFromValueIR(const IRObject& obj) {
        using Element = typename std::tuple_element<0, T>::type;
        return m_domain.FromValue(T{IRObject::ToCorpus<Element>(obj)});
    }

    template <typename T = typename Domain::ValueType>
    typename std::enable_if<!detail::is_single_scalar_tuple<T>::value,
                            typename Domain::CorpusType>::type
    CorpusFromValueIR(const IRObject&) {
        throw std::runtime_error("Corpus file is not a domain corpus");
    }

    template <typename T, unsigned... I>
    void apply(T& args, detail::seq<I...>) {
        this->func(std::move(std::get<I>(args))...);
    }

    void WriteFailureCorpus(const zeroerr::String& corpus, const char* name) {
        if (Base::failure_dir.empty()) return;
        zeroerr::String path = Base::failure_dir;
        if (path.back() != '/' && path.back() != '\\') path += "/";
        path += name;
        std::ofstream out(path.c_str(), std::ios::binary);
        if (out) out << corpus.c_str();
    }

    bool CorpusStillFails(const typename Domain::CorpusType& corpus) {
        shrinking = true;
        try {
            typename Domain::ValueType value = m_domain.GetValue(corpus);
            apply(value, detail::gen_seq<std::tuple_size<typename Domain::ValueType>::value>{});
            shrinking = false;
            return false;
        } catch (...) {
            shrinking = false;
            return true;
        }
    }

    typename Domain::CorpusType ShrinkCorpus(typename Domain::CorpusType corpus, unsigned seed) {
        Rng rng(seed);
        for (int attempt = 0; attempt < 64; ++attempt) {
            typename Domain::CorpusType candidate = corpus;
            m_domain.Mutate(rng, candidate, true);
            if (CorpusStillFails(candidate)) corpus = std::move(candidate);
        }
        return corpus;
    }

    void HandleFailure(const typename Domain::CorpusType& corpus) {
        zeroerr::String serialized = IRObject::ToString(m_domain.SerializeCorpus(corpus));
        LastFuzzFailureCorpusStorage() = serialized;
        std::fprintf(stderr, "Fuzz failure corpus: %s\n", serialized.c_str());
        WriteFailureCorpus(serialized, "failure.ir");
        typename Domain::CorpusType shrunk = ShrinkCorpus(corpus, 1);
        zeroerr::String shrunk_text = IRObject::ToString(m_domain.SerializeCorpus(shrunk));
        LastFuzzFailureCorpusStorage() = shrunk_text;
        std::fprintf(stderr, "Shrunk fuzz corpus: %s\n", shrunk_text.c_str());
        WriteFailureCorpus(shrunk_text, "failure-shrunk.ir");
    }

    void ExecuteCorpus(const typename Domain::CorpusType& corpus) {
        try {
            typename Domain::ValueType value = m_domain.GetValue(corpus);
            apply(value, detail::gen_seq<std::tuple_size<typename Domain::ValueType>::value>{});
            this->count++;
        } catch (...) {
            if (!shrinking) HandleFailure(corpus);
            throw;
        }
    }

    void ReplayCorpusDir() {
        if (Base::corpus_dir.empty()) return;
        std::vector<zeroerr::String> files = ListCorpusFiles(Base::corpus_dir);
        Rng                          rng(1);
        for (size_t i = 0; i < files.size(); ++i) {
            std::ifstream in(files[i].c_str(), std::ios::binary);
            if (!in) continue;
            std::string contents((std::istreambuf_iterator<char>(in)),
                                 std::istreambuf_iterator<char>());
            ExecuteCorpus(LoadCorpusInput(contents, rng));
        }
    }

    virtual void Run(int _count = 1000, int _seed = 0) override {
        this->count           = 0;
        const int seed_count  = static_cast<int>(Base::seeds.size());
        this->max_count       = _count > seed_count ? _count : seed_count;
        Rng rng(static_cast<uint64_t>(_seed));

        ReplayCorpusDir();
        for (size_t i = 0; i < Base::seeds.size(); ++i) {
            ExecuteCorpus(m_domain.FromValue(Base::seeds[i]));
        }

        if (this->count > this->max_count) this->max_count = this->count;
        const int remaining = this->max_count - this->count;
#ifdef ZEROERR_ENABLE_FUZZING
        if (remaining > 0)
            RunFuzzTest(*this, _seed, remaining, Base::max_len, Base::timeout, 1,
                        Base::corpus_dir.empty() ? nullptr : Base::corpus_dir.c_str());
#else
        typename Domain::CorpusType corpus;
        bool                        have_corpus = false;
        while (this->count < this->max_count) {
            if (have_corpus && rng.bounded(2) == 1) {
                m_domain.Mutate(rng, corpus, false);
            } else {
                corpus      = GetRandomCorpus(rng);
                have_corpus = true;
            }
            ExecuteCorpus(corpus);
        }
#endif
        (void)remaining;
    }

    virtual void RunOneTime(const uint8_t* data, size_t size) override {
        Rng                         rng(static_cast<uint64_t>(size) + 1);
        zeroerr::String             input  = zeroerr::String((const char*)data, size);
        typename Domain::CorpusType corpus = TryParse(input, rng);
        ExecuteCorpus(corpus);
    }

    virtual zeroerr::String MutateData(const uint8_t* data, size_t size, size_t max_size,
                                       unsigned int seed) override {
        Rng                         rng(seed);
        zeroerr::String             input  = zeroerr::String((const char*)data, size);
        typename Domain::CorpusType corpus = TryParse(input, rng);
        m_domain.Mutate(rng, corpus, false);
        IRObject        mutated_obj = m_domain.SerializeCorpus(corpus);
        zeroerr::String mutated     = IRObject::ToString(mutated_obj);
        if (max_size > 0 && mutated.size() > max_size) {
            if (size <= max_size) return input;
            return zeroerr::String(input.data(), max_size);
        }
        return mutated;
    }

    Domain m_domain;
    bool   shrinking = false;
};


template <typename T>
FuzzTest<typename std::decay<T>::type> FuzzFunction(T&& func, TestContext* context) {
    return FuzzTest<typename std::decay<T>::type>(std::forward<T>(func), context);
}

template <typename T>
std::vector<T> ReadCorpusFromDir(zeroerr::String dir) {
    std::vector<T>               result;
    std::vector<zeroerr::String> files = ListCorpusFiles(dir);
    for (size_t i = 0; i < files.size(); ++i) {
        std::ifstream in(files[i].c_str(), std::ios::binary);
        if (!in) continue;
        std::string contents((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
        IRObject    obj = IRObject::FromString(contents);
        result.push_back(IRObject::ToCorpus<T>(obj));
    }
    return result;
}

template <typename T>
void WriteCorpusToDir(zeroerr::String dir, const std::vector<T>& values) {
    for (size_t i = 0; i < values.size(); ++i) {
        zeroerr::String path = dir;
        if (!path.empty() && path.back() != '/' && path.back() != '\\') path += "/";
        path += "corpus-";
        path += std::to_string(i).c_str();
        path += ".ir";
        std::ofstream out(path.c_str(), std::ios::binary);
        if (!out) continue;
        IRObject obj = IRObject::FromCorpus(values[i]);
        out << IRObject::ToString(obj).c_str();
    }
}


}  // namespace zeroerr


ZEROERR_SUPPRESS_COMMON_WARNINGS_POP
