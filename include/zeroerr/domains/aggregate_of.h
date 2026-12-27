#pragma once

#include "zeroerr/domains/domain.h"
#include "zeroerr/internal/config.h"
#include "zeroerr/internal/typetraits.h"

#include <tuple>
#include <utility>

#if defined(ZEROERR_ENABLE_PFR) && (ZEROERR_CXX_STANDARD >= 14)
#include "pfr.hpp"
#endif

ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH

namespace zeroerr {

namespace detail {

template <unsigned I, typename T>
decltype(std::get<I>(std::declval<const T&>())) aggregate_get_impl(const T& value,
                                                                   std::true_type) {
    return std::get<I>(value);
}

#if defined(ZEROERR_ENABLE_PFR) && (ZEROERR_CXX_STANDARD >= 14)
template <unsigned I, typename T>
decltype(pfr::get<I>(std::declval<const T&>())) aggregate_get_impl(const T& value,
                                                                  std::false_type) {
    return pfr::get<I>(value);
}
#else
template <unsigned I, typename T>
const T& aggregate_get_impl(const T&, std::false_type) {
    static_assert(sizeof(T) == 0,
                  "Struct domains need ZEROERR_ENABLE_PFR and C++14 or later");
    return *static_cast<const T*>(nullptr);
}
#endif

template <unsigned I, typename T>
decltype(aggregate_get_impl<I>(
    std::declval<const T&>(),
    std::integral_constant<bool, is_specialization<T, std::tuple>::value ||
                                     is_specialization<T, std::pair>::value>{}))
aggregate_get(const T& value) {
    return aggregate_get_impl<I>(
        value, std::integral_constant<bool, is_specialization<T, std::tuple>::value ||
                                                is_specialization<T, std::pair>::value>{});
}

}  // namespace detail

/**
 * @brief AggregateOf is a domain that combines multiple inner domains into a tuple or aggregate type
 *
 * @tparam T The aggregate type to generate (e.g. struct or tuple)
 * @tparam Inner The inner domain types that will generate each field
 */
template <typename T, typename... Inner>
class AggregateOf : public Domain<T, std::tuple<typename Inner::CorpusType...>> {
public:
    using ValueType  = T;
    using CorpusType = std::tuple<typename Inner::CorpusType...>;

private:
    template <unsigned... I>
    inline CorpusType get_random(Rng& rng, detail::seq<I...>) const {
        return CorpusType{std::get<I>(inner_domains).GetRandomCorpus(rng)...};
    }

    template <unsigned... I>
    inline ValueType get_tuple(const CorpusType& v, detail::seq<I...>) const {
        return ValueType{std::get<I>(inner_domains).GetValue(std::get<I>(v))...};
    }

    template <unsigned... I>
    inline CorpusType from_tuple(const ValueType& v, detail::seq<I...>) const {
        return CorpusType{
            std::get<I>(inner_domains).FromValue(detail::aggregate_get<I>(v))...};
    }

    std::tuple<Inner...> inner_domains;

public:
    AggregateOf(Inner&&... inner) : inner_domains(std::make_tuple(std::move(inner)...)) {}

    CorpusType GetRandomCorpus(Rng& rng) const override {
        return get_random(rng, detail::gen_seq<sizeof...(Inner)>{});
    }

    ValueType GetValue(const CorpusType& v) const override {
        return get_tuple(v, detail::gen_seq<sizeof...(Inner)>{});
    }

    CorpusType FromValue(const ValueType& v) const override {
        return from_tuple(v, detail::gen_seq<sizeof...(Inner)>{});
    }

    struct GetTupleDomainMapValue {
        Rng& rng;
        bool only_shrink;

        template <typename D, typename H>
        void operator()(const D& domain, H& value) {
            domain.Mutate(rng, value, only_shrink);
        }
    };

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        if (sizeof...(Inner) == 0) return;
        unsigned               index = rng.bounded(sizeof...(Inner));
        GetTupleDomainMapValue visitor{rng, only_shrink};
        detail::visit2_at(inner_domains, v, index, visitor);
    }
};

template <typename T, typename... Inner>
using AggregateOfImpl = AggregateOf<T, Inner...>;

template <typename T, typename... Inner>
AggregateOf<T, Inner...> StructOf(Inner&&... inner) {
    return AggregateOf<T, Inner...>(std::move(inner)...);
}

template <typename... Inner>
AggregateOf<std::tuple<typename Inner::ValueType...>, Inner...> TupleOf(Inner&&... inner) {
    return AggregateOf<std::tuple<typename Inner::ValueType...>, Inner...>(std::move(inner)...);
}

template <typename K, typename V>
AggregateOf<std::pair<typename K::ValueType, typename V::ValueType>, K, V> PairOf(K&& k, V&& v) {
    return AggregateOf<std::pair<typename K::ValueType, typename V::ValueType>, K, V>(std::move(k),
                                                                                      std::move(v));
}


}  // namespace zeroerr

ZEROERR_SUPPRESS_COMMON_WARNINGS_POP
