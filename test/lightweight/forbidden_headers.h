// Include immediately after the library, before any other consumer includes.
// libstdc++ <memory> includes <ostream>/<string> for C++20 unique_ptr insertion.
// The diagnostic address-of fallback needs <memory>. The standalone String must
// remain free of these headers even in C++20. Other heavy headers stay forbidden.
#if !(defined(ZEROERR_TEST_CORE_USES_MEMORY) && defined(__GLIBCXX__) && __cplusplus >= 202002L)
#if defined(_STRING_) || defined(_XSTRING_) || defined(_OSTREAM_) || defined(_IOSTREAM_) || \
    defined(_GLIBCXX_STRING) || defined(_GLIBCXX_OSTREAM) || defined(_BASIC_STRING_H) || \
    defined(_LIBCPP_STRING) || defined(_LIBCPP_OSTREAM)
#error "Default zeroerr consumer introduced a forbidden string or stream header"
#endif
#endif

#if defined(_SSTREAM_) || defined(_CHRONO_) || defined(_REGEX_) || defined(_MUTEX_) || defined(_COMPLEX_) || \
    defined(_GLIBCXX_SSTREAM) || defined(_GLIBCXX_CHRONO) || defined(_GLIBCXX_REGEX) || \
    defined(_GLIBCXX_MUTEX) || defined(_GLIBCXX_COMPLEX) || defined(_LIBCPP_SSTREAM) || \
    defined(_LIBCPP_CHRONO) || defined(_LIBCPP_REGEX) || defined(_LIBCPP_MUTEX) || defined(_LIBCPP_COMPLEX)
#error "Default zeroerr consumer introduced a forbidden stream, clock, regex, mutex or complex header"
#endif

#if defined(_LIBCPP_REMOVE_TRANSITIVE_INCLUDES) && !defined(ZEROERR_TEST_TRANSITIVE_INCLUDES_PRESET)
#error "zeroerr leaked the libc++ transitive include setting"
#endif

#if defined(_GLIBCXX_MAP) || defined(_GLIBCXX_VECTOR) || defined(_GLIBCXX_FUNCTIONAL) || \
    defined(_LIBCPP_MAP) || defined(_LIBCPP_VECTOR) || defined(_LIBCPP_FUNCTIONAL) || \
    defined(_MAP_) || defined(_VECTOR_) || defined(_FUNCTIONAL_)
#error "Default consumer introduced map, vector or functional"
#endif

#if defined(_GLIBCXX_ATOMIC) || defined(_GLIBCXX_TUPLE) || defined(_LIBCPP_ATOMIC) || \
    defined(_LIBCPP_TUPLE) || defined(_ATOMIC_) || defined(_TUPLE_)
#error "Default consumer introduced atomic or tuple"
#endif

// MSVC's STL can include these C wrappers transitively even in the default
// consumer. Only enforce their transitive absence on libstdc++ and libc++.
#if defined(_GLIBCXX_CSTDIO) || defined(_GLIBCXX_CSTRING) || defined(_GLIBCXX_CERRNO) || \
    defined(_LIBCPP_CSTDIO) || defined(_LIBCPP_CSTRING) || defined(_LIBCPP_CERRNO)
#error "Default consumer introduced cstdio, cstring or cerrno"
#endif
