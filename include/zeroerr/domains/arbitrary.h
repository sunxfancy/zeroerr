#pragma once
#include "zeroerr/internal/config.h"

#include "zeroerr/internal/typetraits.h"

#include "zeroerr/domains/aggregate_of.h"
#include "zeroerr/domains/container_of.h"
#include "zeroerr/domains/domain.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>
#if ZEROERR_CXX_STANDARD >= 17
#include <optional>
#include <variant>
#endif

ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH

namespace zeroerr {

namespace detail {

template <typename T>
T sample_interesting_integral(Rng& rng) {
    const uint32_t pick = rng.bounded(16);
    if (pick == 0) return T(0);
    if (pick == 1) return T(1);
    if (pick == 2) return (std::numeric_limits<T>::max)();
    if (pick == 3) return (std::numeric_limits<T>::min)();
    if (pick == 4 && std::numeric_limits<T>::is_signed) return static_cast<T>(-1);
    return static_cast<T>(rng());
}

template <typename T>
T sample_interesting_float(Rng& rng) {
    const uint32_t pick = rng.bounded(16);
    if (pick == 0) return T(0);
    if (pick == 1) return T(1);
    if (pick == 2) return T(-1);
    if (pick == 3) return (std::numeric_limits<T>::max)();
    if (pick == 4) return std::numeric_limits<T>::lowest();
    const T magnitude = static_cast<T>(rng.uniform01() * 1000000.0);
    return rng.bounded(2) == 0 ? magnitude : static_cast<T>(-magnitude);
}

}  // namespace detail

/**
 * @brief Arbitrary is a domain that generates random values of a given type
 * 
 * @tparam T The type to generate values for
 * @tparam N Template parameter for SFINAE-based specialization selection
 * 
 * This domain provides default random value generation for common types.
 * It uses template specialization to handle different types appropriately.
 * 
 * The base template is empty and specializations are provided for:
 * - bool
 * - unsigned integers 
 * - signed integers
 * - floating point numbers
 * - strings
 * - containers
 * 
 * Example:
 * ```cpp
 * auto domain = Arbitrary<int>(); // Generates random integers
 * auto domain = Arbitrary<zeroerr::String>(); // Generates random strings
 * ```
 */

template <typename T, unsigned N = 2, typename = void>
class Arbitrary : public Arbitrary<T, N-1> {};

template <typename T>
struct Arbitrary <T, 0> {
    static_assert(detail::always_false<T>::value, "No Arbitrary specialization for this type");
};

template <>
class Arbitrary<bool> : public DomainConvertable<bool> {
public:
    using ValueType  = bool;
    using CorpusType = bool;

    CorpusType GetRandomCorpus(Rng& rng) const override { return rng.bounded(2); }

    void Mutate(Rng&, CorpusType& v, bool) const override { v = !v; }
};


template <typename T>
using is_unsigned_int =
    typename std::enable_if<std::is_integral<T>::value && !std::numeric_limits<T>::is_signed,
                            void>::type;
template <typename T>
class Arbitrary<T, 2, is_unsigned_int<T>> : public DomainConvertable<T> {
public:
    using ValueType  = T;
    using CorpusType = T;

    CorpusType GetRandomCorpus(Rng& rng) const override {
        return detail::sample_interesting_integral<T>(rng);
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        if (only_shrink) {
            v = static_cast<T>(v / 2);
            return;
        }
        v = GetRandomCorpus(rng);
    }
};

template <typename T>
using is_signed_int =
    typename std::enable_if<std::is_integral<T>::value && std::numeric_limits<T>::is_signed,
                            void>::type;

template <typename T>
class Arbitrary<T, 2, is_signed_int<T>> : public DomainConvertable<T> {
public:
    using ValueType  = T;
    using CorpusType = T;

    CorpusType GetRandomCorpus(Rng& rng) const override {
        return detail::sample_interesting_integral<T>(rng);
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        if (only_shrink) {
            v = static_cast<T>(v / 2);
            return;
        }
        v = GetRandomCorpus(rng);
    }
};

template <typename T>
using is_float_point = typename std::enable_if<std::is_floating_point<T>::value, void>::type;
template <typename T>
class Arbitrary<T, 2, is_float_point<T>> : public DomainConvertable<T> {
public:
    using ValueType  = T;
    using CorpusType = T;

    CorpusType GetRandomCorpus(Rng& rng) const override {
        return detail::sample_interesting_float<T>(rng);
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        if (only_shrink) {
            v = static_cast<T>(v / 2);
            return;
        }
        v = GetRandomCorpus(rng);
    }
};


template <typename T>
using is_string =
    typename std::enable_if<detail::StringLike<T>::owning>::type;

template <typename T>
class Arbitrary<T, 2, is_string<T>> : public Domain<T, std::vector<typename T::value_type>> {
    Arbitrary<std::vector<typename T::value_type>> impl;

public:
    using ValueType  = T;
    using CorpusType = std::vector<typename T::value_type>;

    ValueType GetValue(const CorpusType& v) const override { return ValueType(v.begin(), v.end()); }
    CorpusType FromValue(const ValueType& v) const override {
        return CorpusType(v.begin(), v.end());
    }

    CorpusType GetRandomCorpus(Rng& rng) const override { return impl.GetRandomCorpus(rng); }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        impl.Mutate(rng, v, only_shrink);
    }
};

template <typename T>
using is_associative =
    typename std::enable_if<detail::is_associative_container<T>::value>::type;

template <typename T>
class Arbitrary<T, 1, is_associative<T>>
    : public AssociativeContainerOf<T, Arbitrary<typename T::value_type>> {
public:
    Arbitrary()
        : AssociativeContainerOf<T, Arbitrary<typename T::value_type>>(
              Arbitrary<typename T::value_type>{}) {}
};

template <typename T>
using is_sequence = typename std::enable_if<
    detail::is_container<T>::value && !detail::is_associative_container<T>::value &&
    !detail::is_std_array<T>::value && !detail::StringLike<T>::owning>::type;

template <typename T>
class Arbitrary<T, 1, is_sequence<T>>
    : public SequenceContainerOf<T, Arbitrary<typename T::value_type>> {
public:
    Arbitrary()
        : SequenceContainerOf<T, Arbitrary<typename T::value_type>>(
              Arbitrary<typename T::value_type>{}) {}
};

template <typename T, std::size_t N>
class Arbitrary<std::array<T, N>, 1>
    : public ArrayOfDomain<Arbitrary<T>, N> {
public:
    Arbitrary() : ArrayOfDomain<Arbitrary<T>, N>(Arbitrary<T>{}) {}
};

template <typename T, typename U>
class Arbitrary<std::pair<T, U>, 1>
    : public AggregateOf<
          std::pair<typename std::remove_const<T>::type, typename std::remove_const<U>::type>,
          Arbitrary<typename std::remove_const<T>::type>,
          Arbitrary<typename std::remove_const<U>::type>> {
public:
    Arbitrary()
        : AggregateOf<
              std::pair<typename std::remove_const<T>::type, typename std::remove_const<U>::type>,
              Arbitrary<typename std::remove_const<T>::type>,
              Arbitrary<typename std::remove_const<U>::type>>(
              Arbitrary<typename std::remove_const<T>::type>{},
              Arbitrary<typename std::remove_const<U>::type>{}) {}
};


template <typename... T>
class Arbitrary<std::tuple<T...>, 1>
    : public AggregateOf<std::tuple<typename std::remove_const<T>::type...>,
                         Arbitrary<typename std::remove_const<T>::type>...> {
public:
    Arbitrary()
        : AggregateOf<std::tuple<typename std::remove_const<T>::type...>,
                      Arbitrary<typename std::remove_const<T>::type>...>(
              Arbitrary<typename std::remove_const<T>::type>{}...) {}
};

template <typename T>
class Arbitrary<const T, 2> : public Arbitrary<T> {};

template <typename T>
using is_enum_type = typename std::enable_if<std::is_enum<T>::value>::type;

template <typename T>
struct Arbitrary<T, 2, is_enum_type<T>> {
    static_assert(detail::always_false<T>::value,
                  "Enum domains need ElementOf with the valid enumerators");
};

#if ZEROERR_CXX_STANDARD >= 17
template <typename T>
class Arbitrary<std::optional<T>, 1>
    : public Domain<std::optional<T>, std::pair<bool, typename Arbitrary<T>::CorpusType>> {
    Arbitrary<T> inner;

public:
    using ValueType  = std::optional<T>;
    using CorpusType = std::pair<bool, typename Arbitrary<T>::CorpusType>;

    CorpusType GetRandomCorpus(Rng& rng) const override {
        if (rng.bounded(4) == 0) return CorpusType{false, inner.GetRandomCorpus(rng)};
        return CorpusType{true, inner.GetRandomCorpus(rng)};
    }

    ValueType GetValue(const CorpusType& v) const override {
        if (!v.first) return std::nullopt;
        return inner.GetValue(v.second);
    }

    CorpusType FromValue(const ValueType& v) const override {
        if (!v) {
            Rng rng(1);
            return CorpusType{false, inner.GetRandomCorpus(rng)};
        }
        return CorpusType{true, inner.FromValue(*v)};
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        if (only_shrink) {
            v.first = false;
            return;
        }
        if (rng.bounded(3) == 0) v.first = !v.first;
        else
            inner.Mutate(rng, v.second, only_shrink);
    }
};
#endif

template <typename Ptr, typename Inner>
class SmartPointerDomain
    : public Domain<Ptr, std::pair<bool, typename Inner::CorpusType>> {
    Inner inner;

public:
    using ValueType  = Ptr;
    using CorpusType = std::pair<bool, typename Inner::CorpusType>;

    explicit SmartPointerDomain(Inner inner) : inner(std::move(inner)) {}

    CorpusType GetRandomCorpus(Rng& rng) const override {
        if (rng.bounded(4) == 0) return CorpusType{false, inner.GetRandomCorpus(rng)};
        return CorpusType{true, inner.GetRandomCorpus(rng)};
    }

    ValueType GetValue(const CorpusType& v) const override {
        if (!v.first) return Ptr();
        return Ptr(new typename Inner::ValueType(inner.GetValue(v.second)));
    }

    CorpusType FromValue(const ValueType& v) const override {
        if (!v) {
            Rng rng(1);
            return CorpusType{false, inner.GetRandomCorpus(rng)};
        }
        return CorpusType{true, inner.FromValue(*v)};
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        if (only_shrink) {
            v.first = false;
            return;
        }
        if (rng.bounded(3) == 0) v.first = !v.first;
        else
            inner.Mutate(rng, v.second, only_shrink);
    }
};

template <typename T>
class Arbitrary<std::unique_ptr<T>, 1>
    : public SmartPointerDomain<std::unique_ptr<T>, Arbitrary<T>> {
public:
    Arbitrary() : SmartPointerDomain<std::unique_ptr<T>, Arbitrary<T>>(Arbitrary<T>{}) {}
};

template <typename T>
class Arbitrary<std::shared_ptr<T>, 1>
    : public SmartPointerDomain<std::shared_ptr<T>, Arbitrary<T>> {
public:
    Arbitrary() : SmartPointerDomain<std::shared_ptr<T>, Arbitrary<T>>(Arbitrary<T>{}) {}
};

#if ZEROERR_CXX_STANDARD >= 17
template <typename Variant, typename... Inner>
class VariantDomain
    : public Domain<Variant, std::pair<uint64_t, std::tuple<typename Inner::CorpusType...>>> {
public:
    using ValueType  = Variant;
    using CorpusType = std::pair<uint64_t, std::tuple<typename Inner::CorpusType...>>;

private:
    std::tuple<Inner...> inner_domains;

    template <unsigned I>
    typename std::enable_if<I + 1 == sizeof...(Inner), ValueType>::type get_value_at(
        uint64_t, const CorpusType& corpus) const {
        return Variant(std::in_place_index<I>,
                       std::get<I>(inner_domains).GetValue(std::get<I>(corpus.second)));
    }

    template <unsigned I>
    typename std::enable_if<I + 1 != sizeof...(Inner), ValueType>::type get_value_at(
        uint64_t index, const CorpusType& corpus) const {
        if (index == I)
            return Variant(std::in_place_index<I>,
                           std::get<I>(inner_domains).GetValue(std::get<I>(corpus.second)));
        return get_value_at<I + 1>(index, corpus);
    }

    template <unsigned I>
    typename std::enable_if<I + 1 == sizeof...(Inner), void>::type from_value_at(
        const Variant& value, CorpusType& corpus) const {
        corpus.first = I;
        std::get<I>(corpus.second) = std::get<I>(inner_domains).FromValue(std::get<I>(value));
    }

    template <unsigned I>
    typename std::enable_if<I + 1 != sizeof...(Inner), void>::type from_value_at(
        const Variant& value, CorpusType& corpus) const {
        if (value.index() == I) {
            corpus.first = I;
            std::get<I>(corpus.second) = std::get<I>(inner_domains).FromValue(std::get<I>(value));
            return;
        }
        from_value_at<I + 1>(value, corpus);
    }

    template <unsigned I>
    typename std::enable_if<I + 1 == sizeof...(Inner), void>::type mutate_at(
        Rng& rng, uint64_t, CorpusType& corpus, bool only_shrink) const {
        std::get<I>(inner_domains).Mutate(rng, std::get<I>(corpus.second), only_shrink);
    }

    template <unsigned I>
    typename std::enable_if<I + 1 != sizeof...(Inner), void>::type mutate_at(
        Rng& rng, uint64_t index, CorpusType& corpus, bool only_shrink) const {
        if (index == I) {
            std::get<I>(inner_domains).Mutate(rng, std::get<I>(corpus.second), only_shrink);
            return;
        }
        mutate_at<I + 1>(rng, index, corpus, only_shrink);
    }

    template <unsigned... I>
    CorpusType random_corpus(Rng& rng, detail::seq<I...>) const {
        CorpusType corpus;
        corpus.first  = rng.bounded(static_cast<uint32_t>(sizeof...(Inner)));
        corpus.second = typename CorpusType::second_type{
            std::get<I>(inner_domains).GetRandomCorpus(rng)...};
        return corpus;
    }

public:

    explicit VariantDomain(Inner... inner) : inner_domains(std::move(inner)...) {}

    CorpusType GetRandomCorpus(Rng& rng) const override {
        return random_corpus(rng, detail::gen_seq<sizeof...(Inner)>{});
    }

    ValueType GetValue(const CorpusType& v) const override {
        const uint64_t index = sizeof...(Inner) == 0 ? 0 : v.first % sizeof...(Inner);
        return get_value_at<0>(index, v);
    }

    CorpusType FromValue(const ValueType& v) const override {
        CorpusType corpus = GetRandomCorpusSeed();
        from_value_at<0>(v, corpus);
        return corpus;
    }

    CorpusType ParseCorpus(IRObject obj) const override {
        CorpusType corpus = IRObject::ToCorpus<CorpusType>(obj);
        if (sizeof...(Inner) != 0) corpus.first %= sizeof...(Inner);
        return corpus;
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        if (sizeof...(Inner) == 0) return;
        if (!only_shrink && rng.bounded(4) == 0)
            v.first = rng.bounded(static_cast<uint32_t>(sizeof...(Inner)));
        else
            mutate_at<0>(rng, v.first % sizeof...(Inner), v, only_shrink);
        v.first %= sizeof...(Inner);
    }

private:
    CorpusType GetRandomCorpusSeed() const {
        Rng rng(1);
        return GetRandomCorpus(rng);
    }
};

template <typename... Inner>
VariantDomain<std::variant<typename Inner::ValueType...>, Inner...> VariantOf(Inner&&... inner) {
    static_assert(sizeof...(Inner) > 0, "VariantOf requires at least one domain");
    return VariantDomain<std::variant<typename Inner::ValueType...>, Inner...>(
        std::move(inner)...);
}

template <typename... T>
class Arbitrary<std::variant<T...>, 1>
    : public VariantDomain<std::variant<T...>, Arbitrary<T>...> {
public:
    Arbitrary() : VariantDomain<std::variant<T...>, Arbitrary<T>...>(Arbitrary<T>{}...) {}
};
#endif

#if ZEROERR_CXX_STANDARD >= 17
template <typename Inner>
class OptionalDomain
    : public Domain<std::optional<typename Inner::ValueType>,
                    std::pair<bool, typename Inner::CorpusType>> {
    Inner inner;

public:
    using ValueType  = std::optional<typename Inner::ValueType>;
    using CorpusType = std::pair<bool, typename Inner::CorpusType>;

    explicit OptionalDomain(Inner inner) : inner(std::move(inner)) {}

    CorpusType GetRandomCorpus(Rng& rng) const override {
        if (rng.bounded(4) == 0) return CorpusType{false, inner.GetRandomCorpus(rng)};
        return CorpusType{true, inner.GetRandomCorpus(rng)};
    }

    ValueType GetValue(const CorpusType& v) const override {
        if (!v.first) return std::nullopt;
        return inner.GetValue(v.second);
    }

    CorpusType FromValue(const ValueType& v) const override {
        if (!v) {
            Rng rng(1);
            return CorpusType{false, inner.GetRandomCorpus(rng)};
        }
        return CorpusType{true, inner.FromValue(*v)};
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        if (only_shrink) {
            v.first = false;
            return;
        }
        if (rng.bounded(3) == 0) v.first = !v.first;
        else
            inner.Mutate(rng, v.second, only_shrink);
    }
};

template <typename Inner>
OptionalDomain<typename std::decay<Inner>::type> OptionalOf(Inner inner) {
    return OptionalDomain<typename std::decay<Inner>::type>(
        static_cast<typename std::decay<Inner>::type>(std::move(inner)));
}
#endif

template <typename Ptr, typename Inner>
SmartPointerDomain<Ptr, typename std::decay<Inner>::type> SmartPointerOf(Inner inner) {
    return SmartPointerDomain<Ptr, typename std::decay<Inner>::type>(
        static_cast<typename std::decay<Inner>::type>(std::move(inner)));
}

}  // namespace zeroerr

ZEROERR_SUPPRESS_COMMON_WARNINGS_POP