#include "measure.h"
#include <quill/Backend.h>
#include <quill/Frontend.h>
#include <quill/LogMacros.h>
#include <quill/Logger.h>
#include <quill/sinks/FileSink.h>

void bench::quillLog(int threads, int count) {
    quill::Backend::start();
    auto sink = quill::Frontend::create_or_get_sink<quill::FileSink>(path);
    auto* logger = quill::Frontend::create_or_get_logger(
        "bench", sink, quill::PatternFormatterOptions{"%(message)"});
    measure(threads, count, [&](int id) {
        LOG_INFO(logger, "request={} status={} bytes={}", id, 200, 1024 + id % 1024);
    }, [&] { logger->flush_log(); });
    quill::Backend::stop();
}
