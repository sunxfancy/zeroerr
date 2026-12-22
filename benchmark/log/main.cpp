#include "zeroerr/log.h"
#include <spdlog/logger.h>
#include <spdlog/sinks/basic_file_sink.h>
#define PLOG_OMIT_LOG_DEFINES
#include <plog/Appenders/RollingFileAppender.h>
#include <plog/Formatters/MessageOnlyFormatter.h>
#include <plog/Init.h>
#include <plog/Log.h>

#include "measure.h"
#include <filesystem>
#include <string>

using bench::measure;
using bench::path;

int main(int argc, char** argv) {
    if (argc != 4 || std::filesystem::exists(path)) {
        std::cerr << "Run via run.py in a fresh working directory.\n";
        return 1;
    }
    const std::string name = argv[1];
    const int threads = std::stoi(argv[2]);
    const int count = std::stoi(argv[3]);
    if (threads < 1 || threads > 256 || count < threads || count > 1000000000) return 1;

    if (name == "zeroerr" || name == "zeroerr-buffered" || name == "zeroerr-async") {
        zeroerr::LogStream stream;
        stream.setMessageOnlyFileLogger(path);
        if (name == "zeroerr") stream.setFlushAtOnce();
        else stream.setFlushWhenFull();
        if (name == "zeroerr-async") stream.setAsyncLog();
        measure(threads, count, [&](int id) {
            ZEROERR_LOG("request={} status={} bytes={}", stream, id, 200, 1024 + id % 1024);
        }, [&] { stream.flush(); });
    } else if (name == "spdlog" || name == "spdlog-buffered") {
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path, true);
        spdlog::logger logger("bench", sink);
        logger.set_pattern("%v");
        if (name == "spdlog") logger.flush_on(spdlog::level::info);
        measure(threads, count, [&](int id) {
            logger.info("request={} status={} bytes={}", id, 200, 1024 + id % 1024);
        }, [&] { logger.flush(); });
    } else if (name == "glog" || name == "glog-buffered") {
        bench::googleLog(threads, count, name == "glog-buffered");
    } else if (name == "easylogging++" || name == "easylogging++-buffered") {
        bench::easyLog(threads, count, name == "easylogging++-buffered");
#ifdef LOG_BENCHMARK_EXTENDED
    } else if (name == "boost" || name == "boost-buffered") {
        bench::boostLog(threads, count, name == "boost-buffered");
    } else if (name == "log4cplus" || name == "log4cplus-buffered") {
        bench::log4cplusLog(threads, count, name == "log4cplus-buffered");
    } else if (name == "quill") {
        bench::quillLog(threads, count);
    } else if (name == "fmtlog") {
        bench::fmtLog(threads, count);
#endif
    } else if (name == "plog") {
        plog::RollingFileAppender<plog::MessageOnlyFormatter> appender(path);
        plog::init(plog::info, &appender);
        // RollingFileAppender calls write directly for each record.
        measure(threads, count, [](int id) {
            PLOG_INFO << "request=" << id << " status=" << 200 << " bytes=" << 1024 + id % 1024;
        }, [] {});
    } else {
        return 1;
    }
}
