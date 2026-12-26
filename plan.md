# EazyMake 1.99.0-dev.2 执行计划

> **状态：✅ 已完成（2026-12-26）** —— 1.99.0（2.0.0-preview）的第 2 个 dev 子版本：目录、命名与格式整理。详细设计见 [plans/1.99.x/1.99.0-dev.2.md](docs/plans/1.99.x/1.99.0-dev.2.md)，总体设计见 [plans/1.99.x/1.99.0.md](docs/plans/1.99.x/1.99.0.md)，系列索引见 [plans/1.99.x/README.md](docs/plans/1.99.x/README.md)。
>
> **基线**：dev.1 已收口（2026-12-26，最终提交 `cd1e27c`；本地全量 1282 用例 / 1276 通过 / 6 跳过，8819 断言全部通过；CI run 51911749283 全绿）。开工点 `origin/main` 与工作树一致。
>
> **硬约束**：宿主构建标准全程锁定 **ISO C++17**（`-std=c++17`），不得使用 C++20+ 语法/标准库设施/编译器扩展；不改业务语义；`src/vendor/`、`include/vendor/` 不动；pre 暂不启动。

## 1 目标

| # | 目标 | 优先级 |
|---|------|--------|
| D2-01 | 文档目录整合：`docs/`→`docs/online/`、`man/`→`docs/unix-man/`、`plans/`→`docs/plans/`、`tutorial/`→`docs/tutorial/` | P0 |
| D2-02 | 资源目录整合：`res/`→`res/static-embed/`、`examples/`→`res/examples/`、`locale/`→`res/locale/`、`publish/`→`res/publish/`、`pkg/`→`res/pkg/`、`ezmk-official-utils/`→`res/pkg/ezmk-official-utils/` | P0 |
| D2-03 | 文件重命名：非 cpp/hpp 文件名下划线→连字符（cpp/hpp 保留原文件名）；大写→小写（惯用大写与平台/工具约定文件除外），目录名不改 | P0 |
| D2-04 | 符号重命名：类型/枚举/别名 PascalCase、枚举值 PascalCase、变量 snake_case、宏 ALL_CAPS + `EZMK_` 前缀等；vendor 不动 | P0 |
| D2-05 | 复制外部 `.clang-format`（2026-12-26 版）替换仓库根配置，并对 `src/`、`include/`、`test/` 自有 C++ 代码全量格式化（不含 vendor） | P0 |
| D2-06 | 目录清理：`.dsh/` 完全迁入 `.agents/` 后移除；移除 `.vscode/` | P0 |
| D2-07 | `CHANGES.md` 清理：非更新描述移到 `res/1.x.x_changes.md`，根 `CHANGES.md` 只留指向该文件的索引 | P0 |
| D2-08 | 同步路径引用与检查脚本；全量回归零失败；更新状态、迁移说明并收口 | P0 |

## 2 执行阶段

### 阶段一：目录整合（P0）
- [x] 建立新目录并移动 `docs/`、`man/`、`plans/`、`tutorial/` 到新路径（保留历史） ✅ 2026-12-26
- [x] 移动资源目录到 `res/static-embed/` 与 `res/` 下各子目录（`ezmk-official-utils` 归入 `res/pkg/`） ✅ 2026-12-26
- [x] 同步 build.sh、生成脚本、检查器、CI/发布配置、测试与文档链接；扫描确认无旧根路径引用残留 ✅ 2026-12-26
- [x] `bash build.sh`、`bash build.sh test` 通过，单独提交阶段一成果 ✅ 2026-12-26

### 阶段二：文件与符号命名（P0）
- [x] 文件重命名：下划线→连字符（cpp/hpp 例外）、大写→小写（惯用/平台/工具约定例外）、目录名不改；更新全部引用并保留历史 ✅ 2026-12-26
- [x] 按 §3.4 规则审计并重命名自有 C++ 符号；`vendor` 不动；公共 API 对照写入 CHANGES/迁移说明 ✅ 2026-12-26
- [x] 编译并跑单元/全量回归，确认只改名不改行为；单独提交阶段二成果 ✅ 2026-12-26

### 阶段三：格式化、目录清理与 CHANGES（P0）
- [x] 复制外部 `.clang-format`（不引用本机绝对路径）；仅格式化 `src/`、`include/`、`test/` 自有 C++ 代码，不夹带行为改动 ✅ 2026-12-26
- [x] `.dsh/` 归并 `.agents/` 后移除；移除 `.vscode/`；同步 `.gitignore`/链接引用 ✅ 2026-12-26
- [x] 清理 `CHANGES.md` 非更新描述并移至 `res/1.x.x_changes.md`；根 `CHANGES.md` 只留索引；写入 dev.2 迁移与验证说明 ✅ 2026-12-26
- [x] 格式化/清理后构建与全量回归通过，单独提交格式化及清理成果 ✅ 2026-12-26

### 阶段四：全量回归与收口（P0）
- [x] `bash build.sh test-all` 零失败；全部检查脚本通过；核对 ISO C++17 与基线无回归 ✅ 2026-12-26
- [x] 更新设计/系列索引/总索引状态与收口记录，勾选本计划，提交并推送 dev.2 全部成果 ✅ 2026-12-26
- [x] 确认 GitHub Actions CI 全绿并记录；不创建 pre 计划，不做 pre 全量文档检查 ✅ 2026-12-26

## 3 验收

- 文档与资源目录符合设计 §3.1/§3.2，链接、脚本、检查器、构建与发布引用无旧路径残留。
- 文件名符合 §3.3；保留惯用大写与平台/工具约定文件（如 `README*`、`LICENSE`、`CMakeLists.txt`、`SKILL.md`、`PKGBUILD`、winget 清单名），保留 cpp/hpp 与目录原名。
- 符号命名符合 §3.4 表格；格式化与清理完成；构建、单测、全量测试及检查脚本零失败、行为不变。
- `.dsh/` 已并入 `.agents/` 并移除，`.vscode/` 已移除；根 `CHANGES.md` 只剩指向 `res/1.x.x_changes.md` 的索引。
- 未启动 pre 的全量文档检查；C++ 标准仍为 ISO C++17。

## 4 执行决策与边界

- 先搬移、再重命名、再格式化；路径与文件重命名会更新所有受影响的引用（含历史计划与 CHANGES 中的路径），不改写历史语义。
- `src/vendor/`、`include/vendor/` 为第三方代码：不重命名其文件/符号、不格式化；`vendor` 字样只在该范围受保护。
- 符号重命名只做等价改名与迁移对照，不改变行为；格式化单独提交，避免与语义/行为改动混杂。
- `temp.md` 为本地忽略草稿，不做提交；`.dsh/`、`.vscode/` 为本地目录清理，不违背忽略规则把临时文件带入版本库。

---

> **收口记录（2026-12-26）**

- 阶段一：目录/资源整合已提交 `ab80c63`；活跃代码、脚本、CI/发布配置、embed/检查器、测试与文档链接已同步，历史计划和迁移对照中的旧路径作为历史记录保留。
- 阶段二：文件/符号命名已提交 `1b79833`；公共源码 API 对照与命名例外见 [dev.2 §8.1](docs/plans/1.99.x/1.99.0-dev.2.md#8-执行记录) 和 [CHANGES](res/1.x.x_changes.md)。
- 阶段三：替换根 `.clang-format` 并全量格式化 97 个自有 C++ 文件（`980d042`）；`src/vendor/`、`include/vendor/` 无改动。`src/main.cpp` 的 Win32 include 段加 `clang-format off/on` 以保留 `<windows.h>` 先于 `<shellapi.h>` 的编译顺序。
- 清理：已移除 `.dsh/`、`.vscode/` 与 `.gitignore` 对应条目；`CHANGES.md` 历史内容移入 [res/1.x.x_changes.md](res/1.x.x_changes.md)（相对链接与 `api-stability` 引用已同步），根 [CHANGES.md](CHANGES.md) 只留索引；四份受影响的 `.agents/skills` 文档与残留旧符号注释已同步。
- 检查器：clang-format 改变了函数闭合括号缩进后，`scripts/check-config-docs.py` 的旧正则无法定位函数体；已改为括号配对提取（跳过字符串/注释）并重新验证 472 i18n 键、41 settings keys、man sync 与 docs sync 全部通过。
- 最终本地回归（格式化及清理后）：`bash build.sh test` 1145 用例（1141 通过 / 4 跳过）、7906 断言全部通过；`bash build.sh test-all` 1282 用例（1276 通过 / 6 跳过）、8819 断言全部通过，0 失败，与 dev.1 本地基线一致。`-std=c++17` 未改，未启动 pre。
- GitHub Actions CI：收口提交 `b27b4c2` 的首次运行（run 51952599021）在 Ubuntu 的 Man pages: static lint 失败：改名后的 man 页文档路径 `project-config.md` / `package-authoring.md` 中连字符未转义。`70aafa2` 转义 4 个 man 源文件中的连字符后，[CI run 51953091770](https://github.com/3667808244/EazyMake/actions/runs/51953091770) 全绿（Ubuntu test-all、Windows test、man pages、zsh completions）。
