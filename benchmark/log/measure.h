#pragma once

#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

namespace bench {
inline constexpr auto path = "records.log";

template <class Write, class Flush>
void measure(int threads, int count, Write write, Flush flush) {
    using Clock = std::chrono::steady_clock;
    for (int id = -1000; id < 0; ++id) write(id);
    flush();

    std::vector<std::thread> workers;
    std::mutex mutex;
    std::condition_variable gate;
    int ready = 0;
    bool start = false;
    for (int t = 0; t < threads; ++t) {
        workers.emplace_back([&, t] {
            std::unique_lock<std::mutex> lock(mutex);
            ++ready;
            gate.notify_all();
            gate.wait(lock, [&] { return start; });
            lock.unlock();
            for (int id = t; id < count; id += threads) write(id);
        });
    }

    std::unique_lock<std::mutex> lock(mutex);
    gate.wait(lock, [&] { return ready == threads; });
    auto begin = Clock::now();
    start = true;
    lock.unlock();
    gate.notify_all();
    for (auto& worker : workers) worker.join();
    flush();
    auto elapsed = Clock::now() - begin;
    std::cout << std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count() << '\n';
}

void fmtLog(int threads, int count);
void quillLog(int threads, int count);
void boostLog(int threads, int count, bool buffered);
void log4cplusLog(int threads, int count, bool buffered);
void googleLog(int threads, int count, bool buffered);
void easyLog(int threads, int count, bool buffered);
}  // namespace bench
