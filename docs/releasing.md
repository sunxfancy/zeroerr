# CI 与发布流程

English version: [releasing.en.md](https://github.com/sunxfancy/zeroerr/blob/dev/docs/releasing.en.md). 文档目录见 [README.md](https://github.com/sunxfancy/zeroerr/blob/dev/docs/README.md)。

日常修改通过 PR 进入 `dev`；`master` 保存已提升、经过测试的发布候选版本。
不要直接向 `master` 提交修复，也不要用 `master` 覆盖 `dev`：两边有独立提交时，
应合并并保留双方历史。

## 仓库设置（管理员）

先通过 PR 将工作流合入 `dev`，再将 `dev` 合入 `master`。在默认分支上安装工作流后才会显示手动运行入口。

- 使用有仓库 Administration 写权限的 GitHub CLI 身份执行
  `bash scripts/apply-rulesets.sh sunxfancy/zeroerr`。先检查 `.github/rulesets/`，脚本会创建或更新同名规则。
  两个分支均要求 PR、`PR target` 和 `CI result`，禁止强推和删除。
  仅仓库管理员可创建 `v*` 标签，单独的规则禁止所有人移动或删除这些标签。
- 在 Settings → Environments 中创建下列环境，限制部署分支为 **仅 master**，不要允许标签。
  各环境使用独立的细粒度 PAT，仅授权本仓库。建议为打标签环境开启人工审批。

| Environment | Secret | 权限 |
| --- | --- | --- |
| `release-pr` | `RELEASE_PR_TOKEN` | Contents 和 Pull requests 读写 |
| `release-tag` | `RELEASE_TAG_TOKEN` | 管理员身份，Contents 读写 |

使用独立令牌可触发后续 PR 检查和标签发布。请勿把令牌放进仓库文件。
未配置令牌时仍可手动改版本和推送标签。

## 开发 CI

`ci.yml` 在推送到 `dev`、向 `dev`/`master` 提交 PR 及手动触发时运行，
也可以由 `release.yml` 传入不可变的提交 SHA 复用。检查包括：

- Linux、Windows、macOS 上的 C++17 构建、示例及测试；
- GCC/Clang 的 C++11、C++14、C++20、C++23 兼容性；
- 独立头文件、Clang 警告检查、生成的单头文件一致性；
- 域、序列化和 fuzzing 回归的 ASan/UBSan 检查及内存泄漏检测；
- Clang 真实逐测试覆盖率集成；
- Linux 上全部 12 种颜色输出、线程安全、自动初始化选项组合；
- 发布校验和打包回归测试。

每种配置都显式开启测试。任一必需任务失败、取消或跳过，`CI result` 都会失败。
日常平台矩阵使用 Debug；发布时三个平台同时验证 Debug 和 Release。
CI 不再调用旧的串行 `build-all.sh` 矩阵。

## 准备版本

1. 在 Actions → Prepare release → Run workflow 选择 `master`。工作流从最新 `dev`
   创建版本分支。选 patch、minor、major 时留空 version。选 custom 时填写
   `0.6.0-alpha.1`、`0.6.0-beta.1`、`0.6.0-rc.1` 或正式版 `0.6.0`。
   从 RC 转正式版用 custom 填写同一基础版本。版本号必须递增。
2. 检查指向 `dev` 的 PR 中的版本宏、单头文件、`RELEASE_VERSION` 和按提交生成的
   `CHANGELOG.md`。如需修改发布说明，请在合并前编辑。若分支已推送但 PR 创建失败，
   直接用已有 `release/v…` 分支创建 PR。
3. 合并后创建 `dev` → `master` 的 PR，使用 merge commit。仅当 `RELEASE_VERSION`
   发生变化时才会自动为提升提交创建标签。不要在上一次提升完成之前准备下一版本。
4. 标签触发 Release 工作流。预发布版本标为 Pre-release，不更新 Latest。
   如果创建标签失败，检查标签是否已存在。已有标签请重跑 Release，否则可手动打标签。

## 手动发布

不使用自动化时请保持 `RELEASE_VERSION` 不变。预发布时将 `ZEROERR_VERSION_SUFFIX`
设为例如 `"-rc.1"`，正式版设为 `""`。运行 `cmake -P scripts/gen-single-file.cmake` 更新单头文件。

1. 向 `dev` 提交 PR，更新 `include/zeroerr/internal/config.h` 中的
   `ZEROERR_VERSION_MAJOR/MINOR/PATCH`，重新生成 `zeroerr.hpp`，通过 CI 后合并。
2. 创建 `dev` → `master` 提升 PR，等待 `PR target` 和 `CI result` 通过，
   使用 merge commit 合并。
3. 为提升后的提交打标签（将 `0.5.1` 替换为实际版本）：

   ```sh
   git fetch origin master
   git tag -a v0.5.1 origin/master -m 'zeroerr v0.5.1'
   git push origin v0.5.1
   ```

4. Release 工作流校验正式版或预发布版 标签、两处版本声明，
   并确认提交已在 `master` 历史中。随后固定提交 SHA，复用完整 CI，
   在三个系统上同时运行 Debug 和 Release。
5. 全部测试成功后，再次校验标签未移动，创建 GitHub Release，上传
   `zeroerr.hpp`、源码 `.tar.gz`/`.zip` 和 `SHA256SUMS`。
   只有发布任务具有写权限，已有 Release 不会被覆盖。

临时错误可重跑失败工作流，也可手动触发 Release 并填写已有标签；工作流分支
选择 `master`。手动触发同样要求已有、版本匹配且属于 `master` 的标签，
不会创建或移动标签。发布失败会保留标签，不会发布新版本。
如果 GitHub 上传中途失败，重试前请检查可能留下的草稿；工作流不会覆盖已有 Release。
