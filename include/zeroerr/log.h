#pragma once

// libc++ offers compatibility-only transitive includes through C++20.
// Suppress those while loading our explicit dependencies, then restore the
// caller's setting. This does not change standard-library types or ABI.
#pragma push_macro("_LIBCPP_REMOVE_TRANSITIVE_INCLUDES")
#ifndef _LIBCPP_REMOVE_TRANSITIVE_INCLUDES
#define _LIBCPP_REMOVE_TRANSITIVE_INCLUDES
#endif

#include "zeroerr/internal/config.h"

#include "zeroerr/internal/threadsafe.h"
#include "zeroerr/internal/typetraits.h"

#include "zeroerr/dbg.h"
#include "zeroerr/format.h"
#include "zeroerr/print.h"

#include "zeroerr/internal/time.h"
#include <iosfwd>
#include <cstddef>
#include <map>
#include "zeroerr/string.h"
#include <utility>
#include <vector>

ZEROERR_SUPPRESS_COMMON_WARNINGS_PUSH

extern const char* ZEROERR_LOG_CATEGORY;

namespace zeroerr {

// clang-format off
#define ZEROERR_INFO(...)  ZEROERR_SUPPRESS_VARIADIC_MACRO ZEROERR_EXPAND(ZEROERR_INFO_(__VA_ARGS__)) ZEROERR_SUPPRESS_VARIADIC_MACRO_POP
#define ZEROERR_LOG(...)   ZEROERR_SUPPRESS_VARIADIC_MACRO ZEROERR_EXPAND(ZEROERR_LOG_(LOG_l, __VA_ARGS__)) ZEROERR_SUPPRESS_VARIADIC_MACRO_POP
#define ZEROERR_WARN(...)  ZEROERR_SUPPRESS_VARIADIC_MACRO ZEROERR_EXPAND(ZEROERR_LOG_(WARN_l, __VA_ARGS__)) ZEROERR_SUPPRESS_VARIADIC_MACRO_POP
#define ZEROERR_ERROR(...) ZEROERR_SUPPRESS_VARIADIC_MACRO ZEROERR_EXPAND(ZEROERR_LOG_(ERROR_l, __VA_ARGS__)) ZEROERR_SUPPRESS_VARIADIC_MACRO_POP
#define ZEROERR_FATAL(...) ZEROERR_SUPPRESS_VARIADIC_MACRO ZEROERR_EXPAND(ZEROERR_LOG_(FATAL_l, __VA_ARGS__)) ZEROERR_SUPPRESS_VARIADIC_MACRO_POP
// clang-format on

#ifdef ZEROERR_USE_SHORT_LOG_MACRO

#ifdef INFO
#undef INFO
#endif

#ifdef LOG
#undef LOG
#endif

#ifdef WARN
#undef WARN
#endif

#ifdef ERR
#undef ERR
#endif

#ifdef FATAL
#undef FATAL
#endif

#ifdef VERBOSE
#undef VERBOSE
#endif

#define INFO(...)  ZEROERR_INFO(__VA_ARGS__)
#define LOG(...)   ZEROERR_LOG(__VA_ARGS__)
#define WARN(...)  ZEROERR_WARN(__VA_ARGS__)
#define ERR(...)   ZEROERR_ERROR(__VA_ARGS__)
#define FATAL(...) ZEROERR_FATAL(__VA_ARGS__)
#define VERBOSE(v) ZEROERR_VERBOSE(v)

#define LOG_GET(func, id, name, type) ZEROERR_LOG_GET(func, id, name, type)

#endif  // ZEROERR_USE_SHORT_LOG_MACRO

#define ZEROERR_LOG_IF(condition, ACTION, ...) \
    do {                                       \
        if (condition) ACTION(__VA_ARGS__);    \
    } while (0)


#define INFO_IF(cond, ...)  ZEROERR_LOG_IF(cond, ZEROERR_INFO, __VA_ARGS__)
#define LOG_IF(cond, ...)   ZEROERR_LOG_IF(cond, ZEROERR_LOG, __VA_ARGS__)
#define WARN_IF(cond, ...)  ZEROERR_LOG_IF(cond, ZEROERR_WARN, __VA_ARGS__)
#define ERR_IF(cond, ...)   ZEROERR_LOG_IF(cond, ZEROERR_ERROR, __VA_ARGS__)
#define FATAL_IF(cond, ...) ZEROERR_LOG_IF(cond, ZEROERR_FATAL, __VA_ARGS__)


#define ZEROERR_LOG_EVERY_(n, ACTION, ...) \
    do {                                   \
        static unsigned counter = 0;       \
        if (counter == 0) {                \
            counter = n;                   \
            ACTION(__VA_ARGS__);           \
        }                                  \
        --counter;                         \
    } while (0)


#define INFO_EVERY_(n, ...)  ZEROERR_LOG_EVERY_(n, ZEROERR_INFO, __VA_ARGS__)
#define LOG_EVERY_(n, ...)   ZEROERR_LOG_EVERY_(n, ZEROERR_LOG, __VA_ARGS__)
#define WARN_EVERY_(n, ...)  ZEROERR_LOG_EVERY_(n, ZEROERR_WARN, __VA_ARGS__)
#define ERR_EVERY_(n, ...)   ZEROERR_LOG_EVERY_(n, ZEROERR_ERROR, __VA_ARGS__)
#define FATAL_EVERY_(n, ...) ZEROERR_LOG_EVERY_(n, ZEROERR_FATAL, __VA_ARGS__)


#define ZEROERR_LOG_IF_EVERY_(n, cond, ACTION, ...) \
    do {                                            \
        if (cond) {                                 \
            static unsigned counter = 0;            \
            if (counter == 0) {                     \
                counter = n;                        \
                ACTION(__VA_ARGS__);                \
            }                                       \
            --counter;                              \
        }                                           \
    } while (0)

#define INFO_IF_EVERY_(n, cond, ...)  ZEROERR_LOG_IF_EVERY_(n, cond, ZEROERR_INFO, __VA_ARGS__)
#define LOG_IF_EVERY_(n, cond, ...)   ZEROERR_LOG_IF_EVERY_(n, cond, ZEROERR_LOG, __VA_ARGS__)
#define WARN_IF_EVERY_(n, cond, ...)  ZEROERR_LOG_IF_EVERY_(n, cond, ZEROERR_WARN, __VA_ARGS__)
#define ERR_IF_EVERY_(n, cond, ...)   ZEROERR_LOG_IF_EVERY_(n, cond, ZEROERR_ERROR, __VA_ARGS__)
#define FATAL_IF_EVERY_(n, cond, ...) ZEROERR_LOG_IF_EVERY_(n, cond, ZEROERR_FATAL, __VA_ARGS__)

#define ZEROERR_LOG_FIRST(cond, ACTION, ...) \
    do {                                     \
        static bool first = true;            \
        if (first && (cond)) {               \
            first = false;                   \
            ACTION(__VA_ARGS__);             \
        }                                    \
    } while (0)

#define INFO_FIRST(cond, ...)  ZEROERR_LOG_FIRST(cond, ZEROERR_INFO, __VA_ARGS__)
#define LOG_FIRST(cond, ...)   ZEROERR_LOG_FIRST(cond, ZEROERR_LOG, __VA_ARGS__)
#define WARN_FIRST(cond, ...)  ZEROERR_LOG_FIRST(cond, ZEROERR_WARN, __VA_ARGS__)
#define ERR_FIRST(cond, ...)   ZEROERR_LOG_FIRST(cond, ZEROERR_ERROR, __VA_ARGS__)
#define FATAL_FIRST(cond, ...) ZEROERR_LOG_FIRST(cond, ZEROERR_FATAL, __VA_ARGS__)

#define ZEROERR_LOG_FIRST_(n, cond, ACTION, ...) \
    do {                                         \
        static unsigned counter = n;             \
        if (counter && (cond)) {                 \
            counter--;                           \
            ACTION(__VA_ARGS__);                 \
        }                                        \
    } while (0)

#define INFO_FIRST_(n, cond, ...)  ZEROERR_LOG_FIRST_(n, cond, ZEROERR_INFO, __VA_ARGS__)
#define LOG_FIRST_(n, cond, ...)   ZEROERR_LOG_FIRST_(n, cond, ZEROERR_LOG, __VA_ARGS__)
#define WARN_FIRST_(n, cond, ...)  ZEROERR_LOG_FIRST_(n, cond, ZEROERR_WARN, __VA_ARGS__)
#define ERR_FIRST_(n, cond, ...)   ZEROERR_LOG_FIRST_(n, cond, ZEROERR_ERROR, __VA_ARGS__)
#define FATAL_FIRST_(n, cond, ...) ZEROERR_LOG_FIRST_(n, cond, ZEROERR_FATAL, __VA_ARGS__)

#ifdef _DEBUG
#define DLOG(ACTION, ...) ZEROERR_EXPAND(ACTION(__VA_ARGS__))
#else
#define DLOG(ACTION, ...)
#endif

extern int _ZEROERR_G_VERBOSE;

#define ZEROERR_VERBOSE(v) if (zeroerr::_ZEROERR_G_VERBOSE >= (v))

// A static stream may drain after its call sites would have been destroyed.
// Keep one immutable descriptor per site for the lifetime of the process.
#define ZEROERR_LOG_(severity, message, ...)                                        \
    do {                                                                            \
        ZEROERR_G_CONTEXT_SCOPE(true);                                              \
        auto msg = zeroerr::makeLogRecord(__VA_ARGS__);                             \
                                                                                    \
        static const auto* const log_info = new zeroerr::LogInfo{__FILE__,          \
                                         __func__,                                  \
                                         message,                                   \
                                         ZEROERR_LOG_CATEGORY,                      \
                                         __LINE__,                                  \
                                         sizeof(msg.entry),                         \
                                         zeroerr::LogSeverity::severity};           \
        msg.entry.info = log_info;                                                  \
        msg.stream.write(std::move(msg.entry));                                     \
    } while (0)

#define ZEROERR_INFO_(...) \
    ZEROERR_INFO_IMPL(ZEROERR_NAMEGEN(_capture_), ZEROERR_NAMEGEN(_capture_), __VA_ARGS__)

#define ZEROERR_INFO_IMPL(mb_name, v_name, ...)                                \
    auto v_name = zeroerr::MakeContextScope([&](zeroerr::StringBuffer& _capture_name) { \
        zeroerr::Printer print(_capture_name);                                          \
        print.isQuoted = false;                                                \
        print(__VA_ARGS__);                                                    \
    })

#ifdef ZEROERR_G_CONTEXT_SCOPE
#undef ZEROERR_G_CONTEXT_SCOPE
#endif

#define ZEROERR_G_CONTEXT_SCOPE(x)                                                     \
    if (x) {                                                                           \
        for (auto* zeroerr_context_scope : zeroerr::_ZEROERR_G_CONTEXT_SCOPE_VECTOR) { \
            zeroerr_context_scope->str(zeroerr::getStderrPrinter().os);                                     \
        }                                                                              \
    }

#ifdef ZEROERR_PRINT_ASSERT_DEFAULT_PRINTER
#undef ZEROERR_PRINT_ASSERT_DEFAULT_PRINTER
#endif

#define ZEROERR_PRINT_ASSERT_DEFAULT_PRINTER(cond, level, ...) \
    ZEROERR_LOG_IF(cond, level, __VA_ARGS__)


// This macro can access the log in memory
#define ZEROERR_LOG_GET(func, id, name, type) \
    zeroerr::LogStream::getDefault().getLog<type>(#func, id, #name)


namespace detail {

template <typename T, unsigned... I>
zeroerr::String gen_str(const char* msg, const T& args, seq<I...>) {
    return format(msg, std::get<I>(args)...);
}

template <typename T>
zeroerr::String gen_str(const char* msg, const T&, seq<>) {
    return msg;
}

}  // namespace detail


enum LogSeverity {
    INFO_l,  // it will not write to file if no other log related
    LOG_l,
    WARN_l,
    ERROR_l,
    FATAL_l,  // it will contain a stack trace
};

/**
 * @brief LogInfo is a struct to store the meta data of the log message.
 * @details LogInfo is a struct to store the meta data of the log message.
 * It contains filename, function, message, category, line number, size, and severity.
 * Those data is initialized when the first log message is created using a static
 * local variable in the function where the log message is put.
 *
 * For example:
 *   void foo() {
 *     log("Hello, {name}!", "John");
 *   }
 *
 * The inner implementation could be considered as (not exactly
 * since message is allocated from a pool):
 *   void foo() {
 *      static LogInfo log_info{
 *          __FILE__, __func__, "Hello, {name}!",
 *          ZEROERR_LOG_CATEGORY,
 *          __LINE__,
 *          sizeof("Hello, world!"),
 *          LogSeverity::INFO_l);
 *      LogMessage* logdata = new LogMessageImpl<zeroerr::String>("John");
 *      logdata->info = &log_info;
 *    }
 */
struct LogInfo {
    const char*                filename;
    const char*                function;
    const char*                message;
    const char*                category;
    unsigned                   line;
    unsigned                   size;
    LogSeverity                severity;
    std::map<zeroerr::String, int> names;

    // Literal spans between placeholders, parsed once per logging site.
    struct Literal { const char* data; std::size_t size; };
    std::vector<Literal> literals;

    LogInfo(const char* filename, const char* function, const char* message, const char* category,
            unsigned line, unsigned size, LogSeverity severity);
};

namespace detail {
struct LogInteger {
    unsigned long long magnitude;
    bool negative;
    template <typename T>
    explicit LogInteger(T value)
        : magnitude(static_cast<unsigned long long>(value)), negative(value < 0) {
        if (negative) magnitude = 0 - magnitude;
    }
};

template <typename... T> struct IntegerLog;
template <> struct IntegerLog<> : std::true_type {};
template <typename T, typename... Rest>
struct IntegerLog<T, Rest...> : std::integral_constant<bool,
    std::is_integral<T>::value && !std::is_same<T, bool>::value &&
    !std::is_same<T, char>::value && !std::is_same<T, wchar_t>::value &&
    sizeof(T) <= sizeof(unsigned long long) && IntegerLog<Rest...>::value> {};

void appendLogIntegers(String& out, const LogInfo& info, const LogInteger* values);
}  // namespace detail

struct LogMessage;
typedef zeroerr::String (*LogCustomCallback)(const LogMessage&, bool colorful);

/**
 * @brief set the log level
 */
extern void setLogLevel(LogSeverity level);

/**
 * @brief set the log category
 */
extern void setLogCategory(const char* categories);

/**
 * @brief set the log custom callback, this can support custom format of the log message
 */
extern void setLogCustomCallback(LogCustomCallback callback);

/**
 * @brief suspend the log to flush to the file
 */
extern void suspendLog();

/**
 * @brief resume the log to flush to the file
 */
extern void resumeLog();

/**
 * @brief LogMessage is a class to store the log message.
 * @details LogMessage is a class to store the log message and a base class
 * for all the messages implementation. You can create a log message with any
 * type of arguments and it will store the arguments in a tuple.
 * The log message can be converted to a string with the str() function.
 * You can also get the raw pointer of the arguments with the getRawLog() function.
 */
struct alignas(std::max_align_t) LogMessage {
    // time is assigned when the log message is created
    LogMessage();

    // convert the log message to a string
    virtual zeroerr::String str() const = 0;
    // Append the body without a line terminator. Preserve custom message types.
    virtual void appendTo(String& out) const { out += str(); }

    // get the raw data pointer of the field with the name
    virtual void* getRawLog(zeroerr::String name) const = 0;

    // a map of the data indexing by the field name
    // for example: log("print {i}", 1);
    // a map of {"i": "1"} will be returned
    virtual std::map<zeroerr::String, zeroerr::String> getData() const = 0;

    // meta data of this log message
    const LogInfo* info = nullptr;

    virtual ~LogMessage() = default;

    // recorded wall time
    Timestamp time;
};


/**
 * @brief LogMessageImpl is the implementation of the LogMessage.
 * @details LogMessageImpl is the implementation of the LogMessage. It stores
 * the arguments in a tuple and provides the str() function to convert the log
 * message to a string. All fields could be accessed by getRawLog() or getData().
 */
template <typename... T>
struct LogMessageImpl final : LogMessage {
    std::tuple<T...> args;
    LogMessageImpl(T... args) : LogMessage(), args(std::move(args)...) {}

    using Integers = detail::IntegerLog<typename std::remove_cv<T>::type...>;

    String str() const override {
        // Return the generic formatter's owned result without copying it.
        if (!Integers::value) return gen_str(info->message, args, detail::gen_seq<sizeof...(T)>{});
        String text;
        appendTo(text);
        return text;
    }

    void appendTo(String& out) const override {
        render(out, Integers{}, detail::gen_seq<sizeof...(T)>{});
    }

    template <unsigned... I>
    void render(String& out, std::false_type, detail::seq<I...> indices) const {
        out += gen_str(info->message, args, indices);
    }

    template <unsigned... I>
    void render(String& out, std::true_type, detail::seq<I...> indices) const {
        if (sizeof...(I) == 0) {
            out += info->message;
            return;
        }
        if (info->literals.size() != sizeof...(I) + 1) {
            render(out, std::false_type{}, indices);
            return;
        }
        const detail::LogInteger values[] = {detail::LogInteger(std::get<I>(args))...,
                                             detail::LogInteger(0)};
        detail::appendLogIntegers(out, *info, values);
    }

    // This is a helper class to get the raw pointer of the tuple
    struct GetTuplePtr {
        void* ptr = nullptr;
        template <typename H>
        void operator()(H& v) {
            ptr = (void*)&v;
        }
    };

    void* getRawLog(zeroerr::String name) const override {
        GetTuplePtr f;
        detail::visit_at(args, info->names.at(name), f);
        return f.ptr;
    }

    struct PrintTupleData {
        std::map<zeroerr::String, zeroerr::String> data;
        Printer                            print;
        zeroerr::String                        name;

        PrintTupleData() : print() {
            print.isCompact  = true;
            print.line_break = "";
        }

        template <typename H>
        void operator()(H& v) {
            data[name] = print(v);
        }
    };

    std::map<zeroerr::String, zeroerr::String> getData() const override {
        PrintTupleData printer;
        for (auto it = info->names.begin(); it != info->names.end(); ++it) {
            printer.name = it->first;
            detail::visit_at(args, it->second, printer);
        }
        return printer.data;
    }
};

struct DataBlock;
class LogStream;

class Logger {
public:
    virtual ~Logger()              = default;
    virtual void flush(DataBlock*) = 0;
};

struct PushResult {
    LogMessage* log;
    unsigned    size;
    LogStream&  stream;
};

/**
 * @brief LogIterator is a class to iterate the log messages.
 * @details LogIterator is a class to iterate the log messages. You can also filter
 * the log messages by message, function name, and line number.
 *
 * An example of using LogIterator:
 *    for (int i = 0; i < 10; ++i)
 *      log("i = {i}", i);
 *
 *    LogIterator it = LogStream::getDefault().begin("Hello, world!");
 *    LogIterator end = LogStream::getDefault().end();
 *
 *    for (; it != end; ++it) {
 *      LogMessage& msg = *it;
 *      std::cout << msg.str() << std::endl;   // "i = {i}"
 *      std::cout << it.get<int>("i") << std::endl; // "0", "1", "2", ...
 *    }
 */
class LogIterator {
public:
    LogIterator() : p(nullptr), q(nullptr) {}
    LogIterator(LogStream& stream, zeroerr::String message = "", zeroerr::String function_name = "",
                int line = -1);
    LogIterator(const LogIterator& rhs) : p(rhs.p), q(rhs.q) {}
    LogIterator& operator=(const LogIterator& rhs) {
        p = rhs.p;
        q = rhs.q;
        return *this;
    }

    LogIterator& operator++();
    LogIterator  operator++(int) {
        LogIterator tmp = *this;
        ++*this;
        return tmp;
    }

    template <typename T>
    T get(zeroerr::String name) {
        void* data = q->getRawLog(name);
        if (data) return *(T*)(data);
        return T{};
    }

    bool operator==(const LogIterator& rhs) const { return p == rhs.p && q == rhs.q; }
    bool operator!=(const LogIterator& rhs) const { return !(*this == rhs); }

    LogMessage& get() const { return *q; }
    LogMessage& operator*() const { return *q; }
    LogMessage* operator->() const { return q; }

    void check_at_safe_pos();

    friend class LogStream;

protected:
    bool check_filter();
    void next();

    DataBlock*  p;
    LogMessage* q;

    zeroerr::String function_name_filter;
    zeroerr::String message_filter;
    int         line_filter = -1;
};

/**
 * @brief LogStream is a class to manage the log messages.
 * @details LogStream is a class to manage the log messages. It can be used to
 * create log messages and push them to the logger. A default LogStream is
 * created when the first time you call getDefault() function (or first log happens).
 * You can also adjust the way to flush the messages and how the log messages are
 * written to the log file.
 */
class LogStream {
public:
    LogStream();
    virtual ~LogStream();

    enum FlushMode { FLUSH_AT_ONCE, FLUSH_WHEN_FULL, FLUSH_MANUALLY };
    enum LogMode { ASYNC, SYNC };
    enum DirMode {
        SINGLE_FILE       = 0,
        DAILY_FILE        = 1,
        SPLIT_BY_SEVERITY = 1 << 1,
        SPLIT_BY_CATEGORY = 1 << 2
    };


    /**
     * @brief push a log message to the stream
     * @tparam T The types of the arguments
     * @param args The arguments
     * @return PushResult The result of the push
     *
     * This function is used to push a log message to the stream. You can pass
     * any type of arguments to this function and it will create a log message
     * with the arguments. The log message is not written to the log file until
     * the stream is flushed.
     *
     * The log message is structured as a tuple of the arguments in the inner
     * implementation class LogMessageImpl. After the log message is created, it
     * used type erasure to return a LogMessage pointer to the caller.
     *
     * The stored data type is determined by the to_store_type_t<T> template.
     * For all the string type in raw pointer like const char* or char[],
     * it will be converted to zeroerr::String.
     * All reference type (including right value reference) will be converted
     * to the original type.
     */
    // Low-level API: callers must externally synchronize metadata assignment
    // and flush. Prefer LOG/ZEROERR_LOG for concurrent producers.
    template <typename... T>
    PushResult push(T&&... args) {
        static_assert(alignof(LogMessageImpl<detail::to_store_type_t<T>...>) <= alignof(std::max_align_t),
                      "Over-aligned log arguments are not supported");
        ZEROERR_LOCK(*mutex);
        unsigned size = sizeof(LogMessageImpl<detail::to_store_type_t<T>...>);
        void* p = alloc_block(size);
        LogMessage* msg =
            new (p) LogMessageImpl<detail::to_store_type_t<T>...>(std::forward<T>(args)...);
        commit_block(ZEROERR_LOAD(m_last), size);
        return {msg, size, *this};
    }


    // Construct arguments before acquiring the stream lock. Publish only complete
    // records, so a concurrent flush cannot observe partially initialized data.
    template <typename... T>
    void write(LogMessageImpl<T...>&& message) {
        static_assert(alignof(LogMessageImpl<T...>) <= alignof(std::max_align_t),
                      "Over-aligned log arguments are not supported");
#ifndef ZEROERR_NO_THREAD_SAFE
        if (async && flush_mode == FLUSH_WHEN_FULL) {
            writeAsync(message, sizeof(message), [](void* storage, LogMessage& source) {
                using Entry = LogMessageImpl<T...>;
                new (storage) Entry(std::move(static_cast<Entry&>(source)));
            });
            return;
        }
#endif
        ZEROERR_LOCK(*mutex);
        void* storage = alloc_block(sizeof(message));
        new (storage) LogMessageImpl<T...>(std::move(message));
        auto* last = ZEROERR_LOAD(m_last);
        commit_block(last, sizeof(message));
        if (flush_mode == FLUSH_AT_ONCE) flush_unlocked();
    }

    /**
     * @brief get a log message from the stream
     * @tparam T The type of the log message
     * @param func The function name of the log message
     * @param line The line number of the log message
     * @param name The name of field you want to get
     *
     * This function is used to get a log message from the stream and extract
     * the field with the name. The function will return the field with the type
     * T. However, this type must be specified by the caller.
     */
    template <typename T>
    T getLog(zeroerr::String func, unsigned line, zeroerr::String name) {
        void* data = getRawLog(func, line, name);
        if (data) return *(T*)(data);
        return T{};
    }

    /**
     * @brief get a log message from the stream
     * @tparam T The type of the log message
     * @param func The function name of the log message
     * @param msg The message of the log message
     * @param name The name of field you want to get
     *
     * This function is used to get a log message from the stream and extract
     * the field with the name. The function will return the field with the type
     * T. However, this type must be specified by the caller.
     */
    template <typename T>
    T getLog(zeroerr::String func, zeroerr::String msg, zeroerr::String name) {
        void* data = getRawLog(func, msg, name);
        if (data) return *(T*)(data);
        return T{};
    }

    LogIterator begin(zeroerr::String message = "", zeroerr::String function_name = "", int line = -1) {
        return LogIterator(*this, message, function_name, line);
    }
    LogIterator end() { return LogIterator(); }
    LogIterator current(zeroerr::String message = "", zeroerr::String function_name = "", int line = -1);

    void flush();
    void setFileLogger(zeroerr::String name, DirMode mode1 = SINGLE_FILE, DirMode mode2 = SINGLE_FILE,
                       DirMode mode3 = SINGLE_FILE);
    // Single file, one message body per line. Bypasses the global callback.
    void setMessageOnlyFileLogger(const String& name);
    void setStdoutLogger();
    void setStderrLogger();

    static LogStream& getDefault();

    void setFlushAtOnce() { setFlushMode(FLUSH_AT_ONCE); }
    void setFlushWhenFull() { setFlushMode(FLUSH_WHEN_FULL); }
    void setFlushManually() { setFlushMode(FLUSH_MANUALLY); }
    // With full-block flushing, use a bounded background writer. Configure
    // before starting producers. Explicit flush waits for all queued blocks.
    void setAsyncLog() { setLogMode(ASYNC); }
    void setSyncLog() { setLogMode(SYNC); }

    FlushMode getFlushMode() const { return flush_mode; }
    void      setFlushMode(FlushMode mode);
    LogMode   getLogMode() const { return log_mode; }
    void      setLogMode(LogMode mode);

    // Compatibility flag. Producers use the stream mutex or a lane mutex.
    bool use_lock_free = true;

    friend class LogIterator;

private:
    DataBlock* first;
    ZEROERR_ATOMIC(DataBlock*) m_last;
    Logger*   logger     = nullptr;
    FlushMode flush_mode = FLUSH_AT_ONCE;
    LogMode   log_mode   = SYNC;
#ifndef ZEROERR_NO_THREAD_SAFE
    detail::Mutex* mutex;
    detail::Mutex* output;
    DataBlock* spare = nullptr;
    struct AsyncWriter;
    AsyncWriter* async = nullptr;
    using MoveMessage = void (*)(void*, LogMessage&);
    void writeAsync(LogMessage& message, unsigned size, MoveMessage move);
    void configureAsync(LogMode mode, FlushMode flushing);
#endif

    // The implementation of alloc objects by giving a size
    void* alloc_block(unsigned size);
    void commit_block(DataBlock* block, unsigned size);
    void flush_unlocked();


    // The implementation of getLog which returns a raw pointer
    // This way can reduce the overhead of code generation by template
    void* getRawLog(zeroerr::String func, unsigned line, zeroerr::String name);
    void* getRawLog(zeroerr::String func, zeroerr::String msg, zeroerr::String name);
};


// A temporary owns argument storage while producers prepare records in parallel.
template <typename... T>
struct LogRecord {
    LogStream& stream;
    LogMessageImpl<detail::to_store_type_t<T>...> entry;
    LogRecord(LogStream& stream, T&&... args)
        : stream(stream), entry(std::forward<T>(args)...) {}
};

template <typename... T>
LogRecord<T...> makeLogRecord(LogStream& stream, T&&... args) {
    return LogRecord<T...>(stream, std::forward<T>(args)...);
}

template <typename... T>
LogRecord<T...> makeLogRecord(T&&... args) {
    return LogRecord<T...>(LogStream::getDefault(), std::forward<T>(args)...);
}

template <typename... T>
PushResult log(T&&... args) {
    return LogStream::getDefault().push(std::forward<T>(args)...);
}

template <typename... T>
PushResult log(LogStream& stream, T&&... args) {
    return stream.push(std::forward<T>(args)...);
}


/**
 * @brief ContextScope is a helper class created in each basic block where you use INFO().
 * The context scope can has lazy evaluated function F(zeroerr::StringBuffer&) that is called when the
 * assertation is failed
 */
class IContextScope {
public:
    /**
     * @brief Output context information to a stream
     * @param os The output stream to write context to
     */
    virtual void str(zeroerr::StringBuffer& os) const = 0;
};

extern thread_local std::vector<IContextScope*> _ZEROERR_G_CONTEXT_SCOPE_VECTOR;

/**
 * @brief Template implementation of context scope
 * @details Stores a callable that outputs context information when needed
 * during assertion failure
 * @tparam F Type of the callable function
 */
template <typename F>
class ContextScope : public IContextScope {
public:
    ContextScope(F f) : f_(f) { _ZEROERR_G_CONTEXT_SCOPE_VECTOR.push_back(this); }
    ~ContextScope() { _ZEROERR_G_CONTEXT_SCOPE_VECTOR.pop_back(); }

    virtual void str(zeroerr::StringBuffer& os) const override { return f_(os); }

protected:
    F f_;
};

/**
 * @brief Helper function to create a context scope
 * @tparam F Type of the callable function
 * @param f Function that will output context information
 * @return ContextScope instance that manages the context information
 */
template <typename F>
ContextScope<F> MakeContextScope(const F& f) {
    return ContextScope<F>(f);
}


}  // namespace zeroerr

ZEROERR_SUPPRESS_COMMON_WARNINGS_POP

#pragma pop_macro("_LIBCPP_REMOVE_TRANSITIVE_INCLUDES")
