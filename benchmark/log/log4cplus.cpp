#include "measure.h"
#include <log4cplus/fileappender.h>
#include <log4cplus/initializer.h>
#include <log4cplus/layout.h>
#include <log4cplus/loggingmacros.h>

namespace {
class BenchmarkAppender : public log4cplus::FileAppender {
public:
    using FileAppender::FileAppender;
    // Called only when all producers are idle.
    void flush() { out.flush(); }
};
}

void bench::log4cplusLog(int threads, int count, bool buffered) {
    log4cplus::Initializer init;
    auto logger = log4cplus::Logger::getRoot();
    log4cplus::helpers::SharedObjectPtr<BenchmarkAppender> sink(
        new BenchmarkAppender(path, std::ios::trunc, !buffered));
    sink->setLayout(std::make_unique<log4cplus::PatternLayout>("%m%n"));
    logger.addAppender(log4cplus::SharedAppenderPtr(sink.get()));
    measure(threads, count, [&](int id) {
        LOG4CPLUS_INFO(logger, "request=" << id << " status=" << 200 << " bytes=" << 1024 + id % 1024);
    }, [&] { sink->flush(); });
}
