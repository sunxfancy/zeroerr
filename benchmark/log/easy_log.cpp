#include "measure.h"
#include <easylogging++.h>

INITIALIZE_EASYLOGGINGPP

void bench::easyLog(int threads, int count, bool buffered) {
    using Config = el::ConfigurationType;
    el::Configurations config;
    config.setToDefault();
    config.setGlobally(Config::Filename, path);
    config.setGlobally(Config::ToFile, "true");
    config.setGlobally(Config::ToStandardOutput, "false");
    config.setGlobally(Config::Format, "%msg");
    // The default threshold of zero also triggers a flush on every record.
    config.setGlobally(Config::LogFlushThreshold, buffered ? "2147483647" : "1");
    el::Loggers::reconfigureLogger("default", config);
    measure(threads, count, [](int id) {
        LOG(INFO) << "request=" << id << " status=" << 200 << " bytes=" << 1024 + id % 1024;
    }, [] { el::Loggers::flushAll(); });
}
