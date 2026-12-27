#include "measure.h"
#include <fmtlog.h>

void bench::fmtLog(int threads, int count) {
    fmtlog::setHeaderPattern("");
    fmtlog::setLogFile(path, true);
    fmtlog::startPollingThread(0);
    bool warmup = true;
    measure(threads, count, [](int id) {
        logi("request={} status={} bytes={}", id, 200, 1024 + id % 1024);
    }, [&] {
        fmtlog::stopPollingThread();
        fmtlog::poll(true);
        if (warmup) fmtlog::startPollingThread(0);
        warmup = false;
    });
}
