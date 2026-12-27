# ZeroErr 日志吞吐量对比

[第二轮优化与 spdlog、fmtlog 的对比](p0.md) · [324 轮原始数据](p0.csv)

[第一轮优化后与 9 个日志库的对比](post-optimization.md) · [340 轮原始数据](post-optimization.csv)

## 优化前后复测

同机交替运行修改前保存的可执行文件和新版本。每轮 10 万条，预热 1,000 条，六组轮换顺序，各跑 6 轮。表中为总吞吐量中位数，单位为万条/秒。所有模式均计入最终刷新和线程退出，异步模式另用一个后台线程。日志只输出三整数正文，未测默认时间戳前缀、CPU 消耗和尾延迟。

| 模式 | 1 线程 | 2 线程 | 4 线程 | 8 线程 |
| --- | ---: | ---: | ---: | ---: |
| 原逐条刷新 | 98.0 | 55.5 | 37.6 | 48.6 |
| 新逐条刷新 | 116.8 | 69.9 | 47.4 | 57.0 |
| 原同步缓冲 | 216.5 | 195.4 | 193.6 | 184.9 |
| 新同步缓冲 | 430.8 | 331.5 | 343.0 | 336.9 |
| 新异步缓冲 | 428.9 | 492.3 | 397.8 | 441.3 |
| spdlog 同步缓冲 | 540.0 | 307.6 | 253.0 | 281.2 |

[144 轮原始数据](optimized.csv)均已通过内容和完整性校验。复测时给下方命令加上 `--baseline /path/to/old/log_benchmark --rounds 6`，去掉 `--extended` 和旧的轮数参数。基线程序需支持 `zeroerr` 和 `zeroerr-buffered`。云主机有波动，请在目标环境确认收益。

## 运行十个框架

在仓库根目录执行。扩展组使用 Linux x86-64、C++17、CMake 3.22+ 和 Python 3。需预先安装 Boost.Log 和 log4cplus 开发包（Debian 的 `libboost-log-dev` 和 `liblog4cplus-dev`）。如安装在非系统目录，配置时加上 `-DCMAKE_PREFIX_PATH=/path/to/prefix`，运行时确保动态库可见。

```sh
cmake -S . -B build/log-full -DCMAKE_BUILD_TYPE=Release -DUSE_MOLD=OFF \
    -DBUILD_LOG_BENCHMARK=ON -DLOG_BENCHMARK_EXTENDED=ON
cmake --build build/log-full --target log_benchmark -j4
python3 benchmark/log/run.py build/log-full/benchmark/log/log_benchmark \
    --extended --threads 1 2 4 8 --records 100000 --rounds 5 > build/log-full/ten.csv
```

扩展组使用 Quill 7.5.0、fmtlog 的提交 `308b2317`、对应的 fmt 子模块 `9cf9f38e` 和 Stanford NanoLog 的 C++17 实现 `2a94d70f`。CMake 下载并校验源码。离线时可将 `FETCHCONTENT_SOURCE_DIR_QUILL`、`FETCHCONTENT_SOURCE_DIR_FMTLOG`、`FETCHCONTENT_SOURCE_DIR_FMTLOG_FMT` 和 `FETCHCONTENT_SOURCE_DIR_NANOLOG` 分别设为解压后的源码根目录，基础组依赖见下文。构建会同时生成 `nanolog_benchmark`，请保留在主程序旁边。

## 仅运行基础组

省略扩展选项可运行 ZeroErr、spdlog、plog、glog 和 Easylogging++。需要支持 C++17 的编译器、CMake 3.22 或更新版本和 Python 3。默认构建关闭此目标。启用后使用仓库内的 spdlog 1.10.0，并下载 plog 1.1.10、Google glog 0.7.1 和 Easylogging++ 9.97.1，逐一校验 SHA-256。

```sh
cmake -S . -B build/log -DCMAKE_BUILD_TYPE=Release -DBUILD_LOG_BENCHMARK=ON -DUSE_MOLD=OFF
cmake --build build/log --target log_benchmark -j4
python3 benchmark/log/run.py build/log/benchmark/log/log_benchmark \
    --threads 1 2 4 8 --records 100000 --rounds 5 > build/log/results.csv
```

离线构建时，先解压三个依赖包，再给配置命令增加以下参数。

```sh
-DPLOG_INCLUDE_DIR=/path/to/plog-1.1.10/include \
-DFETCHCONTENT_SOURCE_DIR_GLOG=/path/to/glog-0.7.1 \
-DFETCHCONTENT_SOURCE_DIR_EASYLOGGINGPP=/path/to/easyloggingpp-9.97.1
```

终端显示每秒日志条数的中位数、最小值和最大值。CSV 保存每轮耗时及总吞吐量。若同时开启 `BUILD_TEST`，可用 `ctest --test-dir build/log -R LogBenchmarkSmoke` 快速检查输出。

## 测量方式

每轮单独启动进程，所有线程共用一个日志实例，在当前工作目录的临时文件中写入合计 `--records` 条日志。每条包含三个整数，例如 `request=42 status=200 bytes=1066`。文本框架只输出消息正文，省去时间戳等前缀。每轮轮换框架顺序。线程数只统计生产者，异步框架另外使用后台线程。

先写入并刷新 1,000 条预热日志。所有线程就绪后开始计时，包含格式化、文件写入、线程退出和最终刷新。计时结束后，脚本忽略 plog 文件头的 UTF-8 BOM，按 ID 验证每条内容、重复和缺失，允许跨线程乱序。校验失败即终止。

| 框架 | 逐条写出 | 缓冲写出 |
| --- | --- | --- |
| ZeroErr | FLUSH_AT_ONCE | FLUSH_WHEN_FULL |
| spdlog | flush_on(info) | 默认文件缓冲 |
| plog | RollingFileAppender 每条直接 write | 未参与 |
| Google glog | logbuflevel = -1 | logbuflevel = 0，允许缓存 INFO |
| Easylogging++ | LogFlushThreshold = 1 | LogFlushThreshold = 2147483647，使用文件流缓冲 |
| Boost.Log | 同步文本流，auto_flush 开 | 同步文本流，auto_flush 关 |
| log4cplus | FileAppender，immediateFlush 开 | FileAppender，immediateFlush 关 |

Easylogging++ 开启线程安全。其默认刷新阈值为 0，每条消息都会触发刷新，因此缓冲组将阈值设为高于测试条数的值。glog 仍会按内部时间和字节数条件刷新。各库使用自身的缓冲大小和锁策略。测试没有调用 fsync，结果反映写到操作系统缓存的吞吐量，不能推断断电持久性或单次调用的尾延迟。

### 异步写出

- ZeroErr 异步组使用 `setFlushWhenFull()` 和 `setAsyncLog()`，显式刷新等到后台写出完成。
- Quill 使用默认队列和 FileSink，计时到 `flush_log()` 返回。压力下后端可能向标准错误输出队列扩容提示。
- fmtlog 启用 `FMTLOG_BLOCK=1`，队列满时阻塞。后台线程连续轮询，计时包含停止线程和最后一次 `poll(true)`。连续轮询可能占用一个 CPU 核。
- NanoLog 单独运行以隔离全局文件初始化，计时包含 `NanoLog::sync()`，只测压缩二进制写入。计时结束后解码，去除时间戳等元数据再逐条验证正文。它省去了在线生成文本的开销，不宜与文本框架直接排名。

## 优化前的十框架基线

基于 3946981，Linux 云环境，Xeon Platinum 8573C，4 核 CPU 配额，overlay 文件系统，GCC 14.2，Release，Boost 1.83.0，log4cplus 2.0.8。使用上面的参数，单位为万条/秒，取 5 轮中位数。

| 写出模式 | 框架 | 1 线程 | 2 线程 | 4 线程 | 8 线程 |
| --- | --- | ---: | ---: | ---: | ---: |
| 逐条 | ZeroErr | 103.6 | 53.4 | 39.8 | 41.7 |
| 逐条 | spdlog | 133.1 | 66.2 | 54.5 | 64.3 |
| 逐条 | plog | 81.7 | 39.8 | 32.1 | 40.5 |
| 逐条 | glog | 87.6 | 46.4 | 33.8 | 46.9 |
| 逐条 | Easylogging++ | 65.0 | 32.7 | 22.6 | 30.5 |
| 逐条 | Boost.Log | 75.8 | 42.1 | 33.0 | 43.8 |
| 逐条 | log4cplus | 101.0 | 46.9 | 36.8 | 49.0 |
| 缓冲 | ZeroErr | 238.6 | 164.6 | 145.0 | 153.8 |
| 缓冲 | spdlog | 634.9 | 306.0 | 240.8 | 325.1 |
| 缓冲 | glog | 172.7 | 96.2 | 85.4 | 89.6 |
| 缓冲 | Easylogging++ | 122.0 | 63.4 | 43.4 | 53.4 |
| 缓冲 | Boost.Log | 133.6 | 105.5 | 74.4 | 102.7 |
| 缓冲 | log4cplus | 243.5 | 137.3 | 118.3 | 147.6 |
| 异步文本 | Quill | 217.8 | 97.1 | 104.8 | 70.2 |
| 异步文本 | fmtlog | 423.7 | 425.0 | 732.2 | 683.2 |
| 异步二进制 | NanoLog | 1318.7 | 678.1 | 923.6 | 830.3 |

[原始数据](results.csv)包含 320 轮计时。共校验 3,200 万条正式日志，预热日志另计。

4 线程下，ZeroErr 缓冲写出的中位数是自身逐条写出的 3.64 倍，约为 Boost.Log 缓冲组的 1.95 倍、log4cplus 的 1.23 倍，达到 spdlog 的 60%。ZeroErr 和 log4cplus 的 5 轮结果区间有重叠，建议在目标机器上复测。

异步文本组中，fmtlog 在 4 线程下的中位数为每秒 732.2 万条。测试未记录额外的 CPU 和内存消耗，也未测生产者调用的尾延迟。NanoLog 的解码时间未计入吞吐量。GCC 14 在编译其上游浮点解码路径时给出 memcpy 长度警告，本次消息只包含整数。

[ZeroErr 文件日志耗时拆解](costs.md)涵盖刷新、锁竞争、格式化与字符串分配的对照实验。
