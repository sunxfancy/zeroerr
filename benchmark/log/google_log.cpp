#include "measure.h"
#include <glog/logging.h>

void bench::googleLog(int threads, int count, bool buffered) {
    FLAGS_log_prefix = false;
    FLAGS_log_file_header = false;
    FLAGS_timestamp_in_logfile_name = false;
    FLAGS_logbuflevel = buffered ? 0 : -1;
    google::InitGoogleLogging("log_benchmark");
    google::SetLogSymlink(google::GLOG_INFO, "");
    google::SetLogDestination(google::GLOG_INFO, path);
    measure(threads, count, [](int id) {
        LOG(INFO) << "request=" << id << " status=" << 200 << " bytes=" << 1024 + id % 1024;
    }, [] { google::FlushLogFiles(google::GLOG_INFO); });
    google::ShutdownGoogleLogging();
}
