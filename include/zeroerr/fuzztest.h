#pragma once

#include "zeroerr/internal/config.h"
#include "zeroerr/unittest.h"

#include "zeroerr/domains/aggregate_of.h"
#include "zeroerr/domains/arbitrary.h"
#include "zeroerr/domains/container_of.h"
#include "zeroerr/domains/element_of.h"
#include "zeroerr/domains/in_range.h"
#include "zeroerr/internal/rng.h"

#include "zeroerr/internal/fuzz_signal.h"
#include "zeroerr/string.h"
#include <fstream>
#include <functional>
#include <iterator>
#include <tuple>
#include <type_traits>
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
    std::function<void(Args...)>);


template <typename T>
struct memfun_type {
    using type = void;
};

template <typename Ret, typename Class, typename... Args>
struct memfun_type<Ret (Class::*)(Args...) const> {
    using ret_type = FunctionDecomposition<typename std::decay<Args>::type...>;
};

template <typename Ret, typename Class, typename... Args>
struct memfun_type<Ret (Class::*)(Args...)> {
    using ret_type = FunctionDecomposition<typename std::decay<Args>::type...>;
};

template <typename F>
typename memfun_type<decltype(&F::operator())>::ret_type FunctionDecompositionImpl(F);


template <typename T>
using FunctionDecompositionT = decltype(FunctionDecompositionImpl(std::declval<T>()));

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
        : func(other.func), context(other.context), seeds(other.seeds) {}

    template <typename... T>
    using FuzzTestWithDomainType =
        FuzzTestWithDomain<TargetFunction, FuncType,
                           AggregateOf<std::tuple<typename T::ValueType...>, T...>>;

    /**
     * @tparam T The domain type to use.
     */
    template <typename... T>
    FuzzTestWithDomainType<T...> WithDomains(
        AggregateOf<std::tuple<typename T::ValueType...>, T...> domain) {
        return FuzzTestWithDomainType<T...>(*this, domain);
    }

    /**
     * @tparam T The domain type to use.
     * This function will decompose the domain type and use tuple to represent the list of domains.
     * The previous function is matched in this call.
     */
    template <typename... T>
    FuzzTestWithDomainType<typename std::decay<T>::type...> WithDomains(T&&... domains) {
        return WithDomains(TupleOf(
            static_cast<typename std::decay<T>::type>(std::forward<T>(domains))...));
    }

    FuzzTest& WithSeeds(std::vector<ValueType> _seeds) {
        this->seeds.insert(this->seeds.end(), _seeds.begin(), _seeds.end());
        return *this;
    }

    template <unsigned... I>
    void RunWithDefaultDomains(int count, int seed, detail::seq<I...>) {
        WithDomains(Arbitrary<typename std::tuple_element<I, ValueType>::type>()...)
            .WithSeeds(this->seeds)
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
};

extern void RunFuzzTest(IFuzzTest& fuzz_test, int seed = 0, int runs = 1000, int max_len = 0,
                        int timeout = 1200, int len_control = 100);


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

    FuzzTestWithDomain& WithSeeds(std::vector<typename Base::ValueType> _seeds) {
        Base::WithSeeds(std::move(_seeds));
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

    template <typename T, unsigned... I>
    void apply(T args, detail::seq<I...>) {
        this->func(std::get<I>(args)...);
    }

    void ExecuteCorpus(const typename Domain::CorpusType& corpus) {
        typename Domain::ValueType value = m_domain.GetValue(corpus);
        apply(value, detail::gen_seq<std::tuple_size<typename Domain::ValueType>::value>{});
        this->count++;
    }

    virtual void Run(int _count = 1000, int _seed = 0) override {
        this->count           = 0;
        const int seed_count  = static_cast<int>(Base::seeds.size());
        this->max_count       = _count > seed_count ? _count : seed_count;
        Rng rng(static_cast<uint64_t>(_seed));

        for (size_t i = 0; i < Base::seeds.size(); ++i) {
            ExecuteCorpus(m_domain.FromValue(Base::seeds[i]));
        }

        const int remaining = this->max_count - this->count;
#ifdef ZEROERR_ENABLE_FUZZING
        if (remaining > 0) RunFuzzTest(*this, _seed, remaining, 500, 1200, 1);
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
};


template <typename T>
FuzzTest<T> FuzzFunction(T func, TestContext* context) {
    return FuzzTest<T>(func, context);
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


}  // namespace zeroerr


ZEROERR_SUPPRESS_COMMON_WARNINGS_POP
