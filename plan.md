# EazyMake 1.99.0-dev.1 执行计划

> **状态：✅ 已完成（2026-12-26；全量 1282 用例 / 8819 断言 / 6 跳过 / 0 失败）** —— 当前执行的是 1.99.0（2.0.0-preview）的第 1 个 dev 子版本：命名空间、入口函数与源码布局。详细设计见 [plans/1.99.x/1.99.0-dev.1.md](plans/1.99.x/1.99.0-dev.1.md)；总体设计见 [plans/1.99.x/1.99.0.md](plans/1.99.x/1.99.0.md)；系列索引见 [plans/1.99.x/README.md](plans/1.99.x/README.md)。
>
> **基线**：1.5.6 已发布（tag `v1.5.6`；全量 1282/8807 / 8 跳过 / 0 失败；CI run 51042299747 全绿）。**开工前与收口后本地实跑**：全量 1282 用例（1276 通过 / 6 跳过）/ 8819 断言全部通过。
>
> **硬约束（不可变更）**：C++ 标准**全程锁定 ISO C++17**（`-std=c++17`），不升级到 C++20/C++23，禁用 C++20+ 语法、标准库设施与编译器扩展（2026-12-24 确认，详见总体设计 §1）。
>
> **范围边界**：只做 1.99.0-dev.1 的命名空间/入口函数/源码布局结构整理；不改业务语义，不涉及 dev.2~dev.9 的功能实现；**pre 暂不写**。

## 1 目标

| # | 目标 | 优先级 |
|---|------|--------|
| D1-01 | 统一 §ezmk§ 命名空间，按职责归入 defines/common/命令组/lua_rt | P0 |
| D1-02 | 统一入口：根 §main§ → §ezmk::*::main§ → §ezmk::*::cmd_*§；顶层 version/utils/help 用 §ezmk::cmd_version/cmd_utils/cmd_help§ | P0 |
| D1-03 | 源码与公共头按模块归位，同步构建与生成脚本、测试 include 路径 | P0 |
| D1-04 | 纯结构整理：锁定 ISO C++17，不改运行语义与 CLI 行为 | P0 |
| D1-05 | 全量回归，记录 dev.1 基线并更新索引 | P0 |

## 2 执行阶段

### 阶段一：映射与基线（P0）
- [x] 盘点旧命名空间、入口函数、源文件到目标命名空间/目录的对照表
- [x] 固定 1.5.6 基线并确认当前测试/检查结果

### 阶段二：命名空间与入口（P0）
- [x] 按 dev.1 设计归位命名空间、公共头和 include 引用
- [x] 统一 §main§ → 组 §main§ → §cmd_*§ 入口；顶层三类命令使用 §ezmk::cmd_version/cmd_utils/cmd_help§
- [x] 保持 §build.sh§ 默认 §-std=c++17§，不引入 C++20+ 语法/标准库/编译器扩展（宿主标准锁定 ISO C++17）
- [x] 编译并运行相关测试

### 阶段三：源码布局归位（P0）
- [x] 按模块搬移源码/公共头；同步 §build.sh§、§scripts/embed_*.py§ 和测试 include 路径
- [x] 清理搬迁产生的重复 helper/前向声明（无行为变化）
- [x] §bash build.sh test-all§ 通过且不低于 1.5.6 基线

### 阶段四：文档与收口（P0）
- [x] 同步开发文档和迁移说明中必要部分；更新系列索引与根计划状态
- [x] 记录 dev.1 基线；提交结构整理，确认 CI 全绿

## 3 验收

- §bash build.sh§、§bash build.sh test§、§bash build.sh test-all§ 通过，且全量不低于 1.5.6 基线。
- 现有命令的调用方式、退出码、stdout/stderr 语义不变（除本版显式结构整理）。
- 无未处理的旧命名空间/入口引用；公共头不暴露新的内部路径；C++ 标准仍锁定 ISO C++17（未升级）。
- dev.1 完成后才进入 dev.2；pre 暂不写。

## 4 兼容性与边界

- 本版属于 2.0.0 preview 的破坏性结构整理，迁移对照必须写入 CHANGES/迁移指南；不长期维护双套符号。
- 不执行 dev.2~dev.9 的功能、配置、导出、CMake、依赖/清理改动，也不执行 2.0.x/REMOVALS.md 的正式移除。
- 不改 §src/vendor/§；不改发布流程和版本号（当前仍为 1.5.6）。

## 5 后续 dev 计划（仅登记，尚未执行）

- [1.99.0-dev.2](plans/1.99.x/1.99.0-dev.2.md) — 目录、命名与格式整理
- [1.99.0-dev.3](plans/1.99.x/1.99.0-dev.3.md) — 配置模型与实验性开关
- [1.99.0-dev.4](plans/1.99.x/1.99.0-dev.4.md) — 默认模板与默认创建
- [1.99.0-dev.5](plans/1.99.x/1.99.0-dev.5.md) — `project export` 命令组与 `build-script`
- [1.99.0-dev.6](plans/1.99.x/1.99.0-dev.6.md) — CMake 互操作增强
- [1.99.0-dev.7](plans/1.99.x/1.99.0-dev.7.md) — vcpkg 包兼容性与依赖提示
- [1.99.0-dev.8](plans/1.99.x/1.99.0-dev.8.md) — 依赖检查、清理与 `example` 弃用
- [1.99.0-dev.9](plans/1.99.x/1.99.0-dev.9.md) — 文档、i18n 与 dev 收口
- pre：暂不写（待后续用户指示）；本次不创建 pre 计划。

## 6 收口记录（2026-12-26）

- **实施映射**：旧→新命名空间、路径、入口与 helper 落点见 [dev.1 实施映射清单](plans/1.99.x/1.99.0-dev.1-mapping.md)。
- **命名空间**：自有代码归入 `ezmk::common/{i18n,cli,build,skills}`、`ezmk::project`（含 `exporter`）、`ezmk::pkg`、`ezmk::config`、`ezmk::workspace`、`ezmk::repo`、`ezmk::example`、`ezmk::lua_rt` 和 `ezmk::defines`；`project export` 的命名空间因 `export` 为 C++ 关键字实际用 `ezmk::project::exporter`（目录仍为 `project/export/`）。`fatal_error`、`VersionConstraint`、`LanguageInfo` 移入 `defines.hpp`。
- **入口**：`src/main.cpp` 保留启动初始化/清理与根分派；每组 `src/<group>/commands.cpp` 提供 `ezmk::<group>::main` 和 `cmd_*`，顶层 `src/commands.cpp` 提供 `ezmk::cmd_help/cmd_version/cmd_utils`；公共头声明在 `include/ezmk/**/commands.hpp`。
- **布局**：源码与公共头按职责目录同构；`build.sh` 递归收集源码并更新生成文件/stale 检查路径；三个 embed 生成器、`check_config_docs.py`、`check_man_sync.py`、测试 include/namespace 与活动文档路径同步。`CXXFLAGS` 默认 `-std=c++17` 未改，未改 `src/vendor/`。
- **验证（本地）**：`bash build.sh` ✅（`build/ezmk`、`build/ezmk-lua`）；`bash build.sh test` 1145 用例（1141 通过 / 4 跳过）、7906 断言全通过；`bash build.sh test-all` 1282 用例（1276 通过 / 6 跳过）、8819 断言全通过（与开工前实测一致）。`check_i18n.py` 472 键、`check_man_sync.py`、`check_config_docs.py` 通过。
- **代码提交**：`dcdd6a5 refactor(1.99.0-dev.1): 统一命名空间、入口函数与源码布局`；`2ed4cdf fix(build): 全新检出时创建生成源码目录`。
- **CI 与全新检出修复**：首次 CI run 51909299657 在全量构建阶段发现 `src/common/skills` 只含被忽略的生成文件、全新 checkout 中不存在，`build.sh` 重定向失败；`2ed4cdf` 在生成前 `mkdir -p` 各生成目录，本地删去该目录重建与全量回归均通过。修复后 GitHub Actions [CI run 51910008533](https://github.com/3667808244/EazyMake/actions/runs/51910008533) 全绿：Ubuntu test-all 1282 用例（1276 通过 / 6 跳过）/ 8830 断言，Windows unit 1145 用例（1140 通过 / 5 跳过）/ 7905 断言，man pages、zsh completions 成功。
