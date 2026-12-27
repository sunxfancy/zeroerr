#include "measure.h"
#include <boost/log/core.hpp>
#include <boost/log/sinks/sync_frontend.hpp>
#include <boost/log/sinks/text_ostream_backend.hpp>
#include <boost/log/sources/logger.hpp>
#include <boost/log/sources/record_ostream.hpp>
#include <boost/make_shared.hpp>
#include <fstream>

void bench::boostLog(int threads, int count, bool buffered) {
    namespace sinks = boost::log::sinks;
    auto sink = boost::make_shared<sinks::synchronous_sink<sinks::text_ostream_backend>>();
    sink->locked_backend()->add_stream(boost::make_shared<std::ofstream>(path));
    sink->locked_backend()->auto_flush(!buffered);
    boost::log::core::get()->add_sink(sink);
    boost::log::sources::logger_mt logger;
    measure(threads, count, [&](int id) {
        BOOST_LOG(logger) << "request=" << id << " status=" << 200 << " bytes=" << 1024 + id % 1024;
    }, [&] { sink->flush(); });
    boost::log::core::get()->remove_sink(sink);
}
