# ZeroErr documentation / 文档

本目录保存 ZeroErr 的用户文档、集成说明和发布流程。教程页同时提供中英文版本，文件名保持一致。

This directory holds ZeroErr user guides, integration notes, and the release process. Tutorial pages are bilingual and use matching filenames.

在线文档 / Published docs:

- English: https://sunxfancy.github.io/zeroerr/en/html/
- 中文: https://sunxfancy.github.io/zeroerr/zh/html/

## Tutorial pages / 教程页

Read in numeric order. 按编号阅读。

| Page | English | 中文 |
| --- | --- | --- |
| 1. Introduction | [en](pages/en/1.introduction.md) | [zh](pages/zh/1.introduction.md) |
| 2. Get started | [en](pages/en/2.get-started.md) | [zh](pages/zh/2.get-started.md) |
| 3. Assertions | [en](pages/en/3.assertion.md) | [zh](pages/zh/3.assertion.md) |
| 4. Logging | [en](pages/en/4.log.md) | [zh](pages/zh/4.log.md) |
| 5. Printing | [en](pages/en/5.print.md) | [zh](pages/zh/5.print.md) |
| 6. Unit testing | [en](pages/en/6.unittest.md) | [zh](pages/zh/6.unittest.md) |
| 7. Fuzz testing | [en](pages/en/7.fuzz.md) | [zh](pages/zh/7.fuzz.md) |
| 8. Per-test coverage | [en](pages/en/8.coverage.md) | [zh](pages/zh/8.coverage.md) |
| 9. Combining the pieces | [en](pages/en/9.mix-functions.md) | [zh](pages/zh/9.mix-functions.md) |
| 10. Fuzz testing overview | [en](pages/en/10.simplifying-fuzz.md) | [zh](pages/zh/10.simplifying-fuzz.md) |

## Reference / 参考

| Topic | English | 中文 |
| --- | --- | --- |
| Header dependencies and optional modules | [dependencies.md](dependencies.md) | [dependencies.zh.md](dependencies.zh.md) |
| CI and releases | [releasing.en.md](releasing.en.md) | [releasing.md](releasing.md) |
| Contributing | [../Contributing.en.md](../Contributing.en.md) | [../Contributing.md](../Contributing.md) |
| Changelog | [../CHANGELOG.md](../CHANGELOG.md) | [../CHANGELOG.md](../CHANGELOG.md) |
| Logging benchmarks | [../benchmark/log/README.md](../benchmark/log/README.md) | [../benchmark/log/README.md](../benchmark/log/README.md) |
| Examples | [../examples](../examples) | [../examples](../examples) |

仓库根目录的 `Readme.md` / `Readme.zh.md` 是项目入口。细节以本目录教程页和头文件注释为准。

The repository `Readme.md` / `Readme.zh.md` files are the project landing pages. Tutorial pages and header comments are the detailed reference.

## Writing / 书写约定

- Use Markdown. Doxygen also accepts its [Markdown extensions](https://www.doxygen.nl/manual/markdown.html).
- Keep Chinese and English tutorial pages aligned: same filenames, same section order, same API facts.
- Put tutorial pages in `docs/pages/zh` and `docs/pages/en`.
- Code comments stay in English.

教程使用 Markdown。Doxygen 额外支持其 [Markdown 扩展](https://www.doxygen.nl/manual/markdown.html)。中英文教程页使用相同文件名、相同章节顺序和相同 API 事实。

## Building / 构建

Install `doxygen` so CMake can find it. Graphviz is optional and used for diagrams.

安装 `doxygen`，确保 CMake 能找到它。Graphviz 可选，用于生成图。

```bash
make doc
```

Generated HTML appears under `build-linux-doc/doc_doxygen/en` and `build-linux-doc/doc_doxygen/zh`.

生成的 HTML 位于 `build-linux-doc/doc_doxygen/en` 与 `build-linux-doc/doc_doxygen/zh`。
