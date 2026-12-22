#include <array>
#include "measure.h"
#include <NanoLogCpp17.h>
#include <Log.h>
#include <cstdio>
#include <string>

// Legacy preprocessor dictionary count referenced by the C++17 encoder diagnostic.
namespace GeneratedFunctions { std::size_t numLogIds = 0; }

int main(int argc, char** argv) {
    if (argc != 3) return 1;
    int threads = std::stoi(argv[1]);
    int count = std::stoi(argv[2]);
    if (threads < 1 || threads > 256 || count < threads || count > 1000000000) return 1;
    NanoLog::setLogFile("records.bin");
    bench::measure(threads, count, [](int id) {
        NANO_LOG(NOTICE, "request=%d status=%d bytes=%d", id, 200, 1024 + id % 1024);
    }, [] { NanoLog::sync(); });

    // Decode after timing, retaining the native prefix for the verifier.
    NanoLogInternal::Log::Decoder decoder;
    if (!decoder.open("records.bin")) return 2;
    auto* output = std::fopen(bench::path, "wb");
    if (!output) return 3;
    NanoLogInternal::Log::LogMessage message;
    while (decoder.getNextLogStatement(message, output)) {}
    return std::fclose(output) != 0;
}
