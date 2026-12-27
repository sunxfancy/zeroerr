#include "zeroerr/log.h"
#include <atomic>
#include <chrono>
#include <climits>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

static zeroerr::String messageOnly(const zeroerr::LogMessage& message, bool) {
    return message.str() + "\n";
}

int main(int argc, char**) {
    // MSVC fopen_s opens files exclusively. Close each writer before reading.
    // The cached default prefix must follow the logging site and severity.
    {
        zeroerr::LogStream stream;
        stream.setFileLogger("log-prefix.txt");
        stream.setFlushWhenFull();
        for (int i = 0; i < 2; ++i) ZEROERR_LOG("body={}", stream, i);
        ZEROERR_WARN("other={}", stream, 42);
        stream.flush();
    }
    {
        std::ifstream input("log-prefix.txt");
        std::string line;
        for (int i = 0; i < 3; ++i) {
            if (!std::getline(input, line)) return 16;
            if (line.find(i < 2 ? "[LOG   " : "[WARN  ") != 0 ||
                line.find("log_concurrency.cpp:") == std::string::npos ||
                line.find(i < 2 ? "]  body=" + std::to_string(i) : "]  other=42") == std::string::npos)
                return 17;
        }
        if (std::getline(input, line)) return 18;
    }
    std::remove("log-prefix.txt");
    zeroerr::setLogCustomCallback(messageOnly);
    const int count = argc > 1 ? 20000 : 1000;
    for (int threads : {1, 2, 4, 8}) {
        for (auto mode : {zeroerr::LogStream::FLUSH_AT_ONCE,
                          zeroerr::LogStream::FLUSH_WHEN_FULL,
                          zeroerr::LogStream::FLUSH_MANUALLY}) {
            const std::string path = "log-concurrency.txt";
            const auto start = std::chrono::steady_clock::now();
            {
                zeroerr::LogStream stream;
                stream.setFileLogger(path.c_str());
                stream.setFlushMode(mode);
                std::atomic<bool> done{false};
                std::thread flusher;
                if (argc == 1) flusher = std::thread([&] {
                    while (!done.load()) {
                        stream.flush();
                        std::this_thread::yield();
                    }
                });
                std::vector<std::thread> workers;
                for (int t = 0; t < threads; ++t) workers.emplace_back([&, t] {
                    for (int i = 0; i < count; ++i) {
                        ZEROERR_LOG("{id}", stream, t * count + i);
                    }
                });
                for (auto& worker : workers) worker.join();
                done = true;
                if (flusher.joinable()) flusher.join();
                stream.flush();
                // Force several block transitions without a concurrent flusher.
                if (argc == 1) {
                    for (int i = 0; i < count; ++i)
                        ZEROERR_LOG("{id}", stream, threads * count + i);
                }
            }
            auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            std::ifstream input(path);
            std::vector<bool> seen((threads + (argc == 1 ? 1 : 0)) * count);
            int id, total = 0;
            while (input >> id) {
                if (id < 0 || id >= static_cast<int>(seen.size()) || seen[id]) return 1;
                seen[id] = true;
                ++total;
            }
            if (total != static_cast<int>(seen.size())) return 2;
            std::cout << threads << " threads, mode=" << mode << ": "
                      << total / elapsed << " records/s\n";
            input.close();
            std::remove(path.c_str());
        }
    }
    // Heap-owning arguments must be destroyed when blocks are recycled.
    {
        zeroerr::LogStream stream;
        stream.setFileLogger("log-owned.txt");
        stream.setFlushWhenFull();
        for (int i = 0; i < 3000; ++i) {
            ZEROERR_LOG("{text}", stream, zeroerr::String(256, 'x'));
        }
        stream.flush();
    }
    std::ifstream owned("log-owned.txt");
    std::string line;
    int lines = 0;
    while (std::getline(owned, line)) {
        if (line != std::string(256, 'x')) return 3;
        ++lines;
    }
    owned.close();
    std::remove("log-owned.txt");
    if (lines != 3000) return 4;


    // More producers than lanes, multiple rotations, and concurrent barriers.
    for (bool async : {false, true}) {
        const int producers = 12;
        const int records = 6500;
        {
            zeroerr::LogStream stream;
            stream.setMessageOnlyFileLogger("log-order.txt");
            stream.setFlushWhenFull();
            if (async) stream.setAsyncLog();
            std::atomic<bool> done{false};
            std::thread flusher([&] {
                while (!done.load()) {
                    stream.flush();
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
            });
            std::vector<std::thread> workers;
            for (int t = 0; t < producers; ++t) {
                workers.emplace_back([&, t] {
                    for (int i = 0; i < records; ++i)
                        ZEROERR_LOG("{thread} {seq}", stream, t, i);
                });
            }
            for (auto& worker : workers) worker.join();
            done = true;
            flusher.join();
            stream.flush();
        }
        {
            std::ifstream input("log-order.txt");
            std::vector<int> next(producers);
            int t, seq;
            while (input >> t >> seq) {
                if (t < 0 || t >= producers || seq != next[t]++) return 5;
            }
            for (auto n : next) if (n != records) return 6;
        }
        std::remove("log-order.txt");
    }

    {
        zeroerr::LogStream stream;
        stream.setMessageOnlyFileLogger("log-values.txt");
        stream.setAsyncLog();
        stream.setFlushWhenFull();
        ZEROERR_LOG("min={x},max={},zero={}", stream, LLONG_MIN, ULLONG_MAX, 0);
        ZEROERR_LOG("{}{}!", stream, -12, 34u);
        ZEROERR_LOG("{} {} {}", stream, true, 'a', zeroerr::String("owned"));
        stream.setSyncLog();
        ZEROERR_LOG("{x}", stream, -1);
        stream.setAsyncLog();
        ZEROERR_LOG("{text}", stream, zeroerr::String(100, 'z'));
        // Destructor drains the last partial block.
    }
    std::ifstream values("log-values.txt");
    if (!std::getline(values, line) || line != "min=-9223372036854775808,max=18446744073709551615,zero=0") return 7;
    if (!std::getline(values, line) || line != "-1234!") return 8;
    if (!std::getline(values, line) || line != "true 'a' owned") return 9;
    if (!std::getline(values, line) || line != "-1") return 10;
    if (!std::getline(values, line) || line != std::string(100, 'z')) return 11;
    if (std::getline(values, line)) return 12;
    values.close();
    std::remove("log-values.txt");

    // Exceptions cannot escape the background thread. Report them to the
    // caller of flush and leave the writer usable for subsequent records.
    static const auto caller = std::this_thread::get_id();
    zeroerr::setLogCustomCallback([](const zeroerr::LogMessage& message, bool) {
        if (std::this_thread::get_id() == caller) return zeroerr::String("wrong thread");
        if (message.str() == "fail") throw std::runtime_error("callback failed");
        return messageOnly(message, false);
    });
    {
        zeroerr::LogStream stream;
        stream.setFileLogger("log-error.txt");
        stream.setFlushWhenFull();
        stream.setAsyncLog();
        ZEROERR_LOG("fail", stream);
        try {
            stream.flush();
            return 13;
        } catch (const std::runtime_error& e) {
            if (std::string(e.what()) != "callback failed") return 14;
        }
        const bool flag = true;
        ZEROERR_LOG("{}", stream, flag);
        stream.flush();
    }
    {
        // Body-only output bypasses the deliberately throwing global callback.
        zeroerr::LogStream stream;
        stream.setMessageOnlyFileLogger("log-direct.txt");
        stream.setFlushWhenFull();
        stream.setAsyncLog();
        ZEROERR_LOG("fail", stream);
        ZEROERR_LOG("{}", stream, zeroerr::String(1024, 'x'));
        stream.flush();
    }
    {
        std::ifstream input("log-direct.txt");
        if (!std::getline(input, line) || line != "fail") return 19;
        if (!std::getline(input, line) || line != std::string(1024, 'x')) return 20;
    }
    std::remove("log-direct.txt");
    zeroerr::setLogCustomCallback(messageOnly);
    std::ifstream recovered("log-error.txt");
    if (!std::getline(recovered, line) || line != "true") return 15;
    recovered.close();
    std::remove("log-error.txt");
}
