#pragma once
#include "zeroerr/internal/config.h"

#include "zeroerr/internal/typetraits.h"

#include "zeroerr/domains/aggregate_of.h"
#include "zeroerr/domains/container_of.h"
#include "zeroerr/domains/domain.h"

#include <limits>
#include <memory>
#include <utility>
#if ZEROERR_CXX_STANDARD >= 17
#include <optional>
#endif

ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH

namespace zeroerr {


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

    CorpusType GetRandomCorpus(Rng& rng) const override { return static_cast<T>(rng.bounded(100)); }

    void Mutate(Rng& rng, CorpusType& v, bool) const override {
        v = static_cast<T>(rng.bounded(100));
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

    CorpusType GetRandomCorpus(Rng& rng) const override { return static_cast<T>(rng.bounded(100)); }

    void Mutate(Rng& rng, CorpusType& v, bool) const override {
        v = static_cast<T>(rng.bounded(100));
        v -= 50;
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
        return static_cast<T>(rng.bounded(1000));
    }

    void Mutate(Rng& rng, CorpusType& v, bool) const override {
        v = static_cast<T>(rng.bounded(1000));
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
using is_modifiable = typename std::enable_if<
    detail::is_modifiable<T>::value && !detail::is_associative_container<T>::value>::type;

template <typename T>
class Arbitrary<T, 1, is_modifiable<T>>
    : public SequenceContainerOf<T, Arbitrary<typename T::value_type>> {
public:
    Arbitrary()
        : SequenceContainerOf<T, Arbitrary<typename T::value_type>>(
              Arbitrary<typename T::value_type>{}) {}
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
class Arbitrary<T, 2, is_enum_type<T>> : public DomainConvertable<T> {
public:
    using ValueType  = T;
    using CorpusType = T;

    CorpusType GetRandomCorpus(Rng& rng) const override {
        return static_cast<T>(static_cast<typename std::underlying_type<T>::type>(rng.bounded(8)));
    }

    void Mutate(Rng& rng, CorpusType& v, bool) const override { v = GetRandomCorpus(rng); }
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