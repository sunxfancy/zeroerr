#pragma once

#include "zeroerr/internal/config.h"

#include "zeroerr/domains/arbitrary.h"
#include "zeroerr/domains/domain.h"
#include "zeroerr/domains/in_range.h"

#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH

namespace zeroerr {

template <typename T>
class JustDomain : public DomainConvertable<T> {
    T value;

public:
    using ValueType  = T;
    using CorpusType = T;

    explicit JustDomain(T value) : value(std::move(value)) {}

    CorpusType GetRandomCorpus(Rng&) const override { return value; }

    CorpusType ParseCorpus(IRObject) const override { return value; }

    void Mutate(Rng&, CorpusType& v, bool) const override { v = value; }
};

template <typename T>
JustDomain<typename std::decay<T>::type> Just(T&& value) {
    return JustDomain<typename std::decay<T>::type>(std::forward<T>(value));
}

template <typename Inner, typename Mapper>
class MapDomain : public Domain<
                      typename std::decay<decltype(std::declval<Mapper>()(
                          std::declval<typename Inner::ValueType>()))>::type,
                      typename Inner::CorpusType> {
protected:
    Inner  inner;
    Mapper mapper;

public:
    using ValueType  = typename std::decay<decltype(std::declval<Mapper>()(
        std::declval<typename Inner::ValueType>()))>::type;
    using CorpusType = typename Inner::CorpusType;

    MapDomain(Inner inner, Mapper mapper) : inner(std::move(inner)), mapper(std::move(mapper)) {}

    CorpusType GetRandomCorpus(Rng& rng) const override { return inner.GetRandomCorpus(rng); }

    ValueType GetValue(const CorpusType& v) const override { return mapper(inner.GetValue(v)); }

    CorpusType FromValue(const ValueType&) const override {
        throw std::runtime_error("Map domain cannot invert values without an inverse function");
    }

    CorpusType ParseCorpus(IRObject v) const override { return inner.ParseCorpus(std::move(v)); }

    IRObject SerializeCorpus(const CorpusType& v) const override {
        return inner.SerializeCorpus(v);
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        inner.Mutate(rng, v, only_shrink);
    }
};

template <typename Inner, typename Mapper, typename Inverse>
class InvertibleMapDomain : public MapDomain<Inner, Mapper> {
    Inverse inverse;

public:
    using ValueType  = typename MapDomain<Inner, Mapper>::ValueType;
    using CorpusType = typename Inner::CorpusType;

    InvertibleMapDomain(Inner inner, Mapper mapper, Inverse inverse)
        : MapDomain<Inner, Mapper>(std::move(inner), std::move(mapper)),
          inverse(std::move(inverse)) {}

    CorpusType FromValue(const ValueType& v) const override {
        return this->inner.FromValue(inverse(v));
    }
};

template <typename Inner, typename Mapper>
MapDomain<typename std::decay<Inner>::type, typename std::decay<Mapper>::type> Map(Inner&& inner,
                                                                               Mapper&& mapper) {
    return MapDomain<typename std::decay<Inner>::type, typename std::decay<Mapper>::type>(
        static_cast<typename std::decay<Inner>::type>(std::forward<Inner>(inner)),
        static_cast<typename std::decay<Mapper>::type>(std::forward<Mapper>(mapper)));
}

template <typename Inner, typename Mapper, typename Inverse>
InvertibleMapDomain<typename std::decay<Inner>::type, typename std::decay<Mapper>::type,
                    typename std::decay<Inverse>::type>
Map(Inner&& inner, Mapper&& mapper, Inverse&& inverse) {
    return InvertibleMapDomain<typename std::decay<Inner>::type, typename std::decay<Mapper>::type,
                               typename std::decay<Inverse>::type>(
        static_cast<typename std::decay<Inner>::type>(std::forward<Inner>(inner)),
        static_cast<typename std::decay<Mapper>::type>(std::forward<Mapper>(mapper)),
        static_cast<typename std::decay<Inverse>::type>(std::forward<Inverse>(inverse)));
}

template <typename Inner, typename Predicate>
class FilterDomain : public Domain<typename Inner::ValueType, typename Inner::CorpusType> {
    Inner     inner;
    Predicate predicate;

    bool accepts(const typename Inner::CorpusType& corpus) const {
        return static_cast<bool>(predicate(inner.GetValue(corpus)));
    }

public:
    using ValueType  = typename Inner::ValueType;
    using CorpusType = typename Inner::CorpusType;

    FilterDomain(Inner inner, Predicate predicate)
        : inner(std::move(inner)), predicate(std::move(predicate)) {}

    CorpusType GetRandomCorpus(Rng& rng) const override {
        for (int attempt = 0; attempt < 10000; ++attempt) {
            CorpusType corpus = inner.GetRandomCorpus(rng);
            if (accepts(corpus)) return corpus;
        }
        throw std::runtime_error("Filter domain could not generate a matching value");
    }

    ValueType GetValue(const CorpusType& v) const override { return inner.GetValue(v); }

    CorpusType FromValue(const ValueType& v) const override {
        CorpusType corpus = inner.FromValue(v);
        if (!accepts(corpus)) throw std::invalid_argument("Value is outside the filtered domain");
        return corpus;
    }

    CorpusType ParseCorpus(IRObject v) const override {
        CorpusType corpus = inner.ParseCorpus(std::move(v));
        if (accepts(corpus)) return corpus;
        Rng rng(1);
        return GetRandomCorpus(rng);
    }

    IRObject SerializeCorpus(const CorpusType& v) const override {
        return inner.SerializeCorpus(v);
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        CorpusType candidate = v;
        inner.Mutate(rng, candidate, only_shrink);
        if (accepts(candidate)) {
            v = std::move(candidate);
            return;
        }
        v = GetRandomCorpus(rng);
    }
};

template <typename Inner, typename Predicate>
FilterDomain<typename std::decay<Inner>::type, typename std::decay<Predicate>::type> Filter(
    Inner&& inner, Predicate&& predicate) {
    return FilterDomain<typename std::decay<Inner>::type, typename std::decay<Predicate>::type>(
        static_cast<typename std::decay<Inner>::type>(std::forward<Inner>(inner)),
        static_cast<typename std::decay<Predicate>::type>(std::forward<Predicate>(predicate)));
}

template <typename T>
class OneOfDomain : public Domain<T, std::pair<uint64_t, IRObject>> {
    struct Concept {
        virtual ~Concept() {}
        virtual Concept* Clone() const                         = 0;
        virtual IRObject Random(Rng& rng) const                = 0;
        virtual T        Value(const IRObject& corpus) const   = 0;
        virtual bool     TryFromValue(const T& value, IRObject& corpus) const = 0;
        virtual void     Mutate(Rng& rng, IRObject& corpus, bool only_shrink) const = 0;
    };

    template <typename DomainType>
    struct Model : Concept {
        DomainType domain;
        explicit Model(DomainType domain) : domain(std::move(domain)) {}
        Concept* Clone() const override { return new Model(*this); }
        IRObject Random(Rng& rng) const override {
            return domain.SerializeCorpus(domain.GetRandomCorpus(rng));
        }
        T Value(const IRObject& corpus) const override {
            return domain.GetValue(domain.ParseCorpus(corpus));
        }
        bool TryFromValue(const T& value, IRObject& corpus) const override {
            try {
                corpus = domain.SerializeCorpus(domain.FromValue(value));
                return true;
            } catch (...) {
                return false;
            }
        }
        void Mutate(Rng& rng, IRObject& corpus, bool only_shrink) const override {
            typename DomainType::CorpusType parsed = domain.ParseCorpus(corpus);
            domain.Mutate(rng, parsed, only_shrink);
            corpus = domain.SerializeCorpus(parsed);
        }
    };

    std::vector<std::shared_ptr<Concept>> domains;

public:
    using ValueType  = T;
    using CorpusType = std::pair<uint64_t, IRObject>;

    OneOfDomain() = default;
    OneOfDomain(const OneOfDomain& other) : domains(other.domains) {}
    OneOfDomain& operator=(const OneOfDomain& other) {
        domains = other.domains;
        return *this;
    }

    template <typename DomainType>
    void Add(DomainType domain) {
        domains.push_back(std::shared_ptr<Concept>(
            new Model<typename std::decay<DomainType>::type>(std::move(domain))));
    }

    CorpusType GetRandomCorpus(Rng& rng) const override {
        if (domains.empty()) throw std::invalid_argument("OneOf requires at least one domain");
        const uint64_t index = rng.bounded(static_cast<uint32_t>(domains.size()));
        return CorpusType{index, domains[static_cast<size_t>(index)]->Random(rng)};
    }

    ValueType GetValue(const CorpusType& v) const override {
        if (domains.empty()) throw std::invalid_argument("OneOf requires at least one domain");
        return domains[static_cast<size_t>(v.first % domains.size())]->Value(v.second);
    }

    CorpusType FromValue(const ValueType& v) const override {
        for (size_t i = 0; i < domains.size(); ++i) {
            IRObject corpus;
            if (domains[i]->TryFromValue(v, corpus)) return CorpusType{i, corpus};
        }
        throw std::invalid_argument("Value is outside every OneOf domain");
    }

    CorpusType ParseCorpus(IRObject obj) const override {
        CorpusType corpus = IRObject::ToCorpus<CorpusType>(obj);
        if (!domains.empty()) corpus.first %= domains.size();
        return corpus;
    }

    void Mutate(Rng& rng, CorpusType& v, bool only_shrink) const override {
        if (domains.empty()) return;
        if (!only_shrink && domains.size() > 1 && rng.bounded(4) == 0) {
            v = GetRandomCorpus(rng);
            return;
        }
        v.first %= domains.size();
        domains[static_cast<size_t>(v.first)]->Mutate(rng, v.second, only_shrink);
    }
};

template <typename First, typename... Rest>
OneOfDomain<typename std::decay<First>::type::ValueType> OneOf(First&& first, Rest&&... rest) {
    OneOfDomain<typename std::decay<First>::type::ValueType> domain;
    domain.Add(static_cast<typename std::decay<First>::type>(std::forward<First>(first)));
    int unused[] = {
        0,
        (domain.Add(static_cast<typename std::decay<Rest>::type>(std::forward<Rest>(rest))), 0)...};
    (void)unused;
    return domain;
}

template <typename T>
typename std::enable_if<std::is_integral<T>::value, InRange<T>>::type Positive() {
    return InRange<T>(T(1), (std::numeric_limits<T>::max)());
}

template <typename T>
typename std::enable_if<std::is_floating_point<T>::value, InRange<T>>::type Positive() {
    return InRange<T>((std::numeric_limits<T>::min)(), (std::numeric_limits<T>::max)());
}

template <typename T>
typename std::enable_if<std::is_integral<T>::value, InRange<T>>::type NonNegative() {
    return InRange<T>(T(0), (std::numeric_limits<T>::max)());
}

template <typename T>
typename std::enable_if<std::is_floating_point<T>::value, InRange<T>>::type NonNegative() {
    return InRange<T>(T(0), (std::numeric_limits<T>::max)());
}

template <typename T>
FilterDomain<Arbitrary<T>, std::function<bool(T)>> NonZero() {
    return Filter(Arbitrary<T>(), std::function<bool(T)>([](T value) { return value != T(0); }));
}

}  // namespace zeroerr

ZEROERR_SUPPRESS_COMMON_WARNINGS_POP
