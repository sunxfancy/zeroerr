# 头文件依赖与可选模块

English version: [dependencies.md](https://github.com/sunxfancy/zeroerr/blob/dev/docs/dependencies.md).

普通翻译单元可以包含 `zeroerr.hpp`（或模块化的 `zeroerr.h`），无需定义 `ZEROERR_IMPLEMENTATION`。断言、日志、打印和单元测试默认可用。核心文本存储使用 `zeroerr::String`；`Printer::os` 是 `zeroerr::StringBuffer`。

默认的使用者头文件会避开 `<cstdio>`、`<cstring>`、`<cerrno>`、`<map>`、`<vector>`、`<functional>`、`<atomic>`、`<tuple>`，以及 `<string>`、`<ostream>`、`<iostream>`、`<sstream>`、`<chrono>`、`<regex>`、`<mutex>`、`<complex>` 的实现部分。这并不等于完全不依赖标准库：核心声明仍使用类型特质、实用工具和异常等轻量设施。`<iosfwd>` 为报告器接口提供前向声明。传递依赖可能因标准库实现而不同；`test/lightweight/forbidden_headers.h` 会检查受支持的头文件保护宏，用于发现回归。

在包含总头文件之前定义以下宏，可启用可选模块：

- `ZEROERR_ENABLE_BENCHMARK`：基准测试（包含其表格渲染实现）。
- `ZEROERR_ENABLE_FUZZTEST`：模糊测试、Domain 和序列化。`Run` 使用内置 Domain 驱动；libFuzzer 可选。结构体 Domain 还需要 `ZEROERR_ENABLE_PFR`，以及 C++14 或更新标准。
- `ZEROERR_ENABLE_TABLE`：表格。
- `ZEROERR_ENABLE_STD_ADAPTER`：标准流插入和常用操纵符。这会显式包含字符串和流头文件。

使用模块化头文件时，改为显式包含 `zeroerr/benchmark.h`、`zeroerr/fuzztest.h`、`zeroerr/table.h` 或 `zeroerr/std_adapter.h`。需要这些定义的地方都要一致启用可选模块，包括唯一的实现翻译单元。只定义 `ZEROERR_IMPLEMENTATION` 不会启用可选模块。

## 选择单个头文件

只需要某一部分功能时，可直接使用 `<zeroerr/assert.h>`、`<zeroerr/print.h>` 或 `<zeroerr/format.h>`。这些头文件不会引入日志或测试运行器。自行使用 `std::function` 时包含 `<functional>`，使用标准智能指针时包含 `<memory>`。`String` 的哈希特化只需要来自 `<typeindex>` 的 `std::hash` 声明。诊断打印器在可用时使用编译器的取地址内建函数，否则回退到 `<memory>` 中的 `std::addressof`。

## 运行时边界

Linux 和 macOS 的调试器检测实现在 `src/console.cpp`。调用方自行定义的 `IS_DEBUGGER_ACTIVE()` 在该翻译单元中仍然优先。字符串序列化把字节复制交给 `src/serialization.cpp`。使用 C 库设施的应用应自行包含对应头文件。可选模块仍可能通过标准库依赖引入这些头文件。

只能有一个翻译单元在包含 `zeroerr.hpp` 之前定义 `ZEROERR_IMPLEMENTATION`，或者由应用链接已编译库。该实现可以使用标准库运行时设施：用于测试捕获、报告和文件输出的流与字符串；用于测试过滤的正则；用于计时的 chrono；用于同步的 mutex；以及用于错误报告的标准异常。这些依赖被有意限制在实现源文件中。显式启用后，可选的 fuzz/benchmark/table 模块还可能增加更多依赖。

## 兼容与迁移

### 日志与测试注册

默认总头文件仍启用日志和测试运行器。实现文件可以使用标准容器和回调。使用者应自行包含所用标准类型的头文件。这些公开类型改变了 ABI，因此需要一起重新构建库和所有使用者。

- `LogStream` 把互斥量和原子尾指针放在私有实现状态中。线程安全构建保持尾指针为原子类型。流锁和通道锁保护块发布。改变该布局后，需要重新构建库及其使用者。
- `LogMessageImpl::args` 现在按索引内联保存参数。直接对该成员使用 `std::get` 的调用方，应改为用 `getRawLog` 或 `getData` 读取命名字段。打印或记录 `std::tuple` 时，由应用包含 `<tuple>`。两种包含顺序都可以。模糊测试仍然需要 `<tuple>`。
- `LogInfo::names` 和 `LogMessage::getData()` 使用 `LogFields<int>` 与 `LogFields<String>`。它们支持有序只读遍历、`find`、`count`、`at`、`operator[]`、`size` 和 `empty`。插入键可能使指针、迭代器和引用失效。自定义 `LogMessage` 子类必须修改覆盖函数的返回类型。调用方可以使用 `auto fields = message.getData();`，或在包含 `<map>` 后复制到 `std::map<zeroerr::String, zeroerr::String>`。
- 测试参数、被测对象、装饰器、子用例和覆盖率参数使用 `TestList<T>`。它拥有元素，并提供遍历、下标、`size`、`empty`、`clear`、`reserve`、`push_back` 和 `emplace_back`。已有的装饰器 vector 仍可传给测试构造函数。
- `TestCallback<TestContext*>` 和 `TestCallback<>` 接受普通函数以及可复制的可调用对象，包括捕获 lambda。复制回调会复制其捕获状态。空回调调用会抛出 `std::bad_function_call`。

这些类型覆盖 ZeroErr 使用的操作。依赖其他标准容器成员，或把引用绑定到旧类型的代码需要调整。模糊测试等可选模块仍可能包含标准头文件。

### 文本与计时

常见的断言、日志、测试和格式化调用语法保持不变。字符串结果以及保存的名称和消息现在使用 `zeroerr::String`，它提供 `data()`、`size()`、`c_str()`、拼接和常见查找操作。与兼容的拥有型字符串之间的转换是模板；使用 `std::string` 的应用必须自行包含 `<string>`。这对显式类型的回调、容器和引用绑定是一次源码迁移，也是 ABI 变更：需要一起重新构建所有库使用者。

`Printer` 默认捕获到自己的 `StringBuffer`。`Printer(stream)` 仍可连接调用方提供的、带有 `write` 和 `flush` 方法的流；调用方自行包含该流的头文件。旧的 `use_stringstream` 标志现在表示捕获模式。使用 `P.os << value` 的扩展对核心支持的值仍然有效。仅依赖标准流的自定义类型和常用操纵符需要包含 `zeroerr/std_adapter.h`。`StringBuffer` 不是完整的 `std::ostream`：原生 `std::ostream&` 接口需要先写入临时流，再写入缓冲区；locale 和全部标准格式化标志不会被模拟。

公开计时字段使用 `zeroerr::Duration`（秒，带 `count()`）和 `zeroerr::Timestamp`（纳秒）。显式写出原先 chrono 类型的代码需要调整。核心类型定义不依赖应用先包含了哪些标准头文件。

## 验证

先执行 `cmake -S test/lightweight -B build-lightweight`，再构建并运行 CTest，可检查模块化和单头文件使用者、包含顺序、内部字符串行为、XML 报告以及显式启用的可选模块。运行时翻译单元有意不纳入禁止头文件检查。

对于带有兼容性传递包含的 libc++ 版本，核心头文件在加载其显式标准依赖时会临时设置 `_LIBCPP_REMOVE_TRANSITIVE_INCLUDES`，然后用 `push_macro`/`pop_macro` 恢复调用方的设置。这会抑制偶然的兼容性包含，同时不改变库类型或调用方配置。

## 头文件编译耗时基准

在仓库根目录使用 Python 3 以及 GCC、Clang 或 MSVC（开发者命令行）运行。默认编译器是 `CXX` 或 `c++`。传入单个可执行文件名或路径。

```sh
python3 scripts/benchmark-headers.py
python3 scripts/benchmark-headers.py --compiler g++ --units 10 --rounds 5 --json headers.json
python3 scripts/benchmark-headers.py --minimal --headers zeroerr/assert.h zeroerr/log.h
python3 scripts/benchmark-headers.py --single-header --json headers-hpp.json
python3 scripts/benchmark-headers.py --single-header --previous build/previous.hpp --rounds 5
python3 scripts/benchmark-headers.py --std 20 --minimal --previous build/previous.hpp --rounds 5
python3 scripts/benchmark-headers.py --all
```

默认运行会编译五个相互独立的 C++17 文件，这些文件对 vector 排序并求和。它测量同一组源文件在不使用 ZeroErr、使用 `include/` 中的 `<zeroerr.h>`、以及使用仓库中的 `<zeroerr.hpp>` 时的耗时。如果比较同一修订，在修改模块化头文件后请重新生成后者。每次包含都放在标准头文件之后，以便共享依赖已经存在。`--minimal` 用于只返回整数、没有其他包含的函数。`--all` 会把 `include/zeroerr/` 下的每个公开头文件作为单独用例。

每个用例先在一个文件上预热一次。随后三轮测量会轮换起始用例，并在关闭优化、禁用 ccache 的情况下把每个文件串行编译成目标文件。**batch ms** 是整批的墙钟时间中位数，包含编译器启动。**delta ms** 和 **change** 把该中位数与基线中位数比较。**ms/unit added** 把差值除以文件数。基线很小时，优先看这个绝对成本。JSON 输出包含每一轮的批处理时间，便于检查波动。

默认只测量使用者包含。`--single-header` 比较基线、普通 `zeroerr.hpp` 包含，以及仅在第一个文件中定义 `ZEROERR_IMPLEMENTATION` 的同一批文件。实现文件的时间会单独报告，并且已经计入最后一批。它的成本会在 **ms/unit added** 中按文件数分摊。估计再增加一个使用者的成本时，使用普通包含那一行。

做前后对比时，在编辑并重新生成之前保存原始合并头文件副本（例如 `cp zeroerr.hpp build/previous.hpp`）。把该路径传给 `--previous`。需要实现耗时时加上 `--single-header`。两个修订在同一轮换中运行。先前修订标记为 `previous.hpp`，所有差值都相对于不含 ZeroErr 的共享基线。

所有模式都不包含链接，也不包含对 ZeroErr API 的显式调用。依赖重叠使单个头文件成本不能相加。并行度、预编译头以及项目中已有的包含都会影响实际构建时间。
