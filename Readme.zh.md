# ZeroErr 零误框架

[![Standard](https://img.shields.io/badge/C%2B%2B-11%2F14%2F17%2F20-blue)](https://en.wikipedia.org/wiki/C%2B%2B#Standardization) [![download](https://img.shields.io/badge/-Download-brightgreen)](https://raw.githubusercontent.com/sunxfancy/zeroerr/master/zeroerr.hpp) [![Eng-Readme](https://img.shields.io/badge/English-Readme-blue)](./Readme.md)
[![TryItOnline](https://img.shields.io/badge/TryItOnline-purple)](https://replit.com/@sunxfancy/ZeroErr-Demo#main.cpp)

Hope you get 0 errors and 0 warnings everyday!

![](./docs/fig/zeroerr.jpg)

ZeroErr 零误框架同时提供断言库、轻量单元测试框架、结构化日志和泛型打印。这些能力共用一套接口，可以单独使用，也可以一起使用。

[项目文档](https://sunxfancy.github.io/zeroerr/zh/html/) | [English documentation](https://sunxfancy.github.io/zeroerr/en/html/) | [文档索引](docs/README.md) | [日志性能对比](./benchmark/log/README.md)

目前项目仍处于实验阶段，API 可能会有较大变动，暂不建议在生产环境中使用。

## 文档

请从[文档索引](docs/README.md)开始。教程顺序如下：

1. [简介](docs/pages/zh/1.introduction.md)
2. [快速上手](docs/pages/zh/2.get-started.md)
3. [断言](docs/pages/zh/3.assertion.md)
4. [日志](docs/pages/zh/4.log.md)
5. [打印](docs/pages/zh/5.print.md)
6. [单元测试](docs/pages/zh/6.unittest.md)
7. [模糊测试](docs/pages/zh/7.fuzz.md)
8. [逐测试覆盖率](docs/pages/zh/8.coverage.md)
9. [联合使用](docs/pages/zh/9.mix-functions.md)

另见[头文件依赖约定](docs/dependencies.zh.md)、[CI 与发布流程](docs/releasing.md)和[贡献指南](Contributing.md)。

## 快速上手

单头文件：在一个源文件中定义 `ZEROERR_IMPLEMENTATION`，然后包含 `zeroerr.hpp`。

```cpp
#define ZEROERR_IMPLEMENTATION
#include "zeroerr.hpp"

TEST_CASE("addition") {
    CHECK(1 + 1 == 2);
}
```

CMake：把本仓库作为子目录加入并链接 `zeroerr`。只需要部分功能时，可包含 `zeroerr/assert.h` 这类模块化头文件。

```sh
cmake -DCMAKE_BUILD_TYPE=Release -B build -S .
cmake --build build
```

模糊测试等可选模块默认关闭，需要定义 `ZEROERR_ENABLE_FUZZTEST` 或包含 `zeroerr/fuzztest.h`。详见[快速上手](docs/pages/zh/2.get-started.md)。

## 为何使用 ZeroErr

Catch2、doctest、Boost.Test、cpputest 已经覆盖常见单元测试。glog、spdlog 也便于记录日志。ZeroErr 关注三个缺口：

1. **泛型打印。** 容器、嵌套结构和指针无需手写格式化代码即可打印。自定义类型可以使用 `operator<<` 或 `PrinterExt` 规则。
2. **断言、日志和测试联合使用。** 失败断言可以进入日志和测试报告。测试也可以读取结构化日志字段。
3. **同一运行器上的模糊测试和覆盖率。** `FUZZ_TEST_CASE` 使用内置 Domain。Clang 构建可以用 `--coverage` 采集逐测试覆盖率。

带截图的示例见[简介](docs/pages/zh/1.introduction.md)。

## 功能

- 可以只包含需要的头文件。
- 线程安全可选，日志支持多种刷新策略，包括有界异步写出。
- 用 `dbg` 快速查看任意表达式。
- 终端彩色输出，文件中保持纯文本。
- 接近 doctest 的 `TEST_CASE`、夹具、BDD 宏、死亡测试和超时。
- JSON、JUnit、TAP 和 XML 报告器。
- 内置 fuzz Domain、收缩和 corpus 读写。libFuzzer 可选。
- 可选的 Clang 逐测试函数、源码区域和分支结果覆盖率。

默认情况下，`CHECK` 失败会计入测试错误并离开当前用例。若要恢复为仅警告，需要为库及其使用者同时定义 `ZEROERR_CHECK_AS_WARN`。`ZEROERR_CHECK_AS_ERROR` 仍然可用，并且是默认策略。

## 构建选项

| 选项 | 默认值 | 含义 |
| --- | --- | --- |
| `COLORFUL_OUTPUT` | `AUTO` | 彩色输出：`AUTO`、`ON`、`OFF` |
| `ENABLE_THREAD_SAFE` | `ON` | 线程安全的日志和测试 |
| `ENABLE_AUTO_INIT` | `ON` | 进程启动时初始化运行时状态 |
| `USE_MOLD` | `ON` | 在可用时使用 mold 链接器 |
| `BUILD_EXAMPLES` | `OFF` | 构建示例 |
| `BUILD_TEST` | `OFF` | 构建测试套件 |
| `BUILD_DOC` | `OFF` | 构建 Doxygen 文档 |
| `ZEROERR_ENABLE_COVERAGE` | `OFF` | Clang 逐测试覆盖率 |

## CppCon 24 分享

设计说明见 [CppCon 24 演讲](https://youtu.be/otSPZyXqY_M?si=LLSHh8gkfCiQk983)。

[![](docs/fig/video-screenshot.png)](https://youtu.be/otSPZyXqY_M?si=LLSHh8gkfCiQk983)

## Logo

感谢 `tiv` 工具：https://github.com/stefanhaustein/TerminalImageViewer
