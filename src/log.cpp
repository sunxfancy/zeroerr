#include <stdexcept>
#include <sstream>
#include <iostream>
#include <chrono>
#include "zeroerr/log.h"
#include "zeroerr/internal/threadsafe.h"

#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstddef>
#include <ctime>
#include <iomanip>
#include <unordered_set>
#include <map>
#include <vector>
#include <algorithm>
#ifndef ZEROERR_NO_THREAD_SAFE
#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>
#endif

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

const char* ZEROERR_LOG_CATEGORY = "default";


namespace zeroerr {

int _ZEROERR_G_VERBOSE = 0;

namespace detail {
static thread_local std::vector<IContextScope*> contextScopes;
void pushContextScope(IContextScope* scope) { contextScopes.push_back(scope); }
void popContextScope() { contextScopes.pop_back(); }
void printContextScopes() {
    for (auto* scope : contextScopes) scope->str(getStderrPrinter().os);
}
}  // namespace detail

// Field sets are usually small and read many times after construction.
template <class V>
struct LogFields<V>::Storage {
    std::vector<value_type> fields;
    typename std::vector<value_type>::iterator lower(const String& key) {
        return std::lower_bound(fields.begin(), fields.end(), key,
            [](const value_type& field, const String& name) { return field.first < name; });
    }
};

template <class V>
LogFields<V>::LogFields(const LogFields& other)
    : storage_(other.storage_ ? new Storage(*other.storage_) : nullptr) {}

template <class V>
LogFields<V>::~LogFields() { delete storage_; }

template <class V>
std::size_t LogFields<V>::size() const noexcept {
    return storage_ ? storage_->fields.size() : 0;
}

template <class V>
typename LogFields<V>::const_iterator LogFields<V>::begin() const noexcept {
    return storage_ ? storage_->fields.data() : nullptr;
}

template <class V>
typename LogFields<V>::const_iterator LogFields<V>::end() const noexcept {
    return empty() ? begin() : begin() + size();
}

template <class V>
typename LogFields<V>::const_iterator LogFields<V>::find(const String& key) const {
    if (!storage_) return end();
    auto pos = storage_->lower(key);
    return pos != storage_->fields.end() && pos->first == key ? &*pos : end();
}

template <class V>
const V& LogFields<V>::at(const String& key) const {
    auto pos = find(key);
    if (pos == end()) throw std::out_of_range("Unknown log field");
    return pos->second;
}

template <class V>
V& LogFields<V>::operator[](const String& key) {
    if (!storage_) storage_ = new Storage;
    auto pos = storage_->lower(key);
    if (pos == storage_->fields.end() || pos->first != key)
        pos = storage_->fields.emplace(pos, key, V{});
    return pos->second;
}

template class LogFields<int>;
template class LogFields<String>;

static zeroerr::String       DefaultLogCallback(const LogMessage& msg, bool colorful);
static LogCustomCallback log_custom_callback = DefaultLogCallback;
void setLogCustomCallback(LogCustomCallback callback) { log_custom_callback = callback; }


LogInfo::LogInfo(const char* filename, const char* function, const char* message,
                 const char* category, unsigned line, unsigned size, LogSeverity severity)
    : filename(filename),
      function(function),
      message(message),
      category(category),
      line(line),
      size(size),
      severity(severity),
      names() {
    const char* literal = message;
    bool simple = true;
    for (const char* p = message; *p; p++)
        if (*p == '{') {
            const char* q = p + 1;
            while (*q && *q != '}') {
                if (*q == '{') simple = false;
                ++q;
            }
            if (*q == '}') {
                zeroerr::String N(p + 1, (size_t)(q - p - 1));
                names[N] = static_cast<int>(names.size());
                literals.push_back({literal, static_cast<std::size_t>(p - literal)});
                literal = q + 1;
                p = q;
            } else simple = false;
        } else if (*p == '}') simple = false;
    if (simple)
        literals.push_back({literal, std::strlen(literal)});
    else
        literals.clear();
}

void detail::appendLogIntegers(String& out, const LogInfo& info, const LogInteger* values) {
    for (std::size_t i = 0; i + 1 < info.literals.size(); ++i) {
        const auto& span = info.literals[i];
        out.append(span.data, span.size);
        char digits[32];
        char* end = digits + sizeof(digits);
        char* pos = end;
        auto value = values[i].magnitude;
        do {
            *--pos = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value);
        if (values[i].negative) *--pos = '-';
        out.append(pos, static_cast<std::size_t>(end - pos));
    }
    out.append(info.literals.back().data, info.literals.back().size);
}


constexpr size_t LogStreamMaxSize = 64 * 1024 - 16;

#ifdef ZEROERR_NO_THREAD_SAFE
template <class T> using LogAtomic = T;
#else
template <class T> using LogAtomic = std::atomic<T>;
#endif

struct DataBlock {
    // Only the owner mutates a block. Publication and recycling are protected
    // by the stream or lane lock and the queue handoff, not by this counter.
    size_t size;
    DataBlock* next = nullptr;
    alignas(std::max_align_t) char data[LogStreamMaxSize];

    DataBlock() : size(0) {}

    ~DataBlock() { clear(); }
    void clear() {
        size_t offset = 0;
        while (offset < size) {
            auto* message = reinterpret_cast<LogMessage*>(data + offset);
            offset += message->info->size;
            message->~LogMessage();
        }
        size = 0;
    }

    LogMessage* begin() { return (LogMessage*)data; }
    LogMessage* end() { return (LogMessage*)&data[size]; }
};

// Keep the tail atomic for readers. Producers
// hold the stream mutex across allocation, placement construction and commit.
struct LogStream::State {
#ifndef ZEROERR_NO_THREAD_SAFE
    detail::Mutex mutex;
    detail::Mutex output;
#endif
    DataBlock* first = new DataBlock();
    LogAtomic<DataBlock*> last{first};
};

#ifndef ZEROERR_NO_THREAD_SAFE
detail::Mutex& LogStream::stream_mutex() { return state->mutex; }
#endif

#ifndef ZEROERR_NO_THREAD_SAFE
// A bounded set of producer buffers. Threads keep only a lane index, never
// a pointer into a stream that may have been destroyed. Each lane can have
// one block in flight while producers fill its other block.
struct LogStream::AsyncWriter {
    static constexpr unsigned laneCount = 8;
    struct Lane {
        std::mutex producer;
        std::condition_variable recycled;
        DataBlock blocks[2];
        DataBlock* active = &blocks[0];
        DataBlock* spare = &blocks[1];
        DataBlock* pending = nullptr;
    };

    Lane lanes[laneCount];
    Lane* queue[laneCount];
    unsigned head = 0, queued = 0, outstanding = 0;
    std::mutex control;
    std::condition_variable ready, drained;
    bool stopping = false;
    std::exception_ptr failure;
    LogStream& owner;
    std::thread worker;

    explicit AsyncWriter(LogStream& stream) : owner(stream), worker([this] { run(); }) {}

    ~AsyncWriter() {
        {
            std::lock_guard<std::mutex> guard(control);
            stopping = true;
        }
        ready.notify_one();
        worker.join();
    }

    // Caller holds lane.producer. Backpressure bounds memory even for slow sinks.
    void submit(Lane& lane) {
        if (!lane.active->size) return;
        std::unique_lock<std::mutex> lock(control);
        lane.recycled.wait(lock, [&] { return lane.spare != nullptr; });
        lane.pending = lane.active;
        lane.active = lane.spare;
        lane.spare = nullptr;
        queue[(head + queued) % laneCount] = &lane;
        ++queued;
        ++outstanding;
        // A nonempty queue already has a wakeup or an active consumer.
        if (queued == 1) ready.notify_one();
    }

    void drain() {
        std::unique_lock<std::mutex> guards[laneCount];
        for (unsigned i = 0; i < laneCount; ++i) {
            guards[i] = std::unique_lock<std::mutex>(lanes[i].producer);
            submit(lanes[i]);
        }
        std::unique_lock<std::mutex> lock(control);
        drained.wait(lock, [&] { return outstanding == 0; });
        if (failure) {
            auto error = failure;
            failure = nullptr;
            std::rethrow_exception(error);
        }
    }

    void run() {
        std::unique_lock<std::mutex> lock(control);
        for (;;) {
            ready.wait(lock, [&] { return stopping || queued; });
            if (!queued) return;
            Lane& lane = *queue[head];
            head = (head + 1) % laneCount;
            --queued;
            lock.unlock();
            std::exception_ptr error;
            try {
                ZEROERR_LOCK(owner.state->output);
                owner.logger->flush(lane.pending);
            } catch (...) {
                error = std::current_exception();
            }
            lane.pending->clear();
            lock.lock();
            if (error && !failure) failure = error;
            lane.spare = lane.pending;
            lane.pending = nullptr;
            // At most one producer holds lane.producer while waiting.
            lane.recycled.notify_one();
            if (--outstanding == 0) drained.notify_one();
        }
    }
};

void LogStream::writeAsync(LogMessage& message, unsigned size, MoveMessage move) {
    if (size > LogStreamMaxSize) throw std::runtime_error("LogStream::push: size > LogStreamMaxSize");
    static std::atomic<unsigned> next{0};
    static thread_local const unsigned index = next.fetch_add(1, std::memory_order_relaxed) % AsyncWriter::laneCount;
    auto& lane = async->lanes[index];
    std::lock_guard<std::mutex> guard(lane.producer);
    if (lane.active->size + size > LogStreamMaxSize) async->submit(lane);
    auto* block = lane.active;
    move(block->data + block->size, message);
    block->size += size;
}

void LogStream::configureAsync(LogMode mode, FlushMode flushing) {
    const bool enable = mode == ASYNC && flushing == FLUSH_WHEN_FULL;
    if (enable == (async != nullptr)) return;
    flush();
    if (enable) {
        async = new AsyncWriter(*this);
    } else {
        delete async;
        async = nullptr;
    }
}
#endif

void LogStream::setLogMode(LogMode mode) {
#ifndef ZEROERR_NO_THREAD_SAFE
    configureAsync(mode, flush_mode);
#endif
    log_mode = mode;
}

void LogStream::setFlushMode(FlushMode mode) {
#ifndef ZEROERR_NO_THREAD_SAFE
    configureAsync(log_mode, mode);
#endif
    flush_mode = mode;
}

LogStream::LogStream() : state(new State) {
    setStderrLogger();
}

LogStream::~LogStream() {
#ifndef ZEROERR_NO_THREAD_SAFE
    if (async) {
        try { async->drain(); } catch (...) { /* Explicit flush reports callback errors. */ }
        delete async;
    }
    delete spare;
#endif
    while (state->first) {
        DataBlock* next = state->first->next;
        logger->flush(state->first);
        delete state->first;
        state->first = next;
    }
    delete logger;
    delete state;
}

void* LogStream::alloc_block(unsigned size) {
    if (size > LogStreamMaxSize) {
        throw std::runtime_error("LogStream::push: size > LogStreamMaxSize");
    }
    DataBlock* last = state->last;
    while (last->size + size > LogStreamMaxSize) {
        if (flush_mode == FLUSH_WHEN_FULL) {
#ifndef ZEROERR_NO_THREAD_SAFE
            if (state->first == last) {
                // Acquire in publication order. Release output before reacquiring
                // the producer lock, since the next rotation may already be waiting.
                std::unique_lock<detail::Mutex> writer(state->output);
                state->first = state->last = spare ? spare : new DataBlock();
                spare = last;
                state->mutex.unlock();
                try {
                    logger->flush(last);
                } catch (...) {
                    last->clear();
                    writer.unlock();
                    state->mutex.lock();
                    throw;
                }
                last->clear();
                writer.unlock();
                state->mutex.lock();
                last = state->last.load();
                continue;
            }
#endif
            logger->flush(last);
            last->clear();
        } else {
            last->next = new DataBlock();
            last = last->next;
            state->last = last;
        }
    }
    void* p = last->data + last->size;
    return p;
}

void LogStream::commit_block(unsigned size) {
    DataBlock* block = state->last;
    block->size += size;
}

LogIterator LogStream::current(zeroerr::String message, zeroerr::String function_name, int line) {
    LogIterator iter(*this, message, function_name, line);
    DataBlock* last = state->last;
    iter.p           = last;
    iter.q           = reinterpret_cast<LogMessage*>(&(last->data[last->size]));
    return iter;
}

void LogStream::flush() {
    ZEROERR_LOCK(stream_mutex());
    flush_unlocked();
}

void LogStream::flush_unlocked() {
#ifndef ZEROERR_NO_THREAD_SAFE
    if (async) async->drain();
    std::unique_lock<detail::Mutex> writer(state->output, std::defer_lock);
    if (flush_mode == FLUSH_WHEN_FULL) writer.lock();
#endif
    DataBlock* last = state->last;
    for (DataBlock* p = state->first; p != last;) {
        DataBlock* next = p->next;
        logger->flush(p);
        delete p;
        p = next;
    }
    logger->flush(last);
    last->clear();
    state->first = last;
}

static LogMessage* moveBytes(LogMessage* p, unsigned size) {
    char* src = (char*)p;
    char* dst = src + size;
    return (LogMessage*)dst;
}

void* LogStream::getRawLog(zeroerr::String func, unsigned line, zeroerr::String name) {
    for (DataBlock* p = state->first; p; p = p->next)
        for (auto q = p->begin(); q < p->end(); q = moveBytes(q, q->info->size))
            if (line == q->info->line && func == q->info->function) return q->getRawLog(name);
    return nullptr;
}

static bool startWith(const zeroerr::String& str, const zeroerr::String& prefix) {
    return str.rfind(prefix, 0) == 0;
}

void* LogStream::getRawLog(zeroerr::String func, zeroerr::String msg, zeroerr::String name) {
    for (DataBlock* p = state->first; p; p = p->next)
        for (auto q = p->begin(); q < p->end(); q = moveBytes(q, q->info->size))
            if (startWith(q->info->message, msg) && func == q->info->function)
                return q->getRawLog(name);
    return nullptr;
}

LogIterator::LogIterator(LogStream& stream, zeroerr::String message, zeroerr::String function_name,
                         int line)
    : p(stream.state ? stream.state->first : nullptr),
      q(nullptr),
      function_name_filter(function_name),
      message_filter(message),
      line_filter(line) {
    if (p) q = p->begin();
    // Empty streams still own a spare block. Treat "no current message" as end
    // so reporters can iterate logs from tests that never wrote any.
    while (p && (q >= p->end() || !check_filter())) next();
    if (!p) q = nullptr;
}

void LogIterator::check_at_safe_pos() {
    if (static_cast<size_t>((char*)q - p->data) >= p->size) {
        p = p->next;
        q = reinterpret_cast<LogMessage*>(p->data);
    }
}

void LogIterator::next() {
    if (q < p->end()) {
        q = moveBytes(q, q->info->size);
        if (q >= p->end()) next();
    } else {
        p = p->next;
        if (p)
            q = p->begin();
        else
            q = nullptr;
    }
}

LogIterator& LogIterator::operator++() {
    do {
        next();
    } while (p && !check_filter());
    return *this;
}

bool LogIterator::check_filter() {
    if (!q) return false;
    if (!message_filter.empty() && startWith(q->info->message, message_filter)) return false;
    if (!function_name_filter.empty() && q->info->function != function_name_filter) return false;
    if (line_filter != -1 && static_cast<int>(q->info->line) != line_filter) return false;
    return true;
}

static FILE* openLogFile(const zeroerr::String& name) {
#ifdef _MSC_VER
    FILE* file = nullptr;
    fopen_s(&file, name.c_str(), "w");
    return file;
#else
    return std::fopen(name.c_str(), "w");
#endif
}

static std::tm logLocalTime(std::time_t time) {
    std::tm result{};
#ifdef _MSC_VER
    localtime_s(&result, &time);
#elif defined(__unix__) || defined(__APPLE__)
    localtime_r(&time, &result);
#else
    if (const std::tm* value = std::localtime(&time)) result = *value;
#endif
    return result;
}

static void writeLogPrefix(std::ostream& ss, const LogMessage& msg, bool colorful);

class FileLogger : public Logger {
public:
    explicit FileLogger(const String& name, bool bodyOnly = false)
        : file(openLogFile(name)), messageOnly(bodyOnly) {}
    ~FileLogger() {
        if (file) fclose(file);
    }
    void flush(DataBlock* msg) override {
        if (file) {
            batch.clear();
            for (auto p = msg->begin(); p < msg->end(); p = moveBytes(p, p->info->size)) {
                if (!messageOnly && log_custom_callback != DefaultLogCallback) {
                    batch += log_custom_callback(*p, false);
                    continue;
                }
                if (!messageOnly) {
                    const auto second = p->time.nanoseconds / 1000000000;
                    if (prefixSite != p->info || prefixSecond != second) {
                        std::ostringstream ss;
                        writeLogPrefix(ss, *p, false);
                        prefix = ss.str();
                        prefixSite = p->info;
                        prefixSecond = second;
                    }
                    batch += prefix;
                }
                p->appendTo(batch);
                batch += '\n';
            }
            fwrite(batch.c_str(), batch.size(), 1, file);
            fflush(file);
        }
    }

protected:
    FILE* file;
    const bool messageOnly;
    String batch;
    String prefix;
    const LogInfo* prefixSite = nullptr;
    std::int64_t prefixSecond = 0;
};


#ifdef _WIN32
static char split = '\\';
#else
static char split = '/';
#endif

static void make_dir(zeroerr::String path) {
    size_t pos = 0;
    do {
        pos             = path.find_first_of(split, pos + 1);
        zeroerr::String sub = path.substr(0, pos);
#ifdef _WIN32
        CreateDirectory(sub.c_str(), NULL);
#else
        struct stat st;
        if (stat(sub.c_str(), &st) == -1) {
            mkdir(sub.c_str(), 0755);
        }
#endif
    } while (pos != zeroerr::String::npos);
}

struct FileCache {
    std::map<zeroerr::String, FILE*> files;
    ~FileCache() {
        for (auto& p : files) {
            fclose(p.second);
        }
    }

    FILE* get(const zeroerr::String& name) {
        auto it = files.find(name);
        if (it != files.end()) return it->second;
        auto        p    = name.find_last_of(split);
        zeroerr::String path = name.substr(0, p);
        make_dir(path.c_str());

        FILE* file = openLogFile(name);
        if (file) {
            files[name] = file;
            return file;
        }
        return nullptr;
    }
};


class DirectoryLogger : public Logger {
public:
    DirectoryLogger(zeroerr::String path, LogStream::DirMode dir_mode[3]) : dirpath(path) {
        make_dir(path.c_str());
        for (int i = 0; i < 3; i++) {
            this->dir_mode[i] = dir_mode[i];
        }
    }
    ~DirectoryLogger() {}

    void flush(DataBlock* msg) override {
        FileCache cache;
        for (auto p = msg->begin(); p < msg->end(); p = moveBytes(p, p->info->size)) {
            auto ss = log_custom_callback(*p, false);

            std::stringstream path;
            path << dirpath;
            if (dirpath.back() != split) path << split;

            int last = 0;
            for (int i = 0; i < 3; i++) {
                if (last != 0 && dir_mode[i] != 0) path << split;
                switch (dir_mode[i]) {
                    case LogStream::DAILY_FILE: {
                        std::time_t t  = static_cast<std::time_t>(p->time.nanoseconds / 1000000000);
                        std::tm     tm = logLocalTime(t);
                        path << std::put_time(&tm, "%Y-%m-%d");
                        break;
                    }
                    case LogStream::SPLIT_BY_SEVERITY: {
                        path << to_string(p->info->severity);
                        break;
                    }
                    case LogStream::SPLIT_BY_CATEGORY: {
                        path << to_category(p->info->category);
                        break;
                    }
                    default: continue;
                }
                last = 1;
            }
            std::cerr << path.str() << std::endl;

            FILE* file = cache.get(path.str());
            fwrite(ss.c_str(), ss.size(), 1, file);
        }
    }

protected:
    zeroerr::String to_string(LogSeverity severity) {
        switch (severity) {
            case INFO_l:  return "INFO";
            case LOG_l:   return "LOG";
            case WARN_l:  return "WARN";
            case ERROR_l: return "ERROR";
            case FATAL_l: return "FATAL";
        }
        return "";
    }

    zeroerr::String to_category(const char* category) {
        zeroerr::String cat = category;
        for (auto& c : cat) {
            if (c == '/') c = split;
        }
        return cat;
    }

    LogStream::DirMode dir_mode[3];
    zeroerr::String        dirpath;
};

class OStreamLogger : public Logger {
public:
    OStreamLogger(std::ostream& os) : os(os) {}

    void flush(DataBlock* msg) override {
        for (auto p = msg->begin(); p < msg->end(); p = moveBytes(p, p->info->size)) {
            os << log_custom_callback(*p, true);
        }
        os.flush();
    }

protected:
    std::ostream& os;
};


LogStream& LogStream::getDefault() {
    static LogStream stream;
    return stream;
}

void LogStream::setFileLogger(zeroerr::String name, DirMode mode1, DirMode mode2, DirMode mode3) {
#ifndef ZEROERR_NO_THREAD_SAFE
    if (async) async->drain();
#endif
    if (logger) delete logger;

    if (mode1 == 0 || mode2 == 0 || mode3 == 0)
        logger = new FileLogger(name);
    else {
        LogStream::DirMode dir_mode_group[3] = {mode1, mode2, mode3};

        logger = new DirectoryLogger(name, dir_mode_group);
    }
}

void LogStream::setMessageOnlyFileLogger(const String& name) {
#ifndef ZEROERR_NO_THREAD_SAFE
    if (async) async->drain();
#endif
    auto* replacement = new FileLogger(name, true);
    delete logger;
    logger = replacement;
}

void LogStream::setStdoutLogger() {
#ifndef ZEROERR_NO_THREAD_SAFE
    if (async) async->drain();
#endif
    if (logger) delete logger;
    logger = new OStreamLogger(std::cout);
}

void LogStream::setStderrLogger() {
#ifndef ZEROERR_NO_THREAD_SAFE
    if (async) async->drain();
#endif
    if (logger) delete logger;
    logger = new OStreamLogger(std::cerr);
}


static LogSeverity LogLevel;

static std::unordered_set<zeroerr::String> LogCategory;
static std::vector<zeroerr::String>        AllLogCategory;


void setLogLevel(LogSeverity level) { LogLevel = level; }

void setLogCategory(const char* categories) {
    LogCategory.clear();
    zeroerr::String str = categories;
    zeroerr::String cat;
    for (auto c : str) {
        if (c == ',') {
            LogCategory.insert(cat);
            cat.clear();
        } else {
            cat.push_back(c);
        }
    }
    if (!cat.empty()) {
        LogCategory.insert(cat);
    }
}

static LogStream::FlushMode saved_flush_mode = LogStream::FlushMode::FLUSH_AT_ONCE;

void suspendLog() {
    saved_flush_mode = LogStream::getDefault().getFlushMode();
    LogStream::getDefault().setFlushMode(LogStream::FLUSH_MANUALLY);
}

void resumeLog() {
    LogStream::getDefault().setFlushMode(saved_flush_mode);
    LogStream::getDefault().flush();
}

#define zeroerr_color(x) (colorful ? x : "")
static void writeLogPrefix(std::ostream& ss, const LogMessage& msg, bool colorful) {
    std::time_t       t  = static_cast<std::time_t>(msg.time.nanoseconds / 1000000000);
    std::tm           tm = logLocalTime(t);

    ss << zeroerr_color(Dim) << '[' << zeroerr_color(Reset);
    switch (msg.info->severity) {
        case INFO_l:  ss << "INFO "; break;
        case LOG_l:   ss << zeroerr_color(FgGreen) << "LOG  " << zeroerr_color(Reset); break;
        case WARN_l:  ss << zeroerr_color(FgYellow) << "WARN " << zeroerr_color(Reset); break;
        case ERROR_l: ss << zeroerr_color(FgRed) << "ERROR" << zeroerr_color(Reset); break;
        case FATAL_l: ss << zeroerr_color(FgMagenta) << "FATAL" << zeroerr_color(Reset); break;
    }
    ss << " " << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");

    zeroerr::String fileName(msg.info->filename);

    auto p = fileName.find_last_of('/');
    if (p != zeroerr::String::npos) fileName = fileName.substr(p + 1);
    auto q = fileName.find_last_of('\\');
    if (q != zeroerr::String::npos) fileName = fileName.substr(q + 1);

    ss << " " << fileName << ":" << msg.info->line;
    ss << zeroerr_color(Dim) << ']' << zeroerr_color(Reset) << "  ";
}
static zeroerr::String DefaultLogCallback(const LogMessage& msg, bool colorful) {
    std::ostringstream ss;
    writeLogPrefix(ss, msg, colorful);
    ss << msg.str() << std::endl;
    return ss.str();
}
#undef zeroerr_color

}  // namespace zeroerr

namespace zeroerr {
LogMessage::LogMessage() {
    time.nanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
}
