#pragma once
#include "zeroerr/internal/config.h"

#include "zeroerr/color.h"
#include "zeroerr/print.h"

#include <utility>

ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH

#ifndef ZEROERR_DISABLE_DBG_MARCO
#define dbg(...) zeroerr::DebugExpr(__FILE__, __LINE__, __func__, #__VA_ARGS__, __VA_ARGS__)
#else
#define dbg(...) (__VA_ARGS__)
#endif

namespace zeroerr {

template <class T1, class... T>
struct last {
    using type = typename last<T...>::type;
};

template <class T1>
struct last<T1> {
    using type = T1;
};

/**
 * @brief get_last is a function to get the last argument of a variadic template.
 *        It is used by DebugExpr.
 */
template <typename T>
T get_last(T&& value) {
    return std::forward<T>(value);
}

template <typename First, typename Second, typename... Rest>
auto get_last(First&&, Second&& next, Rest&&... rest) -> typename last<Second, Rest...>::type {
    return zeroerr::get_last(std::forward<Second>(next), std::forward<Rest>(rest)...);
}


/**
 * @brief DebugExpr is a function to print any type of variable with its type name.
 *        It is used by dbg macro.
 */
template <typename... T>
auto DebugExpr(const char* file, unsigned line, const char* func, const char* exprs, T... t) ->
    typename last<T...>::type {
    zeroerr::String fileName(file);
    auto        p = fileName.find_last_of('/');
    if (p != zeroerr::String::npos) fileName = fileName.substr(p + 1);

    getStderrPrinter().os << Dim << "[" << fileName << ":" << line << " " << func << "] " << Reset;
    getStderrPrinter().os << FgCyan << exprs << Reset << " = ";
    Printer print(getStderrPrinter().os);
    print.line_break = "";
    print(t...);
    getStderrPrinter().os << " (" << FgGreen;
    zeroerr::String typenames[] = {print.type(t)...};
    for (unsigned i = 0; i < sizeof...(T); ++i) {
        if (i != 0) getStderrPrinter().os << ", ";
        getStderrPrinter().os << typenames[i];
    }
    getStderrPrinter().os << Reset << ")" << '\n';
    return get_last(t...);
}


}  // namespace zeroerr

ZEROERR_SUPPRESS_COMMON_WARNINGS_POP